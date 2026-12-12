# daxoss-dms

OSS `vendor.dolby.dms.IDms/default` for the Sony C2 Dolby decoders (`libdeccfg` -> `libdmshal`).

## What the decoders use
- `registerCallback(0x43445544 "CDUD", cb, Parcel{int32 type, int32 uid})` / `unregisterCallback`: type 3 = DDP,
  4 = AC-4. nabu's DMS never pushes params to them; neither does this one.
- `handleRequest(0x47494e54 "GINT", Parcel{int32[] keys})` -> `Parcel{int64[] values}`, polled by
  `DecDynamicConfig::checkShareConfig`. Keys, as fourcc ints of the strings libdeccfg holds:

  | key | meaning (nabu DolbyManagerService::getIntParam) | decoder use |
  |---|---|---|
  | MKPS | mono internal speaker | mono speaker flag |
  | PKPS | speaker portrait mode | orientation flag |
  | VEDA | active device (libhwdap class: 2 speaker, 8 headphone, ...) | DecConfig::setActiveDevice |
  | TCHC | channel count | DecDynamicConfig vtable +0x98 (not identified) |
  | OPAD | DS on | internal DAP on/off (deon, dea, dvlo) |
  | MAED | DE amount: param 108 if 105 (DE enable) is on, else 0; -1 unknown | `dea` |
  | OMPA | mobility profile selected | mobility flag |
- `handleRequest(0x47534450 "GSDP", Parcel{bool, int32})` -> nabu's answer: `{int32[] {0}, true, 0 devices}`.

Values come from `/data/vendor/dolby/daxoss.state` (written by libdaxoss: profile, DS on, device, app settings)
and the DAX XML, through the effect's own DaxModel (`core/DaxState.cpp`), re-read when the file changes.

## Notes
- It must use the vendor libbinder (`/dev/vndbinder`): the decoders run in vendor processes. SELinux: a
  `vndservice_contexts` label for `vendor.dolby.dms.IDms/default` and `find` for `mediacodec`, `add` for the service.
- With nabu's HIDL DMS (uninitialised DsManager) the decoders read DS off / DE -1; this service reports the real
  toggle. With DS off its decoder output is bit-identical to the nabu-DMS run.

## Regenerate dms/gen
    aidl --lang=ndk --stability=vintf --structured --version=1 \
        --hash=5c2581dfb90f07602031a9d4d0bf34575da57bb5 -I dms/aidl -o dms/gen/src -h dms/gen/include \
        dms/aidl/vendor/dolby/dms/*.aidl
