// The state file shared by the effect (writer) and the OSS DMS (reader), and the DMS integer parameters the
// Sony C2 decoders poll (libdeccfg DecDynamicConfig::checkShareConfig, answered by nabu
// DolbyManagerService::getIntParam).
#pragma once

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "DaxModel.h"

namespace dax {

struct DaxState {
    int profile = 0;
    bool dsOn = false;
    uint32_t device = 2;  // libhwdap device class (DapEngine::deviceClass)
    std::vector<std::tuple<int, int, Values>> sets;  // (profile, id, values) app settings, in file order
};

// Lines: "profile <p>", "dson <0|1>", "device <class>", "set <profile> <id> <values...>". Missing file = defaults.
DaxState readState(const std::string& path);

// Model with the state's settings applied (a copy of the XML defaults in `base`).
DaxModel applyState(const DaxModel& base, const DaxState& st);

// DMS getIntParam(key) for the keys the decoders ask: fourcc ints as libdeccfg sends them ("MKPS" = 0x53504b4d).
// Returns -1 for unknown keys, like the DMS.
int64_t dmsIntParam(const DaxModel& m, const DaxState& st, uint32_t key);

}  // namespace dax
