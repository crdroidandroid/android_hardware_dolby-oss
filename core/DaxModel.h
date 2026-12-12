// OSS replacement for the Dolby DMS logic (nabu libdlbdsservice, DAX 3.x tuning files): parses dax-default.xml,
// keeps per-profile user settings and computes the DAP parameter sets the effect sends to the DSP.
// Behaviour follows the recovered tables in the raphael-6-12 notes (tools/dolby/dms_tables.md).
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dax {

using Values = std::vector<int32_t>;
using ValueMap = std::map<std::string, Values>;  // XML element (or composite key) -> values
using ParamSet = std::map<std::string, Values>;  // DAP fourcc name (lower case, e.g. "deon") -> values

enum Endpoint { kSpeaker = 0, kHeadphone = 1, kOther = 2, kNumEndpoints = 3 };

struct Tuning {
    std::string name;
    Endpoint endpoint = kOther;
    bool mono = false;
    int orientation = 0;
    int channels = 2;
    std::vector<std::string> ports;  // endpoint_port of each device_id
    std::vector<std::string> ids;    // device_id ids
    ValueMap values;
};

struct ProfileState {
    ValueMap common;                     // profile-level <data> elements
    ValueMap endpoint[kNumEndpoints];    // <endpoint_type> elements
    int ieqPreset[kNumEndpoints] = {0, 0, 0};
    Values geqGains;                     // profile GEQ preset (preset id == profile id)
};

struct Profile {
    int id = 0;
    std::string name;
    std::string group;  // "default" or "mobility"
    ProfileState defaults;
    ProfileState cur;
};

class DaxModel {
  public:
    bool load(const std::string& xmlPath, std::string* err);

    // DMS-equivalent controls (LunarisDolby ids 101..116, see setParameter in the .cpp).
    bool setParameter(int profile, int id, Values values);
    bool getParameter(int profile, int id, Values* out) const;
    void resetProfile(int profile);
    bool hasProfile(int profile) const { return mProfiles.count(profile) != 0; }
    const Profile* profile(int id) const {
        auto it = mProfiles.find(id);
        return it == mProfiles.end() ? nullptr : &it->second;
    }

    // Param sets for the selected profile: per-device (tuning) and the profile-level set (device 0x40000000).
    // deviceSet() is not const: like the DMS, a device keeps the IEQ bands it last had while ieq-enable is off,
    // so call it for every tuning on each change (as the DMS does for every device).
    ParamSet deviceSet(int profile, const Tuning& t);
    ParamSet sharedSet(int profile) const;

    const Tuning* tuningByName(const std::string& name) const;
    const Tuning* tuningForPort(const std::string& port) const;  // first tuning with a device on this port

    // Tuning devices (device_id ids) per endpoint port, in XML order; DMS Port enum order is kPorts.
    static constexpr const char* kPorts[] = {"internal_speaker", "hdmi", "miracast", "headphone",
                                             "bluetooth",        "usb",  "other"};
    static constexpr int kNumPorts = 7;
    std::vector<std::string> tuningDevices(const std::string& port) const;
    std::string defaultTuningDevice(const std::string& port) const;  // "default_<port>", else the first
    const Tuning* tuningForDevice(const std::string& port, const std::string& id) const;
    std::string ieqPresetName(int id) const;
    int formatVersion() const { return mFormatVersion; }  // <format_version>: major * 1e6 + minor * 1e3 + maint

  private:
    struct Preset {
        Values freqs, gains;
    };
    std::map<int, Preset> mIeq, mGeq;
    std::map<int, std::string> mIeqNames;
    int mFormatVersion = -1;
    std::map<int, Profile> mProfiles;
    std::vector<Tuning> mTunings;
    std::map<std::string, Values> mLastIebs;  // tuning name -> iebs last applied with ieq-enable on

    bool setEndpointValue(ProfileState& s, int ep, const std::string& elem, const Values& v);
};

}  // namespace dax
