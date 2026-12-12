// OSS vendor.dolby.dms.IDms/default: the Dolby Manager Service as the Sony C2 decoders (libdeccfg via libdmshal)
// use it. Answers come from the effect's state file and the DAX XML through the same DaxModel the effect uses,
// so the decoders see the user's DS on/off, profile and dialogue settings. Request ids and payloads (android::Parcel
// bytes inside the byte[]) are from Sony libdmshal DmsHalAidl.
#include <aidl/vendor/dolby/dms/BnDms.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <log/log.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <map>
#include <mutex>
#include <ctime>

#include "../core/DaxState.h"

#undef LOG_TAG
#define LOG_TAG "daxoss-dms"

using aidl::vendor::dolby::dms::BnDms;
using aidl::vendor::dolby::dms::IDmsCallbacks;
using aidl::vendor::dolby::dms::IVqeCallbacks;
using ndk::ScopedAStatus;

namespace {

constexpr const char* kXmlPaths[] = {"/vendor/etc/dolby/dax-default.xml", "/data/vendor/dolby/daxdefault.xml"};
constexpr const char* kStatePath = "/data/vendor/dolby/daxoss.state";
constexpr int32_t kGetIntParams = 0x47494e54, kGetStoredParams = 0x47534450, kDecoderClient = 0x43445544;
// handleRequest / sendCommand ids (libdmshal DmsHalAidl).
constexpr int32_t kGetActiveDevice = 0x47414456, kGetTuningDevices = 0x47415444, kGetTuningDevicesLen = 0x4741544c,
                  kGetChannelCount = 0x47434843, kGetDapParam = 0x47444150, kGetIeqPresetName = 0x4749504e,
                  kGetProfileName = 0x4750464e, kGetSelectedTuning = 0x47535444;
constexpr int32_t kTrackChange = 0x4e415443, kSetActiveDevice = 0x53414456, kSetChannelCount = 0x53434843,
                  kSetDapParam = 0x53444150, kSetIntParams = 0x53494e54, kSetSelectedTuning = 0x53535444;
constexpr uint32_t kReloadTuning = 0x524c5446;  // 'RLTF' (setIntParam): reload the tuning XML

// android::Parcel wire format: 4-byte aligned little-endian, vectors = int32 count + elements, bool = int32.
struct In {
    const std::vector<uint8_t>& b;
    size_t pos = 0;
    bool i32(int32_t* v) {
        if (pos + 4 > b.size()) return false;
        std::memcpy(v, &b[pos], 4);
        pos += 4;
        return true;
    }
};
void put(std::vector<uint8_t>* out, const void* p, size_t n) {
    out->insert(out->end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
}
void putI32(std::vector<uint8_t>* out, int32_t v) { put(out, &v, 4); }
void putCString(std::vector<uint8_t>* out, const std::string& str) {  // Parcel::writeCString: NUL, 4-byte padded
    put(out, str.c_str(), str.size() + 1);
    out->resize((out->size() + 3) & ~size_t(3), 0);
}

class Dms : public BnDms {
  public:
    Dms(dax::DaxModel base, std::string xmlPath)
        : mXmlPath(std::move(xmlPath)), mBase(std::move(base)), mModel(mBase) {}

    ScopedAStatus sendCommand(int32_t cmd, const std::vector<uint8_t>& data) override {
        In in{data};
        int32_t v;
        bool notify = false;
        {
            std::lock_guard<std::mutex> l(mLock);
            refresh();
            switch (cmd) {
                case kSetActiveDevice:  // held until the effect next rewrites the state, like nabu's this+0x94
                    if (!in.i32(&v)) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
                    mState.device = uint32_t(v);
                    break;
                case kSetChannelCount:
                    if (!in.i32(&v)) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
                    mState.channels = v;
                    break;
                case kSetIntParams: {  // int32[] keys + int64[] values; nabu acts on RLTF only
                    int32_t n, key;
                    if (!in.i32(&n) || n < 0) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
                    for (int32_t i = 0; i < n && in.i32(&key); i++)
                        if (uint32_t(key) == kReloadTuning) notify = reload();
                    break;
                }
                case kTrackChange:  // shortcut: nabu's notifyAudioTrackChange not ported (no visible effect found)
                    ALOGD("notifyAudioTrackChange (%zu bytes)", data.size());
                    break;
                default:
                    // SSTD: tuning selection goes through the effect (libhwdap param 4), the single state writer.
                    // SDAP: shortcut: raw DAP param writes not ported, add if a client sends them.
                    ALOGW("sendCommand 0x%08x: not supported", cmd);
                    return ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
            }
        }
        if (notify) broadcast({});
        return ScopedAStatus::ok();
    }

    ScopedAStatus handleRequest(int32_t req, const std::vector<uint8_t>& data, std::vector<uint8_t>* ret) override {
        ret->clear();
        if (req == kGetIntParams) {
            In in{data};
            int32_t n, key;
            if (!in.i32(&n) || n < 0 || size_t(n) > (data.size() - 4) / 4)
                return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            std::lock_guard<std::mutex> l(mLock);
            refresh();
            putI32(ret, n);
            for (int32_t i = 0; i < n && in.i32(&key); i++) {
                int64_t v = intParam(uint32_t(key));
                put(ret, &v, 8);
            }
        } else if (req == kGetActiveDevice || req == kGetChannelCount) {
            std::lock_guard<std::mutex> l(mLock);
            refresh();
            putI32(ret, req == kGetActiveDevice ? int32_t(mState.device) : mState.channels);
        } else if (req == kGetTuningDevices || req == kGetTuningDevicesLen || req == kGetSelectedTuning) {
            In in{data};
            int32_t port;
            if (!in.i32(&port) || port < 0 || port >= dax::DaxModel::kNumPorts)
                return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            std::lock_guard<std::mutex> l(mLock);
            refresh();
            const char* name = dax::DaxModel::kPorts[port];
            std::string out;
            if (req == kGetSelectedTuning) {
                out = dax::selectedDevice(mModel, mState, name);
            } else {
                for (auto& id : mModel.tuningDevices(name)) out += id + " ";  // nabu: each name followed by a space
            }
            if (req == kGetTuningDevicesLen) putI32(ret, int32_t(out.size()));
            else ret->assign(out.begin(), out.end());
        } else if (req == kGetProfileName || req == kGetIeqPresetName) {
            In in{data};
            int32_t id;
            if (!in.i32(&id)) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            std::lock_guard<std::mutex> l(mLock);
            const dax::Profile* p = mModel.profile(id);
            putCString(ret, req == kGetIeqPresetName ? mModel.ieqPresetName(id) : p ? p->name : "");
        } else if (req == kGetStoredParams) {
            // nabu's DMS answer on raphael: profile list {0}, flag set, no per-device caches; the decoders then
            // use their built-in tables. shortcut: no stored DAP params; serve DaxModel sets if a decoder needs them.
            putI32(ret, 1);
            putI32(ret, 0);
            putI32(ret, 1);
            putI32(ret, 0);
        } else {
            // GDAP: shortcut: raw DAP param reads (nabu packAndReceiveParam) not ported; libhwdap's one use, IEQ
            // preset names, is answered by the effect itself.
            (void)kGetDapParam, (void)kSetDapParam, (void)kSetSelectedTuning;
            ALOGW("handleRequest 0x%08x: not supported", req);
            return ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
        }
        return ScopedAStatus::ok();
    }

    // nabu registerClient/unregisterClient: clients keyed by type + uid; types 1..4 are decoders (DCCP, CLTP),
    // 7 is game DAP (DGEA). Every (un)registration sends all clients a {-1} DAP param update ('regc').
    ScopedAStatus registerCallback(int32_t id, const std::shared_ptr<IDmsCallbacks>& cb,
                                   const std::vector<uint8_t>& data) override {
        if (id != kDecoderClient) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        In in{data};
        int32_t type = -1, uid = 0;
        in.i32(&uid), in.i32(&type);  // libdmshal writes uid, then type
        if (!cb) {  // the Sony decoders register without a client: nabu logs it and keeps nothing
            ALOGW("registerClient got NULL client (type = %d, uid = %u)", type, uid);
            return ScopedAStatus::ok();
        }
        ALOGD("registerClient(type = %d, uid = %u)", type, uid);
        {
            std::lock_guard<std::mutex> l(mLock);
            uint32_t key = uint32_t(type) + uint32_t(uid);
            if (mClients.count(key)) {
                ALOGW("register uid already existing 0x%x", key);
            } else {
                mClients[key] = {type, cb};
                if (unsigned(type) - 1 < 4) mDecoders++;
            }
            if (unsigned(type) - 1 < 4) mLastCodec = type;
            else if (type == 7) mGameDap = 1;
        }
        broadcast(kRegc);
        return ScopedAStatus::ok();
    }
    ScopedAStatus unregisterCallback(int32_t id, const std::shared_ptr<IDmsCallbacks>&,
                                     const std::vector<uint8_t>& data) override {
        if (id != kDecoderClient) return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        In in{data};
        int32_t type = -1, uid = 0;
        in.i32(&uid), in.i32(&type);  // libdmshal writes uid, then type
        {
            std::lock_guard<std::mutex> l(mLock);
            auto it = mClients.find(uint32_t(type) + uint32_t(uid));
            if (it == mClients.end()) {
                ALOGE("unregisterClient() uid %u does not exist", uint32_t(type) + uint32_t(uid));
                return ScopedAStatus::ok();
            }
            int t = it->second.type;
            mClients.erase(it);
            if (unsigned(t) - 1 < 4) mDecoders--;
            if (t == 7) {
                mGameDap = 0;
                for (auto& [k, c] : mClients) mGameDap |= c.type == 7;
            }
        }
        broadcast(kRegc);
        return ScopedAStatus::ok();
    }
    ScopedAStatus registerVqeCallback(const std::shared_ptr<IVqeCallbacks>&) override { return ScopedAStatus::ok(); }
    ScopedAStatus unregisterVqeCallback(const std::shared_ptr<IVqeCallbacks>&) override {
        return ScopedAStatus::ok();
    }

  private:
    struct Client {
        int type;
        std::shared_ptr<IDmsCallbacks> cb;
    };
    static inline const std::vector<uint8_t> kRegc = {0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0};  // int64 0xffffffff
    std::map<uint32_t, Client> mClients;
    int mDecoders = 0, mLastCodec = 0, mGameDap = 0;
    int64_t mLastDeviceQueryMs = 0;
    std::mutex mLock;
    const std::string mXmlPath;
    dax::DaxModel mBase;
    dax::DaxModel mModel;
    dax::DaxState mState;
    struct timespec mMtime = {-1, 0};

    // onDapParamUpdate through libdmshal's DmsHalAidlCallBacks::onEvent (raw bytes). oneway, so no reply to wait on.
    void broadcast(const std::vector<uint8_t>& data) {
        std::vector<std::shared_ptr<IDmsCallbacks>> cbs;
        {
            std::lock_guard<std::mutex> l(mLock);
            for (auto& [k, c] : mClients) cbs.push_back(c.cb);
        }
        for (auto& cb : cbs)
            if (!cb->onEvent(kDecoderClient, data).isOk()) ALOGE("Call client failed");
    }

    int64_t intParam(uint32_t key) {  // mLock held
        switch (key) {
            case 0x41444556:  // ADEV: nabu stamps the query time (CLTM)
                timespec ts;
                clock_gettime(CLOCK_MONOTONIC, &ts);  // android::uptimeMillis
                mLastDeviceQueryMs = int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
                return mState.device;
            case 0x434c544d: return mLastDeviceQueryMs;  // CLTM
            case 0x434c5450: return mLastCodec;          // CLTP: last registered codec type
            case 0x44434350: return mDecoders != 0;      // DCCP: hasDecCP
            case 0x44474541: return mGameDap;            // DGEA: game DAP registered
            default: return dax::dmsIntParam(mModel, mState, key);
        }
    }

    bool reload() {  // mLock held. RLTF: reload the tuning XML, keep the state
        dax::DaxModel m;
        std::string err;
        if (!m.load(mXmlPath, &err)) {
            ALOGE("reload %s: %s", mXmlPath.c_str(), err.c_str());
            return false;
        }
        mBase = std::move(m);
        mModel = dax::applyState(mBase, mState);
        return true;
    }

    void refresh() {  // re-read the state file when the effect has rewritten it
        struct stat s{};
        if (stat(kStatePath, &s) != 0) s.st_mtim = {0, 0};
        if (s.st_mtim.tv_sec == mMtime.tv_sec && s.st_mtim.tv_nsec == mMtime.tv_nsec) return;
        mMtime = s.st_mtim;
        mState = dax::readState(kStatePath);
        mModel = dax::applyState(mBase, mState);
    }
};

}  // namespace

int main() {
    dax::DaxModel model;
    std::string err;
    const char* xml = kXmlPaths[access(kXmlPaths[0], R_OK) == 0 ? 0 : 1];
    if (!model.load(xml, &err)) {
        ALOGE("load %s: %s", xml, err.c_str());
        return 1;
    }
    ABinderProcess_setThreadPoolMaxThreadCount(1);
    auto dms = ndk::SharedRefBase::make<Dms>(std::move(model), xml);
    const std::string name = std::string(Dms::descriptor) + "/default";
    if (AServiceManager_addService(dms->asBinder().get(), name.c_str()) != STATUS_OK) {
        ALOGE("addService %s failed", name.c_str());
        return 1;
    }
    ALOGI("%s up (%s)", name.c_str(), xml);
    ABinderProcess_joinThreadPool();
    return 1;
}
