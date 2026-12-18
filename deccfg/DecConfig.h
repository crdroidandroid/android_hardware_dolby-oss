// OSS libdeccfg: the decoder-side config library of the Sony Dolby C2 decoders
// (libcodec2_soft_ddpdec, libcodec2_soft_ac4dec).
//
// ABI: the decoders subclass DecDynamicConfig (they allocate 0x98 bytes), carry their own copies
// of the inline virtuals below and call the rest through these mangled names. Member offsets,
// sizes and the order of the virtual functions must stay as they are (see DecConfig.cpp).
#pragma once

#include <stdint.h>
#include <system/audio.h>
#include <utils/SortedVector.h>
#include <utils/TypeHelpers.h>

namespace dolby {

constexpr audio_devices_t kAllDevices = static_cast<audio_devices_t>(0x40000000);

class DapParamCache {
  public:
    struct Values {
        int len = 0;
        int* data = nullptr;
        ~Values() { delete[] data; }
        bool set(const int* values, int n);  // true when the stored values changed
        int get(int* out, int n) const;
    };
    struct Cache {
        bool modified = false;
        Values values;
    };

    ~DapParamCache();
    Cache* get(int param);
    int set(int param, const int* values, int n);
    void copyTo(DapParamCache* out) const;

  private:
    android::SortedVector<android::key_value_pair_t<int, Cache*>> mParams;
};

// Per-device parameter caches filled from the built-in profile tables.
class DecParamCache {
  public:
    ~DecParamCache();
    int setProfile(int profile);
    DapParamCache* getDeviceParams(audio_devices_t device);

  private:
    void markParamModified(int param);
    android::SortedVector<android::key_value_pair_t<audio_devices_t, DapParamCache*>> mDevices;
};

struct CustomizedParams {
    int64_t bbh = 0;
    int64_t bbl = 0;
};

class DecConfig {
  public:
    DecConfig();
    virtual ~DecConfig();
    virtual bool isConfigChanged() { return mConfigChanged; }
    virtual void setConfigChanged(bool changed) { mConfigChanged = changed; }
    virtual int setDaxOn(bool on, bool local);
    virtual int setProfileIndex(unsigned int index, bool local);
    virtual int setActiveDevice(audio_devices_t device, bool local);
    virtual int setDeGain(int gain, bool local);
    virtual int setOutputLevel(int level, bool local);
    virtual bool getDaxOn() { return mDaxOn; }
    virtual audio_devices_t getActiveDevice() { return mActiveDevice; }
    virtual unsigned int getProfileIndex() { return mProfileIndex; }
    virtual int getDeGain() { return mDeGain; }
    virtual int getOutputLevel();
    virtual int getDrcLevel() { return mOutputLevel; }
    virtual unsigned int getOutChannelCount() { return mOutChannelCount; }
    virtual CustomizedParams* getCustomizedParamBBR() { return &mCustomized; }
    virtual void setCustomizedParamBBH(int64_t v) { mCustomized.bbh = v; }
    virtual void setCustomizedParamBBL(int64_t v) { mCustomized.bbl = v; }
    virtual void setOutChannelCount(unsigned int count);
    virtual void setMonoInternalSpeaker(bool mono);
    virtual void setSpeakerPortraitMode(bool portrait);
    virtual bool needApplyOffParams() { return !getDaxOn() || isHdmiEndp() || isMiracastEndp(); }
    virtual DapParamCache* getOffParams();
    virtual DapParamCache* getDapParams();
    virtual int setDapParam(audio_devices_t device, int param, const int* values, int n);
    virtual bool isMusicProfile() { return mProfileIndex == 2; }
    virtual bool isSpeakerEndp() { return mActiveDevice == AUDIO_DEVICE_OUT_SPEAKER; }
    virtual bool isHeadphoneEndp() {
        return mActiveDevice == AUDIO_DEVICE_OUT_WIRED_HEADSET ||
               mActiveDevice == AUDIO_DEVICE_OUT_BLUETOOTH_A2DP ||
               mActiveDevice == AUDIO_DEVICE_OUT_USB_HEADSET;
    }
    virtual bool isHdmiEndp() { return mActiveDevice == AUDIO_DEVICE_OUT_HDMI; }
    virtual bool isMiracastEndp() { return mActiveDevice == AUDIO_DEVICE_OUT_PROXY; }
    virtual bool isMonoInternalSpeaker() { return mMonoInternalSpeaker; }
    virtual bool isSpeakerPortraitMode() { return mSpeakerPortraitMode; }
    virtual void setSpecialParams(DapParamCache* params) = 0;

  protected:
    void updateDeviceParams(DapParamCache* params);
    DapParamCache* fill(DapParamCache* out);

    bool mConfigChanged = false;
    audio_devices_t mActiveDevice = AUDIO_DEVICE_OUT_SPEAKER;
    unsigned int mOutChannelCount = 2;
    bool mMonoInternalSpeaker = false;
    bool mSpeakerPortraitMode = false;
    bool mDaxOn = true;
    unsigned int mProfileIndex = 0;
    int mDeGain = -1;
    int mOutputLevel = -14;
    DecParamCache mParamCache;
    DapParamCache* mOffParams;
    DapParamCache* mDapParams;
    CustomizedParams mCustomized;
};

// Dolby's build also is the decoders' DMS client: it polls the DMS for Dolby on, the device,
// the profile and the DE gain. No ROM here ships that service, so this one keeps the defaults,
// as Dolby's does when the service is missing (without retrying the lookup on every call).
class DecDynamicConfig : public DecConfig {
  public:
    explicit DecDynamicConfig(int codecType);
    ~DecDynamicConfig() override;
    bool isConfigChanged() override;
    int setDaxOn(bool on, bool local) override;
    int setProfileIndex(unsigned int index, bool local) override;
    int setActiveDevice(audio_devices_t, bool) override { return 0; }  // only the DMS sets it
    int setDeGain(int gain, bool local) override;
    int setOutputLevel(int level, bool local) override;
    int getDeGain() override;
    int getOutputLevel() override;
    void updateCodecType(int codecType);

  protected:
    int mCodecType;
    void* mDmsCallbacks = nullptr;  // sp<> members in Dolby's build
    void* mDms = nullptr;
    bool mConnected = false;
    bool mLocalConfig = false;
    int mDmsDeGain = -1;
    bool mMobilityProfile = false;
    bool mDeEnabled = true;
};

}  // namespace dolby
