// The state file shared by the effect (the only writer) and the OSS DMS (reader), and the DMS integer parameters
// (nabu DolbyManagerService::getIntParam) the Sony C2 decoders poll through libdeccfg checkShareConfig.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "DaxModel.h"

namespace dax {

struct DaxState {
    int profile = 0;
    bool dsOn = false;
    uint32_t device = 2;  // device class as libhwdap reports it to the DMS (setActiveDevice)
    int channels = 2;     // output channel count as libhwdap reports it (setChannelCount)
    std::map<std::string, std::string> tuning;  // endpoint port -> selected tuning device (default if absent)
    std::vector<std::tuple<int, int, Values>> sets;  // (profile, id, values) app settings, in file order
};

// Lines: "profile <p>", "dson <0|1>", "device <class>", "channels <n>", "tuning <port> <device id>",
// "set <profile> <id> <values...>". Missing file = defaults.
DaxState readState(const std::string& path);

// Model with the state's settings applied (a copy of the XML defaults in `base`).
DaxModel applyState(const DaxModel& base, const DaxState& st);

// Selected tuning device for a port, and its tuning (nullptr if the port has none).
std::string selectedDevice(const DaxModel& m, const DaxState& st, const std::string& port);
const Tuning* selectedTuning(const DaxModel& m, const DaxState& st, const std::string& port);

// Endpoint port of a libhwdap device class (2 speaker, 8 headphone, 0x80 bluetooth, 0x4000 usb, 0x400 hdmi).
const char* portForDevice(uint32_t deviceClass);

// DMS getIntParam(key) for the keys that depend on settings and tuning; fourcc ints as libdeccfg sends them
// ("MKPS" = 0x53504b4d). Returns -1 for keys it does not answer (the DMS answers the client-count ones).
int64_t dmsIntParam(const DaxModel& m, const DaxState& st, uint32_t key);

}  // namespace dax
