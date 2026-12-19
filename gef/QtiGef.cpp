// OSS libqtigef: Qualcomm's generic effect framework (GEF) library, drop-in for the vendor blob.
//
// Clients are effect libraries running in the audio HAL process (libdaxoss, libshoebox, libasphere) and the CAF
// audio HAL itself (hal/audio_extn/gef.c). Effects register a session per effect UUID and send calibration
// through the HAL's audio_extn_gef_* ACDB functions; the HAL reports device configs that are fanned out to every
// session's callback. ABI recovered from the nabu/raphael blob (lib64 md5 a5a0908c): struct layouts, return codes,
// event layout, log tag and debug property are the blob's.
//
// Differences from the blob, all behaviour fixes:
// - The HAL is looked up at the path of the process ABI (blob: always /vendor/lib/hw, needed a lib64 symlink).
// - Device events carry data = 0: the HAL passes 5 values, the blob copied a 6th word of garbage.
// - A new callback gets the last device config of each app type replayed, so an effect that registers after the
//   HAL's first event (libdaxoss at HAL start) still learns the open streams.
// - One recursive lock covers the session list; the blob walked it unlocked in enable/disable.

#define LOG_TAG "generic_effect"

#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <cutils/properties.h>
#include <log/log.h>

namespace {

struct Uuid {  // effect_uuid_t, passed by value like the blob (ARM32 r0-r3, AArch64 x0-x1)
    uint32_t w[4];
};

struct CalInfoV1 {
    uint32_t appType, acdbId, sampleRate, topology, calType, moduleId, paramId;
    uint8_t persist;
};

struct CalInfoV2 {
    uint32_t appType, acdbId, sampleRate, topology, calType, moduleId;
    uint16_t instanceId;
    uint32_t paramId;
    uint8_t persist;
};

struct Data {  // set/store
    void* data;
    int32_t size;
};

struct Buffer {  // get: size is in/out
    void* data;
    uint32_t* size;
};

// Callback event, passed by value (44 bytes: ARM32 r2-r3 + stack, AArch64 by pointer).
// type 0: another session was enabled (word 0 = 1) or disabled (0); type 1: device config (word 0 = 0).
struct Event {
    uint32_t flag;
    Uuid uuid;
    uint32_t device, channelMask, sampleRate, acdbId, appType, data;
};
static_assert(sizeof(Event) == 0x2c, "blob event layout");

typedef void (*Callback)(void* session, int type, Event ev);

struct Gef;
struct Session {  // 0x40 in the blob; only the address is visible to clients
    Session* next;
    Session* prev;
    Uuid uuid;
    bool enabled;
    Callback cb;
    void* cookie;
    Gef* owner;  // validity check, like the blob's lock pointer
};

// audio_extn_gef_* in the CAF HAL (INSTANCE_ID_ENABLED variant, as on sm8150)
typedef int (*SendCal)(void* adev, int acdbId, int calType, int appType, int topology, int rate, uint32_t module,
                       uint16_t instance, uint32_t param, void* data, int length, bool persist);
typedef int (*GetCal)(void* adev, int acdbId, int calType, int appType, int topology, int rate, uint32_t module,
                      uint16_t instance, uint32_t param, void* data, int* length, bool persist);
typedef int (*StoreCal)(void* adev, int acdbId, int calType, int appType, int topology, int rate, uint32_t module,
                        uint16_t instance, uint32_t param, void* data, int length);

constexpr int kMaxApps = 8;

struct Gef {
    pthread_mutex_t lock;
    Session head;  // list sentinel
    int count;
    void* adev;
    void* hal;
    SendCal send;
    GetCal get;
    StoreCal store;
    Event last[kMaxApps];  // last device config per app type, for replay
    int nLast;
};

Gef g;
bool gDebug;
pthread_once_t gOnce = PTHREAD_ONCE_INIT;

#define DBG(...) do { if (gDebug) ALOGD(__VA_ARGS__); } while (0)

struct Lock {
    Lock() { pthread_mutex_lock(&g.lock); }
    ~Lock() { pthread_mutex_unlock(&g.lock); }
};

void libInit() {
    char v[PROPERTY_VALUE_MAX];
    gDebug = property_get("vendor.audio.gef.debug.flags", v, "") > 0 && v[0] == '1';
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);  // callbacks may call back into us
    pthread_mutex_init(&g.lock, &a);
    g.head.next = g.head.prev = &g.head;
}

bool valid(const void* s) {
    return s && static_cast<const Session*>(s)->owner == &g;
}

// Called with the lock held. The HAL is already loaded in this process; dlopen only fetches its handle.
void initHal() {
    if (g.hal) return;
    char path[256];
    char platform[PROPERTY_VALUE_MAX];
    property_get("ro.board.platform", platform, "msmnile");
#ifdef __LP64__
    snprintf(path, sizeof(path), "/vendor/lib64/hw/audio.primary.%s.so", platform);
#else
    snprintf(path, sizeof(path), "/vendor/lib/hw/audio.primary.%s.so", platform);
#endif
    DBG("%s: Enter", __func__);
    void* h = dlopen(path, RTLD_NOW);
    if (!h) {
        ALOGE("%s: DLOPEN failed for %s: %s", __func__, path, dlerror());
        return;
    }
    auto send = reinterpret_cast<SendCal>(dlsym(h, "audio_extn_gef_send_audio_cal"));
    auto get = reinterpret_cast<GetCal>(dlsym(h, "audio_extn_gef_get_audio_cal"));
    auto store = reinterpret_cast<StoreCal>(dlsym(h, "audio_extn_gef_store_audio_cal"));
    if (!send || !get || !store || !dlsym(h, "audio_extn_gef_retrieve_audio_cal")) {
        ALOGE("%s: dlsym failed in %s: %s", __func__, path, dlerror());
        dlclose(h);
        return;
    }
    g.hal = h;
    g.send = send;
    g.get = get;
    g.store = store;
    DBG("%s: DLOPEN successful for %s", __func__, path);
}

void notify(Session* except, int type, const Event& ev) {
    for (Session* s = g.head.next; s != &g.head; s = s->next) {
        if (s == except || !s->cb) continue;
        Event e = ev;
        if (type == 1) e.uuid = s->uuid;  // device events carry the receiving session's UUID
        s->cb(s, type, e);
    }
}

}  // namespace

extern "C" {

__attribute__((visibility("default"))) void* gef_init(void* adev) {
    pthread_once(&gOnce, libInit);
    DBG("%s: Enter", __func__);
    Lock l;
    g.adev = adev;
    return &g;
}

__attribute__((visibility("default"))) void gef_deinit(void* gef) {
    DBG("%s: Enter", __func__);
    if (gef != &g) return;
    Lock l;
    if (g.hal) dlclose(g.hal);
    g.hal = nullptr;
    g.send = nullptr;
    g.get = nullptr;
    g.store = nullptr;
    g.adev = nullptr;
}

// device = HAL device types, then channel mask, sample rate, ACDB device id, app type (CAF gef.c order).
__attribute__((visibility("default"))) void gef_device_config_cb(void* gef, uint32_t device, uint32_t channelMask,
                                                                 uint32_t sampleRate, uint32_t acdbId,
                                                                 uint32_t appType) {
    DBG("%s: Enter with (device:%u, mask:%u, acdb_dev_id:%u)", __func__, device, channelMask, acdbId);
    if (gef != &g) return;
    Lock l;
    Event ev{};
    ev.device = device;
    ev.channelMask = channelMask;
    ev.sampleRate = sampleRate;
    ev.acdbId = acdbId;
    ev.appType = appType;
    int i = 0;
    while (i < g.nLast && g.last[i].appType != appType) i++;
    if (i < kMaxApps) {
        g.last[i] = ev;
        if (i == g.nLast) g.nLast++;
    }
    DBG("%s: Number of callbacks: %d", __func__, g.count);
    notify(nullptr, 1, ev);
}

__attribute__((visibility("default"))) void* gef_register_session(Uuid uuid) {
    DBG("%s: enter with (%d, %d, %d)", __func__, uuid.w[0], uuid.w[1] & 0xffff, uuid.w[1] >> 16);
    pthread_once(&gOnce, libInit);
    Lock l;
    initHal();
    auto* s = static_cast<Session*>(calloc(1, sizeof(Session)));
    if (!s) return nullptr;
    s->uuid = uuid;
    s->owner = &g;
    s->prev = g.head.prev;
    s->next = &g.head;
    g.head.prev->next = s;
    g.head.prev = s;
    g.count++;
    DBG("number of registered effects %d", g.count);
    DBG("%s: Exit with effect_handle %p", __func__, s);
    return s;
}

__attribute__((visibility("default"))) int gef_deregister_session(void* handle) {
    DBG("%s: Enter", __func__);
    if (!valid(handle)) return -EINVAL;
    Lock l;
    auto* s = static_cast<Session*>(handle);
    s->prev->next = s->next;
    s->next->prev = s->prev;
    s->owner = nullptr;
    free(s);
    g.count--;
    DBG("number of registered effects %d", g.count);
    return 0;
}

__attribute__((visibility("default"))) int gef_register_callback(void* handle, Callback cb, void* cookie) {
    DBG("%s: Enter", __func__);
    if (!valid(handle)) return -EINVAL;
    Lock l;
    auto* s = static_cast<Session*>(handle);
    s->cb = cb;
    s->cookie = cookie;
    for (int i = 0; cb && i < g.nLast; i++) {  // replay: see the header comment
        Event e = g.last[i];
        e.uuid = s->uuid;
        DBG("%s: replay device 0x%x app 0x%x", __func__, e.device, e.appType);
        cb(s, 1, e);
    }
    return 0;
}

static int setEnabled(void* handle, bool on) {
    if (!valid(handle)) return -EINVAL;
    Lock l;
    auto* s = static_cast<Session*>(handle);
    s->enabled = on;
    Event ev{};
    ev.flag = on;
    ev.uuid = s->uuid;
    notify(s, 0, ev);
    return 0;
}

__attribute__((visibility("default"))) int gef_enable_effect(void* handle) {
    DBG("%s: Enter", __func__);
    return setEnabled(handle, true);
}

__attribute__((visibility("default"))) int gef_disable_effect(void* handle) {
    DBG("%s: Enter", __func__);
    return setEnabled(handle, false);
}

__attribute__((visibility("default"))) int gef_query_version(uint32_t* major, uint32_t* minor) {
    if (!major || !minor) return -EINVAL;
    *major = 0;
    *minor = 2;
    return 0;
}

__attribute__((visibility("default"))) int gef_set_param_v1(void* handle, CalInfoV1* ci, Data* d) {
    if (!valid(handle) || !ci || !d) return -EINVAL;
    if (!g.send || !g.adev) return -ENOSYS;
    int r = g.send(g.adev, ci->acdbId, ci->calType, ci->appType, ci->topology, ci->sampleRate, ci->moduleId, 0,
                   ci->paramId, d->data, d->size, ci->persist);
    DBG("%s: Exit with error %d", __func__, r);
    return r;
}

__attribute__((visibility("default"))) int gef_set_param_v2(void* handle, CalInfoV2* ci, Data* d) {
    if (!valid(handle) || !ci || !d) return -EINVAL;
    if (!g.send || !g.adev) return -ENOSYS;
    int r = g.send(g.adev, ci->acdbId, ci->calType, ci->appType, ci->topology, ci->sampleRate, ci->moduleId,
                   ci->instanceId, ci->paramId, d->data, d->size, ci->persist);
    DBG("%s: Exit with error %d", __func__, r);
    return r;
}

// v1 payload = v2 payload without the second word (the v2 header has module + instance/reserved).
__attribute__((visibility("default"))) void copy_v2_to_v1(uint32_t* v1, const uint32_t* v2, int size) {
    if (!v1 || !v2 || size <= 0) return;
    v1[0] = v2[0];
    memcpy(v1 + 1, v2 + 2, size - 4);
}

__attribute__((visibility("default"))) int gef_get_param_v1(void* handle, CalInfoV1* ci, Buffer* b) {
    if (!valid(handle) || !ci || !b || !b->size) return -EINVAL;
    int len = *b->size + 4;
    auto* tmp = static_cast<uint32_t*>(calloc(len, 1));
    if (!tmp) return -ENOMEM;
    int r = -ENOSYS;
    if (g.get && g.adev)
        r = g.get(g.adev, ci->acdbId, ci->calType, ci->appType, ci->topology, ci->sampleRate, ci->moduleId, 0,
                  ci->paramId, tmp, &len, ci->persist);
    if (b->data) copy_v2_to_v1(static_cast<uint32_t*>(b->data), tmp, *b->size);
    free(tmp);
    DBG("%s: Exit with error %d", __func__, r);
    return r;
}

__attribute__((visibility("default"))) int gef_get_param_v2(void* handle, CalInfoV2* ci, Buffer* b) {
    if (!valid(handle) || !ci || !b) return -EINVAL;
    if (!g.get || !g.adev) return -ENOSYS;
    int r = g.get(g.adev, ci->acdbId, ci->calType, ci->appType, ci->topology, ci->sampleRate, ci->moduleId,
                  ci->instanceId, ci->paramId, b->data, reinterpret_cast<int*>(b->size), ci->persist);
    DBG("%s: Exit with error %d", __func__, r);
    return r;
}

// Blob quirk kept: v1 reports success when the HAL has no store, v2 reports -ENOSYS.
__attribute__((visibility("default"))) int gef_store_cacheparam_v1(void* handle, CalInfoV1* ci, Data* d) {
    if (!valid(handle) || !ci || !d) return -EINVAL;
    if (!g.store || !g.adev) return 0;
    int r = g.store(g.adev, ci->acdbId, ci->calType, ci->appType, ci->topology, ci->sampleRate, ci->moduleId, 0,
                    ci->paramId, d->data, d->size);
    DBG("%s: Exit with error %d", __func__, r);
    return r;
}

__attribute__((visibility("default"))) int gef_store_cacheparam_v2(void* handle, CalInfoV2* ci, Data* d) {
    if (!valid(handle) || !ci || !d) return -EINVAL;
    if (!g.store || !g.adev) return -ENOSYS;
    int r = g.store(g.adev, ci->acdbId, ci->calType, ci->appType, ci->topology, ci->sampleRate, ci->moduleId,
                    ci->instanceId, ci->paramId, d->data, d->size);
    DBG("%s: Exit with error %d", __func__, r);
    return r;
}

// Not implemented in the blob either.
__attribute__((visibility("default"))) int gef_retrieve_cacheparam_v1(void* handle, void* ci, void* b) {
    return (!handle || !ci || !b) ? -EINVAL : -ENOSYS;
}

}  // extern "C"
