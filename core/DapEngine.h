// The OSS hardware-DAP effect logic, independent of the Android effect API so it can be tested on the host.
// Replaces nabu libhwdap's DapEffectContext + QdspDriver and the DMS round trip: app commands go into
// DaxModel, the resulting param sets are cached per device and committed to the ADSP DAP module through
// libqtigef the way libhwdap does it (docs/qdsp-gef.md).
#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>

#include "DaxModel.h"

namespace dax {

// gef_set_param_v1 calibration info, layout recovered from libhwdap (QdspDriver::doCommit).
struct GefCalInfo {
    uint32_t appType;
    uint32_t acdbId;
    uint32_t sampleRate;
    uint32_t topology;
    uint32_t calType;
    uint32_t moduleId;
    uint32_t paramId;
    uint8_t persist;
};

struct GefData {
    void* data;
    uint32_t size;
};

// effect_uuid_t as 4 words, passed by value: ARM32 puts it in r0-r3, AArch64 in x0-x1 (libqtigef stores it at
// session +0x10 and sends it to the other sessions' callbacks).
struct GefUuid {
    uint32_t w[4];
};

// The subset of libqtigef the effect uses. Function pointers so the host test can fake them.
struct GefApi {
    void* (*registerSession)(GefUuid);
    int (*enableEffect)(void* handle);
    int (*disableEffect)(void* handle);
    int (*setParam)(void* handle, GefCalInfo* info, GefData* data);
    // gef_store_cacheparam_v1: the ACDB store half of setParam without the live send (optional).
    int (*storeParam)(void* handle, GefCalInfo* info, GefData* data) = nullptr;
};

class DapEngine {
  public:
    // Commands of the LunarisDolby protocol (param 5, "CPDP values").
    static constexpr int32_t kCpdp = 5;
    static constexpr int32_t kCmdEnable = 0, kCmdSetProfileParam = 0x1000000, kCmdGetProfileParam = 0x1000005,
                             kCmdProfile = 0xA000000, kCmdReset = 0xC000000;
    static constexpr uint32_t kDevOff = 0, kDevShared = 0x40000000;
    // Speaker additions to the OFF set: its audio optimizer stays on (see commit()).
    static constexpr uint32_t kDevOffSpeaker = 0x20000000;

    // statePath: file keeping the selected profile and the user settings across restarts, like the DMS
    // database ("" = none).
    bool init(const std::string& xmlPath, const std::string& statePath, const GefApi& gef, std::string* err);

    // App side. setCpdp takes {cmd, count, values...}; getCpdp the effect param (5 + cmd or a get key).
    int setCpdp(const int32_t* v, size_t n);
    int getCpdp(int32_t param, int32_t* out, size_t maxValues, size_t* nOut);

    void setEnabled(bool fxEnabled);      // EFFECT_CMD_ENABLE / DISABLE
    void setOutputDevice(uint32_t halDevices);  // EFFECT_CMD_SET_DEVICE (audio_devices_t bits)
    // GEF device-config event from the audio HAL (gef eventCallback, type 1). data > 0 is a HAL profile request.
    void onDeviceConfig(uint32_t halDevices, uint32_t sampleRate, uint32_t acdbId, uint32_t appType, uint32_t data);
    void setChannelCount(int channels);  // effect output channels, reported to the DMS (libhwdap setConfig)

    // Tuning selection and names (libhwdap getParam 1/2/4/6/7/8, setParam 4). port = DMS Port enum (0..6).
    int setTuningDevice(int port, const std::string& id);
    std::string tuningDevice(int port);
    std::string tuningList(int port);  // device ids, each followed by a space
    std::string profileName(int profile);
    std::string ieqPresetName(int preset);
    int formatVersion();

    void* gefHandle() const { return mHandle; }
    static uint32_t deviceClass(uint32_t halDevices);  // HAL bits -> libhwdap device class (2/8/0x80/...)

  private:
    struct Entry {
        Values v;
        bool modified = true;
    };
    using Cache = std::map<std::string, Entry>;

    std::mutex mLock;
    DaxModel mModel;
    GefApi mGef{};
    void* mHandle = nullptr;
    std::map<uint32_t, const Tuning*> mTunings;  // device class -> tuning
    std::map<std::string, std::string> mSelected;  // endpoint port -> selected tuning device (absent = default)
    int mChannels = 2;
    bool selectTunings(std::string* err);
    std::map<uint32_t, Cache> mCache;            // device (incl. kDevOff / kDevShared) -> params
    std::map<uint32_t, uint32_t> mAcdb = {{2, 10011}, {8, 10}, {0x400, 18}, {0x80, 10}, {0x4000, 10}};
    std::map<uint32_t, uint32_t> mRate;
    // App types the HAL reported active on a device since it became the output (GEF device events).
    std::map<uint32_t, std::set<uint32_t>> mLiveApps;
    int mProfile = 0;
    std::string mStatePath;
    std::map<std::pair<int, int>, Values> mUserSets;  // (profile, id) -> values set by the app since its reset

    void saveState();
    bool mDsOn = false, mFxEnabled = false, mActive = false;
    uint32_t mDevice = 2;
    bool mDeviceCommitted = true;  // libhwdap's constructor sets this flag too

    void refresh();  // recompute all sets from the model, mark changes (libhwdap: DMS callback)
    void update(uint32_t dev, const ParamSet& set);
    void applyEnabled();
    void commit(uint32_t dev, bool changedOnly);
    void doCommit(Cache& c, bool changedOnly);
    GefCalInfo calInfo() const;
};

}  // namespace dax
