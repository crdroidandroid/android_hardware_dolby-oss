// OSS libdeccfg (see DecConfig.h). Behaviour follows Dolby's aarch64 libdeccfg with no DMS.
#define LOG_TAG "DecConfig"

#include "DecConfig.h"

#include <errno.h>
#include <log/log.h>
#include <string.h>

#include <vector>

namespace dolby {

static_assert(sizeof(DapParamCache) == 0x28 && sizeof(DapParamCache::Cache) == 0x18);
static_assert(sizeof(DecDynamicConfig) == 0x98);

constexpr int kErrBadValue = static_cast<int>(0x80001005);
constexpr int kErrNotSupported = static_cast<int>(0x8000101a);
constexpr int kParamDom = 0x6d6f64;   // "dom": downmix/output mode, per device
constexpr int kParamDvlo = 0x6f6c7664; // "dvlo": volume leveller output level, 1/16 dB

#include "DecProfiles.inc"

static const int32_t* profileTable(int profile) {
    switch (profile) {
        case 0: return kDynamicParams;
        case 1: return kMovieParams;
        case 2: return kMusicParams;
        case 3: return kCustomParams;
        case 4: return kAtmosMusicParams;
        case 5: return kOffParams;
        case -1: return kCommonParams;
        default: return nullptr;
    }
}

// --- DapParamCache

bool DapParamCache::Values::set(const int* values, int n) {
    if (n > len) {
        delete[] data;
        data = new int[n];
    } else if (n <= 0 || !memcmp(data, values, n * sizeof(int))) {
        len = n;  // Dolby's also shrinks the length when the values are the same
        return false;
    }
    memcpy(data, values, n * sizeof(int));
    len = n;
    return true;
}

int DapParamCache::Values::get(int* out, int n) const {
    int count = n < len ? n : len;
    if (count > 0) memcpy(out, data, count * sizeof(int));
    return count;
}

DapParamCache::~DapParamCache() {
    for (size_t i = 0; i < mParams.size(); i++) delete mParams[i].value;
}

DapParamCache::Cache* DapParamCache::get(int param) {
    ssize_t i = mParams.indexOf(android::key_value_pair_t<int, Cache*>(param));
    return i < 0 ? nullptr : mParams[i].value;
}

int DapParamCache::set(int param, const int* values, int n) {
    Cache* c = get(param);
    if (!c) {
        c = new Cache();
        mParams.add(android::key_value_pair_t<int, Cache*>(param, c));
    }
    c->modified = c->values.set(values, n);
    return 0;
}

void DapParamCache::copyTo(DapParamCache* out) const {
    for (size_t i = 0; i < mParams.size(); i++) {
        const Values& v = mParams[i].value->values;
        out->set(mParams[i].key, v.data, v.len);
    }
}

// --- DecParamCache

DecParamCache::~DecParamCache() {
    for (size_t i = 0; i < mDevices.size(); i++) delete mDevices[i].value;
}

DapParamCache* DecParamCache::getDeviceParams(audio_devices_t device) {
    ssize_t i = mDevices.indexOf(android::key_value_pair_t<audio_devices_t, DapParamCache*>(device));
    return i < 0 ? nullptr : mDevices[i].value;
}

void DecParamCache::markParamModified(int param) {
    for (size_t i = 0; i < mDevices.size(); i++) {
        if (mDevices[i].key == kAllDevices) continue;
        if (DapParamCache::Cache* c = mDevices[i].value->get(param)) c->modified = true;
    }
}

// Loads a profile table into the per-device caches. A value set for all devices also marks the
// device-specific copies of that parameter modified.
int DecParamCache::setProfile(int profile) {
    const int32_t* t = profileTable(profile);
    if (!t) {
        ALOGE("setProfile() no parameters for profile %d", profile);
        return -EINVAL;
    }
    const int32_t* p = t + 2;
    for (int32_t i = 0; i < t[1]; i++) {
        auto device = static_cast<audio_devices_t>(p[0]);
        int param = p[1], n = p[2];
        DapParamCache* cache = getDeviceParams(device);
        if (!cache) {
            cache = new DapParamCache();
            mDevices.add(android::key_value_pair_t<audio_devices_t, DapParamCache*>(device, cache));
        }
        cache->set(param, p + 3, n);
        if (device == kAllDevices) markParamModified(param);
        p += 3 + n;
    }
    return 0;
}

// --- DecConfig

DecConfig::DecConfig() : mOffParams(new DapParamCache()), mDapParams(new DapParamCache()) {
    mParamCache.setProfile(-1);
    if (auto* c = mParamCache.getDeviceParams(kAllDevices)->get(kParamDvlo)) {
        mOutputLevel = c->values.data[0] >> 4;
    }
}

DecConfig::~DecConfig() {
    delete mOffParams;
    delete mDapParams;
}

int DecConfig::setDaxOn(bool, bool) {
    return kErrNotSupported;  // Dolby is always on for the decoders
}

int DecConfig::setProfileIndex(unsigned int index, bool) {
    if (index > 4) return kErrBadValue;
    if (mProfileIndex != index) {
        mConfigChanged = true;
        mProfileIndex = index;
        mDeGain = -1;
    }
    return 0;
}

int DecConfig::setActiveDevice(audio_devices_t device, bool) {
    if (mActiveDevice != device) {
        mActiveDevice = device;
        mConfigChanged = true;
    }
    return 0;
}

int DecConfig::setDeGain(int gain, bool) {
    if (static_cast<unsigned int>(gain) > 9) return kErrBadValue;
    if (mDeGain != gain) {
        mDeGain = gain;
        mConfigChanged = true;
    }
    return 0;
}

int DecConfig::setOutputLevel(int level, bool) {
    if (level < -23 || level > -11) return kErrBadValue;
    if (mOutputLevel != level) {
        mOutputLevel = level;
        mConfigChanged = true;
    }
    return 0;
}

int DecConfig::getOutputLevel() {
    if (isHdmiEndp()) return -31;
    if (isMiracastEndp()) return -20;
    return mOutputLevel;
}

void DecConfig::setOutChannelCount(unsigned int count) {
    if (mOutChannelCount != count) {
        mOutChannelCount = count;
        mConfigChanged = true;
    }
}

void DecConfig::setMonoInternalSpeaker(bool mono) {
    if (mMonoInternalSpeaker != mono) {
        mMonoInternalSpeaker = mono;
        mConfigChanged = true;
    }
}

void DecConfig::setSpeakerPortraitMode(bool portrait) {
    if (mSpeakerPortraitMode != portrait) {
        mSpeakerPortraitMode = portrait;
        mConfigChanged = true;
    }
}

// Copies the loaded profile's values for all devices, then the active device's, into out.
DapParamCache* DecConfig::fill(DapParamCache* out) {
    for (audio_devices_t device : {kAllDevices, mActiveDevice}) {
        DapParamCache* src = mParamCache.getDeviceParams(device);
        // Dolby's crashes on a device without a table; only its DMS could select one.
        if (src) src->copyTo(out);
    }
    return out;
}

DapParamCache* DecConfig::getOffParams() {
    mParamCache.setProfile(5);
    setSpecialParams(fill(mOffParams));
    return mOffParams;
}

DapParamCache* DecConfig::getDapParams() {
    mParamCache.setProfile(mProfileIndex);
    updateDeviceParams(fill(mDapParams));
    setSpecialParams(mDapParams);
    return mDapParams;
}

// The mono speaker gets no stereo output mode, a speaker in portrait no virtualizer mode.
void DecConfig::updateDeviceParams(DapParamCache* params) {
    DapParamCache::Cache* c = params->get(kParamDom);
    if (!c) return;
    std::vector<int> v(c->values.len);
    int n = c->values.get(v.data(), v.size());
    if (isSpeakerEndp() && isMonoInternalSpeaker()) {
        v[0] = 0;
    } else if (isSpeakerEndp() && isSpeakerPortraitMode()) {
        v[2] = 0;
    }
    params->set(kParamDom, v.data(), n);
}

int DecConfig::setDapParam(audio_devices_t device, int param, const int* values, int n) {
    if (DapParamCache* cache = mParamCache.getDeviceParams(device)) {
        cache->set(param, values, n);
        if (cache->get(param)->modified) mConfigChanged = true;
    }
    return 0;
}

// --- DecDynamicConfig

DecDynamicConfig::DecDynamicConfig(int codecType) : mCodecType(codecType) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
    // The decoders' inline code and their 0x98-byte allocation depend on these.
    using D = DecDynamicConfig;
    static_assert(offsetof(DapParamCache::Cache, values) == 8 && offsetof(DapParamCache::Values, data) == 8);
    static_assert(offsetof(D, mActiveDevice) == 0x0c && offsetof(D, mOutChannelCount) == 0x10);
    static_assert(offsetof(D, mDaxOn) == 0x16 && offsetof(D, mProfileIndex) == 0x18);
    static_assert(offsetof(D, mOutputLevel) == 0x20 && offsetof(D, mParamCache) == 0x28);
    static_assert(offsetof(D, mOffParams) == 0x50 && offsetof(D, mCustomized) == 0x60);
    static_assert(offsetof(D, mCodecType) == 0x70 && offsetof(D, mConnected) == 0x88);
    static_assert(offsetof(D, mDmsDeGain) == 0x8c && offsetof(D, mDeEnabled) == 0x91);
#pragma clang diagnostic pop
}

DecDynamicConfig::~DecDynamicConfig() {}

bool DecDynamicConfig::isConfigChanged() {
    return mConfigChanged;
}

int DecDynamicConfig::setDaxOn(bool on, bool local) {
    if (local) mLocalConfig = true;
    return DecConfig::setDaxOn(on, local);
}

int DecDynamicConfig::setProfileIndex(unsigned int index, bool local) {
    if (local) mLocalConfig = true;
    return DecConfig::setProfileIndex(index, local);
}

int DecDynamicConfig::setDeGain(int gain, bool local) {
    if (!local) {
        mDmsDeGain = gain;
        return 0;
    }
    mLocalConfig = true;
    return DecConfig::setDeGain(gain, local);
}

int DecDynamicConfig::getDeGain() {
    if (mLocalConfig) return mDeGain;
    return mDeEnabled ? mDmsDeGain : 0;
}

int DecDynamicConfig::setOutputLevel(int level, bool local) {
    if (local) mLocalConfig = true;
    return DecConfig::setOutputLevel(level, local);
}

int DecDynamicConfig::getOutputLevel() {
    int level = DecConfig::getOutputLevel();
    if (mDeEnabled && !isHdmiEndp() && !isMiracastEndp()) level -= 4;
    return level;
}

void DecDynamicConfig::updateCodecType(int codecType) {
    if (codecType != -1 && mCodecType == -1) mCodecType = codecType;
}

}  // namespace dolby
