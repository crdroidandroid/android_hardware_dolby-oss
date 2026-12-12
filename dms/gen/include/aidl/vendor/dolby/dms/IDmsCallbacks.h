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
class IDmsCallbacksDelegator;

class IDmsCallbacks : public ::ndk::ICInterface {
public:
  typedef IDmsCallbacksDelegator DefaultDelegator;
  static const char* descriptor;
  IDmsCallbacks();
  virtual ~IDmsCallbacks();

  static inline const int32_t version = 1;
  static inline const std::string hash = "5c2581dfb90f07602031a9d4d0bf34575da57bb5";
  static constexpr uint32_t TRANSACTION_onEvent = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_handleEvent = FIRST_CALL_TRANSACTION + 1;

  static std::shared_ptr<IDmsCallbacks> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IDmsCallbacks>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IDmsCallbacks>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IDmsCallbacks>& impl);
  static const std::shared_ptr<IDmsCallbacks>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus onEvent(int32_t in_id, const std::vector<uint8_t>& in_data) = 0;
  virtual ::ndk::ScopedAStatus handleEvent(int32_t in_id, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) = 0;
private:
  static std::shared_ptr<IDmsCallbacks> default_impl;
};
class IDmsCallbacksDefault : public IDmsCallbacks {
public:
  ::ndk::ScopedAStatus onEvent(int32_t in_id, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus handleEvent(int32_t in_id, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
