#!/bin/sh
# Test build of libdaxoss.so (ARM32) with the NDK, for on-device tests without a ROM build.
# Needs: NDK (NDK=), AOSP headers libhardware/include, system/media/audio/include, system/core/{libcutils,libsystem,libutils}/include,
# system/logging/liblog/include and expat.h under AOSP= (sparse clones are enough), and a device libexpat.so (EXPAT=).
set -e
cd "$(dirname "$0")"
B=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
mkdir -p out
$B/armv7a-linux-androideabi30-clang++ -std=c++17 -O2 -fPIC -shared -fvisibility=hidden -Wall -Werror \
    -Wno-missing-field-initializers -static-libstdc++ \
    -isystem $AOSP/libhardware/include -isystem $AOSP/media/audio/include -isystem $AOSP/core/libcutils/include \
    -isystem $AOSP/core/libsystem/include -isystem $AOSP/core/libutils/include -isystem $AOSP/logging/liblog/include \
    -isystem $AOSP/expat \
    core/DapEngine.cpp core/DaxModel.cpp core/DaxState.cpp core/DaxXml.cpp effect/DapEffect.cpp "$EXPAT" -llog -ldl \
    -Wl,-soname,libdaxoss.so -o out/libdaxoss.so
echo out/libdaxoss.so
