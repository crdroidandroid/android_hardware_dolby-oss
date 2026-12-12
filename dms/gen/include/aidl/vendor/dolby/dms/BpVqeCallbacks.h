/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include "aidl/vendor/dolby/dms/IVqeCallbacks.h"

#include <android/binder_ibinder.h>

namespace aidl {
namespace vendor {
namespace dolby {
namespace dms {
class BpVqeCallbacks : public ::ndk::BpCInterface<IVqeCallbacks> {
public:
  explicit BpVqeCallbacks(const ::ndk::SpAIBinder& binder);
  virtual ~BpVqeCallbacks();

  ::ndk::ScopedAStatus onAudioTrackChange(int32_t in_a, int32_t in_b, int32_t in_c, int32_t in_d, int32_t in_e, int32_t in_f, int32_t in_g) override;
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
