/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace vendor {
namespace dolby {
namespace dms {
class IVqeCallbacksDelegator;

class IVqeCallbacks : public ::ndk::ICInterface {
public:
  typedef IVqeCallbacksDelegator DefaultDelegator;
  static const char* descriptor;
  IVqeCallbacks();
  virtual ~IVqeCallbacks();

  static inline const int32_t version = 1;
  static inline const std::string hash = "5c2581dfb90f07602031a9d4d0bf34575da57bb5";
  static constexpr uint32_t TRANSACTION_onAudioTrackChange = FIRST_CALL_TRANSACTION + 0;

  static std::shared_ptr<IVqeCallbacks> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IVqeCallbacks>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IVqeCallbacks>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IVqeCallbacks>& impl);
  static const std::shared_ptr<IVqeCallbacks>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onAudioTrackChange(int32_t in_a, int32_t in_b, int32_t in_c, int32_t in_d, int32_t in_e, int32_t in_f, int32_t in_g) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) = 0;
private:
  static std::shared_ptr<IVqeCallbacks> default_impl;
};
class IVqeCallbacksDefault : public IVqeCallbacks {
public:
  ::ndk::ScopedAStatus onAudioTrackChange(int32_t in_a, int32_t in_b, int32_t in_c, int32_t in_d, int32_t in_e, int32_t in_f, int32_t in_g) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
