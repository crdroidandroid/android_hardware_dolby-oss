/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: /home/nato66613/tools/dl-buildtools/android-15/aidl --lang=ndk --stability=vintf --structured --version=1 --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I aidl -o gen/src -h gen/include aidl/vendor/dolby/dms/IDms.aidl aidl/vendor/dolby/dms/IDmsCallbacks.aidl aidl/vendor/dolby/dms/IVqeCallbacks.aidl
 */
#pragma once

#include "aidl/vendor/dolby/dms/IDms.h"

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
class BnDms : public ::ndk::BnCInterface<IDms> {
public:
  BnDms();
  virtual ~BnDms();
  ::ndk::ScopedAStatus getInterfaceVersion(int32_t* _aidl_return) final;
  ::ndk::ScopedAStatus getInterfaceHash(std::string* _aidl_return) final;
protected:
  ::ndk::SpAIBinder createBinder() override;
private:
};
class IDmsDelegator : public BnDms {
public:
  explicit IDmsDelegator(const std::shared_ptr<IDms> &impl) : _impl(impl) {
     int32_t _impl_ver = 0;
     if (!impl->getInterfaceVersion(&_impl_ver).isOk()) {;
        __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "Delegator failed to get version of the implementation.");
     }
     if (_impl_ver != IDms::version) {
        __assert2(__FILE__, __LINE__, __PRETTY_FUNCTION__, "Mismatched versions of delegator and implementation is not allowed.");
     }
  }

  ::ndk::ScopedAStatus sendCommand(int32_t in_cmd, const std::vector<uint8_t>& in_data) override {
    return _impl->sendCommand(in_cmd, in_data);
  }
  ::ndk::ScopedAStatus handleRequest(int32_t in_req, const std::vector<uint8_t>& in_data, std::vector<uint8_t>* _aidl_return) override {
    return _impl->handleRequest(in_req, in_data, _aidl_return);
  }
  ::ndk::ScopedAStatus registerCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) override {
    return _impl->registerCallback(in_id, in_cb, in_data);
  }
  ::ndk::ScopedAStatus unregisterCallback(int32_t in_id, const std::shared_ptr<::aidl::vendor::dolby::dms::IDmsCallbacks>& in_cb, const std::vector<uint8_t>& in_data) override {
    return _impl->unregisterCallback(in_id, in_cb, in_data);
  }
  ::ndk::ScopedAStatus registerVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) override {
    return _impl->registerVqeCallback(in_cb);
  }
  ::ndk::ScopedAStatus unregisterVqeCallback(const std::shared_ptr<::aidl::vendor::dolby::dms::IVqeCallbacks>& in_cb) override {
    return _impl->unregisterVqeCallback(in_cb);
  }
protected:
private:
  std::shared_ptr<IDms> _impl;
};

}  // namespace dms
}  // namespace dolby
}  // namespace vendor
}  // namespace aidl
