/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include "aidl/vendor/dolby/dms/IVqeCallbacks.h"

#include <android/binder_ibinder.h>
#include <cassert>

#ifndef __BIONIC__
#ifndef __assert2
#define __assert2(a,b,c,d) ((void)0)
#endif
#endif

namespace aidl {
namespace vendor {
namespace dolby {
namespace dms {
class BnVqeCallbacks : public ::ndk::BnCInterface<IVqeCallbacks> {
public:
  BnVqeCallbacks();
  virtual ~BnVqeCallbacks();
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) final;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) final;
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IVqeCallbacksDelegator : public BnVqeCallbacks {
public:
  explicit IVqeCallbacksDelegator(const std::shared_ptr<IVqeCallbacks> &impl) : _impl(impl) {
     int32_t _impl_ver = 0;
     if (!impl->getInterfaceVersion(&_impl_ver).isOk()) {;
        __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "Delegator failed to get version of the implementation.");
     }
     if (_impl_ver != IVqeCallbacks::version) {
        __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "Mismatched versions of delegator and implementation is not allowed.");
     }
  }

  ::ndk::ScopedAStatus onAudioTrackChange(int32_t in_a, int32_t in_b, int32_t in_c, int32_t in_d, int32_t in_e, int32_t in_f, int32_t in_g) override {
    return _impl->onAudioTrackChange(in_a, in_b, in_c, in_d, in_e, in_f, in_g);
  }
protected:
private:
  std::shared_ptr<IVqeCallbacks> _impl;
};

}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
