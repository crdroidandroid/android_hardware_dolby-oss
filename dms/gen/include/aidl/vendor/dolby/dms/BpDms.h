/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include "aidl/vendor/dolby/dms/IDms.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace vendor {
namespace dolby {
namespace dms {
class BpDms : public ::ndk::BpCInterface<IDms> {
public:
  explicit BpDms(const ::ndk::SpAIBinder& binder);
  virtual ~BpDms();

  ::ndk::ScopedAStatus sendCommand(int32_t in_cmd, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus handleRequest(int32_t in_req, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) override;
  ::ndk::ScopedAStatus registerCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus unregisterCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus registerVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) override;
  ::ndk::ScopedAStatus unregisterVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) override;
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) override;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) override;
  int32_t _aidl_cached_version = -1;
  std::string _aidl_cached_hash = "-1";
  std::mutex _aidl_cached_hash_mutex;
};
}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
