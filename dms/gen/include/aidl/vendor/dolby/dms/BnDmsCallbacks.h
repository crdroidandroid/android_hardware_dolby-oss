/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include "aidl/vendor/dolby/dms/IDmsCallbacks.h"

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
class BnDmsCallbacks : public ::ndk::BnCInterface<IDmsCallbacks> {
public:
  BnDmsCallbacks();
  virtual ~BnDmsCallbacks();
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) final;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) final;
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IDmsCallbacksDelegator : public BnDmsCallbacks {
public:
  explicit IDmsCallbacksDelegator(const std::shared_ptr<IDmsCallbacks> &impl) : _impl(impl) {
     int32_t _impl_ver = 0;
     if (!impl->getInterfaceVersion(&_impl_ver).isOk()) {;
        __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "Delegator failed to get version of the implementation.");
     }
     if (_impl_ver != IDmsCallbacks::version) {
        __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "Mismatched versions of delegator and implementation is not allowed.");
     }
  }

  ::ndk::ScopedAStatus onEvent(int32_t in_id, const std::vector<uint8_t>& in_data) override {
    return _impl->onEvent(in_id, in_data);
  }
  ::ndk::ScopedAStatus handleEvent(int32_t in_id, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) override {
    return _impl->handleEvent(in_id, in_data, _aidl_return);
  }
protected:
private:
  std::shared_ptr<IDmsCallbacks> _impl;
};

}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
