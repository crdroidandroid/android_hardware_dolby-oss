#include "DaxState.h"

#include <fstream>
#include <sstream>

namespace dax {

DaxState readState(const std::string& path) {
    DaxState st;
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) {
        std::istringstream ls(line);
        std::string kind, port, id;
        int64_t a;
        int b, x;
        if (!(ls >> kind)) continue;
        if (kind == "tuning") {
            if (ls >> port >> id) st.tuning[port] = id;
            continue;
        }
        if (!(ls >> a)) continue;
        if (kind == "profile") {
            st.profile = int(a);
        } else if (kind == "dson") {
            st.dsOn = a != 0;
        } else if (kind == "device") {
            st.device = uint32_t(a);
        } else if (kind == "channels") {
            st.channels = int(a);
        } else if (kind == "set" && ls >> b) {
            Values v;
            while (ls >> x) v.push_back(x);
            st.sets.emplace_back(int(a), b, v);
        }
    }
    return st;
}

DaxModel applyState(const DaxModel& base, const DaxState& st) {
    DaxModel m = base;
    for (auto& [p, id, v] : st.sets) m.setParameter(p, id, v);
    return m;
}

std::string selectedDevice(const DaxModel& m, const DaxState& st, const std::string& port) {
    auto it = st.tuning.find(port);
    if (it != st.tuning.end() && m.tuningForDevice(port, it->second)) return it->second;
    return m.defaultTuningDevice(port);
}

const Tuning* selectedTuning(const DaxModel& m, const DaxState& st, const std::string& port) {
    return m.tuningForDevice(port, selectedDevice(m, st, port));
}

const char* portForDevice(uint32_t dev) {
    switch (dev) {
        case 0x2: return "internal_speaker";
        case 0x8: return "headphone";
        case 0x80: return "bluetooth";
        case 0x4000: return "usb";
        case 0x400: return "hdmi";
        // shortcut: 0x8000 (libhwdap's remote-submix/proxy bucket) is put on "other"; nabu's own map was not
        // recovered. Revisit if a cast route ever reaches the DMS.
        default: return "other";
    }
}

namespace {
int64_t first(const ValueMap& m, const char* elem, int64_t def) {
    auto it = m.find(elem);
    return it == m.end() || it->second.empty() ? def : it->second[0];
}
}  // namespace

// Keys are multichar ints as libdeccfg sends them ('SPKM' = 0x53504b4d). Runtime keys (CLTM, CLTP, DCCP, DGEA)
// depend on DMS clients and are answered by the service. nabu's "DsManager not initialised" fallbacks are not
// mirrored: this state is always loaded.
int64_t dmsIntParam(const DaxModel& m, const DaxState& st, uint32_t key) {
    const Tuning* spk = selectedTuning(m, st, "internal_speaker");
    const Tuning* cur = selectedTuning(m, st, portForDevice(st.device));  // DsManager port of the active device
    const Profile* p = m.profile(st.profile);
    Values a, b;
    switch (key) {
        case 0x53504b4d:  // SPKM: DsManager::isMonoInternalSpeaker
            return spk && spk->mono;
        case 0x53504b50:  // SPKP: DsManager::isSpeakerPortraitMode
            return spk && spk->orientation == 0;
        case 0x41444556:  // ADEV: active device
            return st.device;
        case 0x43484354:  // CHCT: channel count
            return st.channels;
        case 0x4441504f:  // DAPO: DsManager::getDsOn
            return st.dsOn;
        case 0x4445414d:  // DEAM: getDialogEnhancerAmount: params 105 (enable) and 108 (amount), 0 when DE off
            if (!m.getParameter(st.profile, 105, &a) || !m.getParameter(st.profile, 108, &b) || a.empty() ||
                b.empty())
                return -1;
            return a[0] ? b[0] : 0;
        case 0x41504d4f:  // APMO: DsManager::isMobilityProfileSelected
            return p && p->group == "mobility";
        case 0x44564c41:  // DVLA: volume-leveler-amount of the selected profile's endpoint for the active port
            if (!p || !cur) return 0;
            return first(p->cur.endpoint[cur->endpoint], "volume-leveler-amount",
                         first(p->cur.common, "volume-leveler-amount", 0));
        case 0x44465341:  // DFSA / DDSA / DHSA: speaker angles of the active port's selected tuning
            return cur ? first(cur->values, "virtualizer-front-speaker-angle", 0) : -1;
        case 0x44445341:
            return cur ? first(cur->values, "virtualizer-surround-speaker-angle", 0) : -1;
        case 0x44485341:
            return cur ? first(cur->values, "virtualizer-height-speaker-angle", 0) : -1;
        case 0x44544656:  // DTFV: tuning XML format version, major * 1e6 + minor * 1e3 + maintenance
            return m.formatVersion();
        default:
            return -1;
    }
}

}  // namespace dax
