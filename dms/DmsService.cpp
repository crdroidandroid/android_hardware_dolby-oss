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
#include <mutex>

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

class Dms : public BnDms {
  public:
    explicit Dms(dax::DaxModel base) : mBase(std::move(base)), mModel(mBase) {}

    ScopedAStatus sendCommand(int32_t cmd, const std::vector<uint8_t>& data) override {
        ALOGD("sendCommand 0x%08x (%zu bytes): ignored", cmd, data.size());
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
                int64_t v = dax::dmsIntParam(mModel, mState, uint32_t(key));
                put(ret, &v, 8);
            }
        } else if (req == kGetStoredParams) {
            // nabu's DMS answer on raphael: profile list {0}, flag set, no per-device caches; the decoders then
            // use their built-in tables. shortcut: no stored DAP params; serve DaxModel sets if a decoder needs them.
            putI32(ret, 1);
            putI32(ret, 0);
            putI32(ret, 1);
            putI32(ret, 0);
        } else {
            ALOGW("handleRequest 0x%08x: not supported", req);
            return ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
        }
        return ScopedAStatus::ok();
    }

    ScopedAStatus registerCallback(int32_t id, const std::shared_ptr<IDmsCallbacks>&,
                                   const std::vector<uint8_t>& data) override {
        // The decoders only register to get DAP param pushes, which nabu's DMS never sends them.
        In in{data};
        int32_t type = -1, uid = 0;
        in.i32(&type), in.i32(&uid);
        ALOGD("registerCallback 0x%08x type %d uid %08x", id, type, uid);
        return id == kDecoderClient ? ScopedAStatus::ok() : ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    ScopedAStatus unregisterCallback(int32_t id, const std::shared_ptr<IDmsCallbacks>&,
                                     const std::vector<uint8_t>&) override {
        return id == kDecoderClient ? ScopedAStatus::ok() : ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
    ScopedAStatus registerVqeCallback(const std::shared_ptr<IVqeCallbacks>&) override { return ScopedAStatus::ok(); }
    ScopedAStatus unregisterVqeCallback(const std::shared_ptr<IVqeCallbacks>&) override {
        return ScopedAStatus::ok();
    }

  private:
    std::mutex mLock;
    const dax::DaxModel mBase;
    dax::DaxModel mModel;
    dax::DaxState mState;
    struct timespec mMtime = {-1, 0};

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
    auto dms = ndk::SharedRefBase::make<Dms>(std::move(model));
    const std::string name = std::string(Dms::descriptor) + "/default";
    if (AServiceManager_addService(dms->asBinder().get(), name.c_str()) != STATUS_OK) {
        ALOGE("addService %s failed", name.c_str());
        return 1;
    }
    ALOGI("%s up (%s)", name.c_str(), xml);
    ABinderProcess_joinThreadPool();
    return 1;
}
