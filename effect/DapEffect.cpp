// Android audio effect glue for the OSS hardware DAP: same UUID and descriptor as nabu libhwdap, so
// LunarisDolby and audio_effects.xml need no change beyond the library path. All logic is in DapEngine.
#define LOG_TAG "DaxOssEffect"

#include <dlfcn.h>
#include <string>
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

#include <hardware/audio_effect.h>
#include <log/log.h>

#include "../core/DapEngine.h"

#if !defined(__arm__) && !defined(__aarch64__)
#error "the GEF callback below is written for the ARM32 and AArch64 libqtigef ABIs"
#endif

namespace {

// ROM path first; the second is where the hw_dolby KSU test module puts the tuning.
constexpr const char* kXmlPaths[] = {"/vendor/etc/dolby/dax-default.xml", "/data/vendor/dolby/daxdefault.xml"};

const effect_descriptor_t kDescriptor = {
    {0x46d279d9, 0x9be7, 0x453d, 0x9d7c, {0xef, 0x93, 0x7f, 0x67, 0x55, 0x87}},  // Dolby DAP type
    {0x9d4921da, 0x8225, 0x4f29, 0xaefa, {0x39, 0x53, 0x7a, 0x04, 0xbc, 0xaa}},  // libhwdap uuid
    EFFECT_CONTROL_API_VERSION,
    0x460288,  // libhwdap's flags: insert first, volume/device/mode ind, HW tunnel, offload supported
    0,
    0,
    "DAP (OSS)",
    "raphael-6-12",
};

dax::DapEngine* gEngine;
pthread_once_t gOnce = PTHREAD_ONCE_INIT;

// libqtigef event callback: type 1 = device config. ARM32: plain words so every argument lands where libhwdap's
// eventCallback reads it (r0-r3 then stack). AArch64: the event comes by pointer; offsets from nabu lib64
// libhwdap (QdspDriver::init callback, 0xd084).
#ifdef __aarch64__
void gefEvent(void*, int type, const uint8_t* ev) {
    if (type != 1 || !gEngine || !ev) return;
    auto w = [ev](int off) { uint32_t v; memcpy(&v, ev + off, sizeof(v)); return v; };
    // 0x28 ("data") is libqtigef's 6th argument, which the CAF HAL never passes (5-argument call): it holds
    // whatever x6 had, and the sm8150 HAL tail-calls through x6, so it is the callback's own address and
    // never 0. Read as a HAL profile request it reset the profile and skipped every device update.
    uint32_t device = w(0x14), channelMask = w(0x18), sampleRate = w(0x1c), acdbId = w(0x20), appType = w(0x24),
             data = 0;
#else
void gefEvent(void*, int type, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t device,
              uint32_t channelMask, uint32_t sampleRate, uint32_t acdbId, uint32_t appType, uint32_t data) {
    if (type != 1 || !gEngine) return;
#endif
    ALOGD("device 0x%08x rate %u mask 0x%x acdb %u app 0x%x data %u", device, sampleRate, channelMask, acdbId,
          appType, data);
    gEngine->onDeviceConfig(device, sampleRate, acdbId, appType, data);
}

void initEngine() {
    void* lib = dlopen("libqtigef.so", RTLD_NOW);
    if (!lib) {
        ALOGE("dlopen libqtigef.so: %s", dlerror());
        return;
    }
    dax::GefApi gef;
    gef.registerSession = reinterpret_cast<decltype(gef.registerSession)>(dlsym(lib, "gef_register_session"));
    gef.enableEffect = reinterpret_cast<decltype(gef.enableEffect)>(dlsym(lib, "gef_enable_effect"));
    gef.disableEffect = reinterpret_cast<decltype(gef.disableEffect)>(dlsym(lib, "gef_disable_effect"));
    gef.setParam = reinterpret_cast<decltype(gef.setParam)>(dlsym(lib, "gef_set_param_v1"));
    gef.storeParam = reinterpret_cast<decltype(gef.storeParam)>(dlsym(lib, "gef_store_cacheparam_v1"));
    auto registerCallback =
            reinterpret_cast<int (*)(void*, decltype(&gefEvent), void*)>(dlsym(lib, "gef_register_callback"));
    if (!gef.registerSession || !gef.enableEffect || !gef.disableEffect || !gef.setParam || !registerCallback) {
        ALOGE("libqtigef: missing symbols");
        return;
    }
    auto* e = new dax::DapEngine;
    std::string err;
    const char* xml = kXmlPaths[access(kXmlPaths[0], R_OK) == 0 ? 0 : 1];
    if (!e->init(xml, "/data/vendor/dolby/daxoss.state", gef, &err)) {
        ALOGE("init (%s): %s", xml, err.c_str());
        delete e;
        return;
    }
    gEngine = e;
    registerCallback(e->gefHandle(), gefEvent, nullptr);
}

struct Context {
    const effect_interface_s* itfe;
    effect_config_t config;
};

size_t sampleBytes(uint32_t format) {
    switch (format) {
        case AUDIO_FORMAT_PCM_16_BIT: return 2;
        case AUDIO_FORMAT_PCM_8_24_BIT:
        case AUDIO_FORMAT_PCM_32_BIT:
        case AUDIO_FORMAT_PCM_FLOAT: return 4;
        case AUDIO_FORMAT_PCM_24_BIT_PACKED: return 3;
    }
    return 0;
}

int fxProcess(effect_handle_t self, audio_buffer_t* in, audio_buffer_t* out) {
    auto* ctx = reinterpret_cast<Context*>(self);
    // The DSP does the processing; the CPU path only passes audio through (like libhwdap).
    if (in && out && in->raw != out->raw) {
        const buffer_config_t& c = ctx->config.outputCfg;
        size_t n = in->frameCount * audio_channel_count_from_out_mask(static_cast<audio_channel_mask_t>(c.channels));
        if (c.accessMode == EFFECT_BUFFER_ACCESS_ACCUMULATE && c.format == AUDIO_FORMAT_PCM_FLOAT) {
            for (size_t i = 0; i < n; i++) out->f32[i] += in->f32[i];
        } else if (c.accessMode == EFFECT_BUFFER_ACCESS_ACCUMULATE && c.format == AUDIO_FORMAT_PCM_16_BIT) {
            for (size_t i = 0; i < n; i++) {
                int32_t s = out->s16[i] + in->s16[i];
                out->s16[i] = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
            }
        } else {
            memcpy(out->raw, in->raw, n * sampleBytes(c.format));
        }
    }
    return 0;
}

// libhwdap setConfig: popcount of the output mask, by representation (index: low 30 bits, positional: the
// 0x300fffff channel bits, anything else: 0).
int channelCount(uint32_t m) {
    uint32_t bits = (m >> 30) == 2 ? (m & 0x3fffffff) : (m >> 30) == 0 ? (m & 0x300fffff) : 0;
    return __builtin_popcount(bits);
}

// libhwdap DapEffectContext::getParam types other than 5 (CPDP): the low byte is the type, key >> 16 the port or
// index. Strings go out as raw bytes, zero padded; the value size is the requested one rounded down to 4.
int getNamedParam(int32_t key, uint8_t* out, uint32_t size) {
    int idx = key >> 16;
    std::string s;
    switch (key & 0xff) {
        case 1: {  // tuning device list: names each followed by a space, rest of the buffer spaces
            s = gEngine->tuningList(idx);
            if (s.size() > size) return -EINVAL;
            memset(out, ' ', size);
            memcpy(out, s.data(), s.size());
            return 0;
        }
        case 2:  // tuning device list length
        case 7: {  // tuning XML format version
            if (size != sizeof(int32_t)) return -EINVAL;
            int32_t v = (key & 0xff) == 2 ? int32_t(gEngine->tuningList(idx).size()) : gEngine->formatVersion();
            memcpy(out, &v, sizeof(v));
            return 0;
        }
        case 4: s = gEngine->tuningDevice(idx); break;
        case 6: s = gEngine->profileName(idx); break;
        case 8: s = gEngine->ieqPresetName(idx); break;
        default: return -EINVAL;
    }
    memset(out, 0, size);
    memcpy(out, s.data(), std::min<size_t>(s.size(), size));  // libhwdap caps the name to the buffer
    return 0;
}

int reply(void* pReplyData, uint32_t* replySize, int status) {
    if (pReplyData && replySize && *replySize >= sizeof(int)) {
        *static_cast<int*>(pReplyData) = status;
        *replySize = sizeof(int);
    }
    return 0;
}

int fxCommand(effect_handle_t self, uint32_t cmd, uint32_t cmdSize, void* pCmdData, uint32_t* replySize,
              void* pReplyData) {
    auto* ctx = reinterpret_cast<Context*>(self);
    switch (cmd) {
        case EFFECT_CMD_INIT:
        case EFFECT_CMD_RESET:
        case EFFECT_CMD_SET_VOLUME:
        case EFFECT_CMD_SET_AUDIO_MODE:
        case EFFECT_CMD_OFFLOAD:
            return reply(pReplyData, replySize, 0);
        case EFFECT_CMD_SET_CONFIG:
            if (!pCmdData || cmdSize < sizeof(effect_config_t)) return -EINVAL;
        {
            const auto* cfg = static_cast<effect_config_t*>(pCmdData);
            bool changed = memcmp(&ctx->config.inputCfg, &cfg->inputCfg, sizeof(cfg->inputCfg)) ||
                           memcmp(&ctx->config.outputCfg, &cfg->outputCfg, sizeof(cfg->outputCfg));
            ctx->config = *cfg;
            if (changed && gEngine) gEngine->setChannelCount(channelCount(cfg->outputCfg.channels));
            return reply(pReplyData, replySize, 0);
        }
        case EFFECT_CMD_GET_CONFIG:
            if (!pReplyData || !replySize || *replySize < sizeof(effect_config_t)) return -EINVAL;
            *static_cast<effect_config_t*>(pReplyData) = ctx->config;
            return 0;
        case EFFECT_CMD_ENABLE:
        case EFFECT_CMD_DISABLE:
            if (!gEngine) return -ENODEV;
            gEngine->setEnabled(cmd == EFFECT_CMD_ENABLE);
            return reply(pReplyData, replySize, 0);
        case EFFECT_CMD_SET_DEVICE:
            if (!pCmdData || cmdSize < sizeof(uint32_t)) return -EINVAL;
            if (gEngine) gEngine->setOutputDevice(*static_cast<uint32_t*>(pCmdData));
            return 0;
        case EFFECT_CMD_SET_PARAM: {
            auto* p = static_cast<effect_param_t*>(pCmdData);
            if (!p || cmdSize < sizeof(effect_param_t) + sizeof(int32_t) || p->psize != sizeof(int32_t) ||
                cmdSize < sizeof(effect_param_t) + sizeof(int32_t) + p->vsize)
                return -EINVAL;
            if (!gEngine) return reply(pReplyData, replySize, -ENODEV);
            int32_t param = *reinterpret_cast<int32_t*>(p->data);
            if (param == 4) {  // select tuning device: {int32 port, name bytes}
                if (p->vsize < sizeof(int32_t)) return reply(pReplyData, replySize, -EINVAL);
                int32_t port;
                memcpy(&port, p->data + sizeof(int32_t), sizeof(port));
                const char* name = reinterpret_cast<const char*>(p->data + 2 * sizeof(int32_t));
                std::string id(name, strnlen(name, p->vsize - sizeof(int32_t)));
                return reply(pReplyData, replySize, gEngine->setTuningDevice(port, id));
            }
            if (param != dax::DapEngine::kCpdp) return reply(pReplyData, replySize, -EINVAL);
            auto* v = reinterpret_cast<int32_t*>(p->data + sizeof(int32_t));
            return reply(pReplyData, replySize, gEngine->setCpdp(v, p->vsize / sizeof(int32_t)));
        }
        case EFFECT_CMD_GET_PARAM: {
            auto* p = static_cast<effect_param_t*>(pCmdData);
            auto* r = static_cast<effect_param_t*>(pReplyData);
            if (!p || !r || !replySize || cmdSize < sizeof(effect_param_t) + sizeof(int32_t) ||
                p->psize != sizeof(int32_t) || *replySize < sizeof(effect_param_t) + sizeof(int32_t))
                return -EINVAL;
            memcpy(r, p, sizeof(effect_param_t) + sizeof(int32_t));
            int32_t key = *reinterpret_cast<int32_t*>(p->data);
            if ((key & 0xff) != dax::DapEngine::kCpdp) {
                uint32_t want = p->vsize & ~3u;
                if (!gEngine) {
                    r->status = -ENODEV;
                } else if (*replySize < sizeof(effect_param_t) + sizeof(int32_t) + want) {
                    r->status = -EINVAL;
                } else {
                    r->status = getNamedParam(key, reinterpret_cast<uint8_t*>(r->data + sizeof(int32_t)), want);
                }
                r->vsize = r->status ? 0 : want;
                *replySize = sizeof(effect_param_t) + sizeof(int32_t) + r->vsize;
                return 0;
            }
            size_t room = (*replySize - sizeof(effect_param_t) - sizeof(int32_t)) / sizeof(int32_t);
            size_t n = 0;
            r->status = gEngine ? gEngine->getCpdp(*reinterpret_cast<int32_t*>(p->data),
                                                   reinterpret_cast<int32_t*>(r->data + sizeof(int32_t)), room, &n)
                                : -ENODEV;
            r->vsize = r->status ? 0 : n * sizeof(int32_t);
            *replySize = sizeof(effect_param_t) + sizeof(int32_t) + r->vsize;
            return 0;
        }
    }
    return -EINVAL;
}

int fxGetDescriptor(effect_handle_t, effect_descriptor_t* d) {
    if (!d) return -EINVAL;
    *d = kDescriptor;
    return 0;
}

const effect_interface_s kInterface = {fxProcess, fxCommand, fxGetDescriptor, nullptr};

int libCreate(const effect_uuid_t* uuid, int32_t, int32_t, effect_handle_t* handle) {
    if (!uuid || !handle || memcmp(uuid, &kDescriptor.uuid, sizeof(*uuid))) return -EINVAL;
    pthread_once(&gOnce, initEngine);
    auto* ctx = new Context{&kInterface, {}};
    *handle = reinterpret_cast<effect_handle_t>(ctx);
    return 0;
}

int libRelease(effect_handle_t handle) {
    delete reinterpret_cast<Context*>(handle);
    return 0;
}

int libGetDescriptor(const effect_uuid_t* uuid, effect_descriptor_t* d) {
    if (!uuid || !d || memcmp(uuid, &kDescriptor.uuid, sizeof(*uuid))) return -EINVAL;
    *d = kDescriptor;
    return 0;
}

}  // namespace

extern "C" __attribute__((visibility("default"))) audio_effect_library_t AUDIO_EFFECT_LIBRARY_INFO_SYM = {
    .tag = AUDIO_EFFECT_LIBRARY_TAG,
    .version = EFFECT_LIBRARY_API_VERSION,
    .name = "DAP (OSS)",
    .implementor = "raphael-6-12",
    .create_effect = libCreate,
    .release_effect = libRelease,
    .get_descriptor = libGetDescriptor,
};
