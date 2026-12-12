/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include "aidl/vendor/dolby/dms/IDmsCallbacks.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace vendor {
namespace dolby {
namespace dms {
class BpDmsCallbacks : public ::ndk::BpCInterface<IDmsCallbacks> {
public:
  explicit BpDmsCallbacks(const ::ndk::SpAIBinder& binder);
  virtual ~BpDmsCallbacks();

  ::ndk::ScopedAStatus onEvent(int32_t in_id, const std::vector<uint8_t>& in_data) override;
  ::ndk::ScopedAStatus handleEvent(int32_t in_id, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) override;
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
