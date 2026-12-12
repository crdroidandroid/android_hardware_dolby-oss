#include "DaxState.h"

#include <fstream>
#include <sstream>

namespace dax {

DaxState readState(const std::string& path) {
    DaxState st;
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) {
        std::istringstream ls(line);
        std::string kind;
        int64_t a;
        int b, x;
        if (!(ls >> kind >> a)) continue;
        if (kind == "profile") {
            st.profile = int(a);
        } else if (kind == "dson") {
            st.dsOn = a != 0;
        } else if (kind == "device") {
            st.device = uint32_t(a);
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

int64_t dmsIntParam(const DaxModel& m, const DaxState& st, uint32_t key) {
    const Tuning* spk = m.tuningForPort("internal_speaker");
    Values de, amount;
    const Profile* p = m.profile(st.profile);
    switch (key) {
        case 0x53504b4d:  // MKPS: DsManager::isMonoInternalSpeaker
            return spk && spk->mono;
        case 0x53504b50:  // PKPS: DsManager::isSpeakerPortraitMode
            return spk && spk->orientation == 0;
        case 0x41444556:  // VEDA: active device
            return st.device;
        case 0x43484354:  // TCHC: channel count
            // shortcut: the DMS reports the count libhwdap last set (2 on every raphael route); track it if a
            // multichannel route appears.
            return 2;
        case 0x4441504f:  // OPAD: DsManager::getDsOn
            return st.dsOn;
        case 0x4445414d:  // MAED: getDialogEnhancerAmount: params 105 (enable) and 108 (amount), 0 when DE off
            if (!m.getParameter(st.profile, 105, &de) || !m.getParameter(st.profile, 108, &amount) || de.empty() ||
                amount.empty())
                return -1;
            return de[0] ? amount[0] : 0;
        case 0x41504d4f:  // OMPA: DsManager::isMobilityProfileSelected
            return p && p->group == "mobility";
        default:
            return -1;
    }
}

}  // namespace dax
