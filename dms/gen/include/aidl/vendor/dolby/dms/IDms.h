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
#include <aidl/vendor/dolby/dms/IDmsCallbacks.h>
#include <aidl/vendor/dolby/dms/IVqeCallbacks.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::vendor::dolby::dms {
class IDmsCallbacks;
class IVqeCallbacks;
}  // namespace aidl::vendor::dolby::dms
namespace aidl {
namespace vendor {
namespace dolby {
namespace dms {
class IDmsDelegator;

class IDms : public ::ndk::ICInterface {
public:
  typedef IDmsDelegator DefaultDelegator;
  static const char* descriptor;
  IDms();
  virtual ~IDms();

  static inline const int32_t version = 1;
  static inline const std::string hash = "5c2581dfb90f07602031a9d4d0bf34575da57bb5";
  static constexpr uint32_t TRANSACTION_sendCommand = FIRST_CALL_TRANSACTION + 0;
  static constexpr uint32_t TRANSACTION_handleRequest = FIRST_CALL_TRANSACTION + 1;
  static constexpr uint32_t TRANSACTION_registerCallback = FIRST_CALL_TRANSACTION + 2;
  static constexpr uint32_t TRANSACTION_unregisterCallback = FIRST_CALL_TRANSACTION + 3;
  static constexpr uint32_t TRANSACTION_registerVqeCallback = FIRST_CALL_TRANSACTION + 4;
  static constexpr uint32_t TRANSACTION_unregisterVqeCallback = FIRST_CALL_TRANSACTION + 5;

  static std::shared_ptr<IDms> fromBinder(const ::ndk::SpAIBinder& binder);
  static binder_status_t writeToParcel(AParcel* parcel, const std::shared_ptr<IDms>& instance);
  static binder_status_t readFromParcel(const AParcel* parcel, std::shared_ptr<IDms>* instance);
  static bool setDefaultImpl(const std::shared_ptr<IDms>& impl);
  static const std::shared_ptr<IDms>& getDefaultImpl();
  virtual ::ndk::ScopedAStatus sendCommand(int32_t in_cmd, const std::vector<uint8_t>& in_data) = 0;
  virtual ::ndk::ScopedAStatus handleRequest(int32_t in_req, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus registerCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) = 0;
  virtual ::ndk::ScopedAStatus unregisterCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) = 0;
  virtual ::ndk::ScopedAStatus registerVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) = 0;
  virtual ::ndk::ScopedAStatus unregisterVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) = 0;
  virtual ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) = 0;
private:
  static std::shared_ptr<IDms> default_impl;
};
class IDmsDefault : public IDms {
public:
  ::ndk::ScopedAStatus sendCommand(int32_t in_cmd, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus handleRequest(int32_t in_req, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) override;
  ::ndk::ScopedAStatus registerCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus unregisterCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus registerVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) override;
  ::ndk::ScopedAStatus unregisterVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) override;
  ::ndk::SpAIBinder asBinder() override;
  bool isRemote() override;
};
}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
