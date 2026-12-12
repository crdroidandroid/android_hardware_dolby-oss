# Dolby Codec2 decoders (AC-3 / E-AC-3 / JOC / AC-4)

Source: Sony Xperia 1 VII DAX3 3.7 drop, as packaged by Evolution-X `hardware_dolby` (cnb-aidl):
`vendor.dolby.media.c2-default-service-dax` (Evo binary-patches it for Android 17), `libcodec2_store_dolby`,
`libcodec2_soft_ddpdec` (c2.dolby.eac3.decoder: AC-3, E-AC-3, E-AC-3 JOC), `libcodec2_soft_ac4dec`
(c2.dolby.ac4.decoder), `libdeccfg`, `libdmshal`, `libdapparamstorage`, `libdlbpreg`, `vendor.dolby.dms-V1-ndk`,
`vendor.dolby.hardware.dms@2.0`. All 64-bit.

## Dependencies
- The decoders run a decoder-side DAP configured by `libdeccfg` (`DecConfig`, `DecDynamicConfig`). Its only link
  to the DMS is `DmsHal::create()` (`libdmshal`), which tries the AIDL DMS, then the HIDL DMS
  (`vendor.dolby.hardware.dms@2.0`). Without either, `libdeccfg` uses built-in profile tables (`DecParamArray`).
- Missing on raphael's vendor partition for the C2 service: `libcodec2_aidl`, `android.hardware.media.c2-V1-ndk`.
  raphael's Codec2 is HIDL-selected, and the service then registers the HIDL store
  (`android.hardware.media.c2@1.0::IComponentStore/default9`), so link stubs are enough
  (notes `tools/dolby/c2aidl_stub.c`). A ROM build would add the real libraries instead.

## Standalone test (`test/c2dec_test.cpp`)
Loads a decoder library via `CreateCodec2Factory`, queues frames, writes PCM. Build (arm64, platform libc++):

    clang++ (NDK aarch64-linux-android30) -std=c++17 -nostdinc++ -isystem <__config_site with __1 ABI>
      -isystem <NDK libc++ headers> -isystem frameworks/av/media/codec2/{core,vndk}/include (+ libhardware,
      system/core, logging, libbase headers) -nostdlib++ test/c2dec_test.cpp
      -l:libc++.so -l:libcodec2_vndk.so -l:libcodec2.so (device copies) -Wl,--allow-shlib-undefined

Results on raphael (2026-12-12):
- AC-3 5.1 and E-AC-3 2.0 (made with ffmpeg's encoder): decoded, 0 errors, 48 kHz stereo, correct 440 Hz
  tone. Works with and without a DMS.
- AC-4 (Dolby AC-4 SDK 1.4.0 example, bitstream v2, 25 fps): the decoder takes sync frames (`AC 40 FF FF` +
  24-bit size, like MPEG4Extractor), reports "Decode success" for every frame, but the output is digital zero.
  It's the same with and without a DMS, and the same with the dac4 config buffer sent first. Raw frames without
  the sync header give no output at all.

Through the framework (service registered, NDK MediaCodec + MediaExtractor on mp4), 2026-12-12:
- AC-3 5.1 / E-AC-3: decoded with signal.
- AC-4 (Dolby SDK 1.4.0: 2ch 29.97 fps, 6ch 25 fps, IMS): every frame reports success, output is 2048-sample
  frames of digital zero, and the output timestamp is stuck at -66000. Ruled out: input framing (the core gets the
  right payload), timestamps, DMS settings, virtualizer endpoint. Only this library's core is obfuscated, with
  anti-debug (`SONYfunctionN`, hwbp). Suspect a silent protection or binding response. Open.
