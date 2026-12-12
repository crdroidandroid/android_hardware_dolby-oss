# daxoss-dms

OSS `vendor.dolby.dms.IDms/default` for the Sony C2 Dolby decoders (`libdeccfg` -> `libdmshal`).

## Protocol (Sony libdmshal DmsHalAidl; payloads are android::Parcel bytes inside the byte[])
- `registerCallback(0x43445544 "CDUD", cb, Parcel{int32 uid, int32 type})` / `unregisterCallback`: type 3 = DDP,
  4 = AC-4, 7 = game DAP. Like nabu's registerClient: clients keyed by type + uid; each (un)registration sends every
  client `onEvent(CDUD, {ff ff ff ff 00 00 00 00})` (nabu's 'regc' {-1} DAP param update). The Sony decoders
  register with a **null** client, which nabu (and this service) only logs: nothing is kept or sent.
- `handleRequest` ids:

  | id | request | reply |
  |---|---|---|
  | GINT | int32[] keys | int64[] values (table below) |
  | GSDP | bool, int32 | nabu's answer `{int32[] {0}, true, 0 devices}` |
  | GADV / GCHC | - | int32 active device / channel count |
  | GATD / GATL / GSTD | int32 port (0 internal_speaker, 1 hdmi, 2 miracast, 3 headphone, 4 bluetooth, 5 usb, 6 other) | tuning device ids each followed by a space / that length / selected id |
  | GPFN / GIPN | int32 id | CString profile / IEQ preset name, "" if none |
  | GDAP | - | unsupported (raw DAP reads; libhwdap's one use, IEQ names, is answered by the effect) |
- `sendCommand`: SADV / SCHC set the device / channel count until the effect next rewrites the state; SINT with
  RLTF reloads the XML and sends an empty update to clients; NATC is accepted (not ported); SSTD and SDAP are
  unsupported: tuning selection goes through the effect (libhwdap param 4), the single state writer.
- GINT keys (multichar ints, nabu DolbyManagerService::getIntParam):

  | key | value |
  |---|---|
  | SPKM / SPKP | selected speaker tuning mono / portrait (orientation 0) |
  | ADEV | active device (libhwdap class: 2 speaker, 8 headphone, ...); stamps CLTM |
  | CLTM | uptime ms of the last ADEV query |
  | CLTP / DCCP / DGEA | last registered codec type / decoder clients > 0 / game DAP registered |
  | CHCT | effect output channel count (libhwdap setConfig) |
  | DAPO | DS on |
  | DEAM | DE amount: param 108 if 105 (DE enable) is on, else 0; -1 unknown |
  | APMO | mobility profile selected |
  | DVLA | volume-leveler-amount of the profile's endpoint for the active port |
  | DFSA / DDSA / DHSA | front / surround / height speaker angle of the active port's selected tuning |
  | DTFV | XML format_version, major * 1e6 + minor * 1e3 + maintenance |

Values come from `/data/vendor/dolby/daxoss.state` (written by libdaxoss: profile, DS on, device, channels, selected tunings, app settings)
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
