#include "DaxModel.h"

#include <algorithm>
#include <cstdlib>

#include "DaxXml.h"

namespace dax {

namespace {

// Simple 1:1 copies: DAP name <- XML element. Profile-level elements land in the shared set, endpoint/tuning ones
// in the device set (DMS SimpleTranslator table; ids in the notes).
const std::pair<const char*, const char*> kSimple[] = {
    {"aoon", "audio-optimizer-enable"},       {"arde", "regulator-speaker-dist-enable"},
    {"ards", "regulator-distortion-slope"},   {"arod", "regulator-overdrive"},
    {"aron", "regulator-enable"},             {"artp", "regulator-timbre-preservation"},
    {"beb", "bass-enhancer-boost"},           {"becf", "bass-enhancer-cutoff-frequency"},
    {"beon", "bass-enhancer-enable"},         {"bew", "bass-enhancer-width"},
    {"bmde", "bass-mbdrc-enable"},            {"ceon", "complex-equalizer-enable"},
    {"ded", "dialog-enhancer-ducking"},       {"dfsa", "virtualizer-front-speaker-angle"},
    {"dhfm", "height-filter-mode"},           {"dhsa", "virtualizer-height-speaker-angle"},
    {"dplp", "peak-value"},                   {"dsa", "virtualizer-surround-speaker-angle"},
    {"dsb", "surround-boost"},                {"dvla", "volume-leveler-amount"},
    {"dvlc", "volume-leveler-compressor-enable"}, {"dvle", "volume-leveler-enable"},
    {"dvli", "volume-leveler-in-target"},     {"dvlo", "volume-leveler-out-target"},
    {"dvmc", "volume-modeler-calibration"},   {"dvme", "volume-modeler-enable"},
    {"geon", "graphic-equalizer-enable"},     {"hpaa", "hearing-protection-attenuation-attack-time"},
    {"hpar", "hearing-protection-attenuation-release-time"},
    {"hpat", "hearing-protection-rms-attenuation-target"}, {"hpon", "hearing-protection-enable"},
    {"hptw", "hearing-protection-rms-averaging-time-win-len"}, {"iea", "ieq-amount"},
    {"ieon", "ieq-enable"},                   {"mave", "mi-adaptive-virtualizer-steering-enable"},
    {"mdle", "mi-dv-leveler-steering-enable"}, {"miee", "mi-ieq-steering-enable"},
    {"msce", "mi-surround-compressor-steering-enable"},
    {"mvbe", "mi-virtualizer-binaural-steering-enable"}, {"ngon", "surround-decoder-enable"},
    {"plb", "calibration-boost"},             {"rsse", "regulator-sibilance-suppress-enable"},
    {"rvsa", "reverb-suppression-amount"},    {"rvse", "reverb-suppression-enable"},
    {"svsb", "virtualizer-start-band"},       {"vbbg", "virtual-bass-blend-linear-gain"},
    {"vbct", "virtual-bass-compressor-tuning"}, {"vbhb", "virtual-bass-hybgains"},
    {"vbhm", "virtual-bass-harmgains"},       {"vbmx", "virtual-bass-mix-frequency"},
    {"vbog", "virtual-bass-overall-gain"},    {"vbrg", "virtual-bass-rolloff-gain"},
    {"vbsg", "virtual-bass-slope-gain"},      {"vmb", "volmax-boost"},
    {"vssd", "headphone-virtualizer-steerer-source-distance"},
};

// Composite XML nodes are stored under these keys.
const char kAobFreq[] = "#aob.freq", kAobL[] = "#aob.left", kAobR[] = "#aob.right";
const char kRegFreq[] = "#reg.freq", kRegLow[] = "#reg.low", kRegHigh[] = "#reg.high", kRegIso[] = "#reg.iso";
const char kVbSrc[] = "#vb.src", kVbMix[] = "#vb.mix", kVbSub[] = "#vb.sub", kMix[] = "#mix";
const char kDrc[] = "drc-metadata";
const char kVbon[] = "#vbon";

int toInt(const std::string& s) {
    if (s == "true") return 1;
    if (s == "false") return 0;
    return static_cast<int>(strtol(s.c_str(), nullptr, 10));
}

Values parseList(const std::string& s) {
    Values v;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find(',', i);
        if (j == std::string::npos) j = s.size();
        std::string t = s.substr(i, j - i);
        t.erase(0, t.find_first_not_of(" \t\n"));
        t.erase(t.find_last_not_of(" \t\n") + 1);
        if (!t.empty()) v.push_back(toInt(t));
        i = j + 1;
    }
    return v;
}

int attrInt(const XmlNode& n, const char* key, int def = 0) {
    const std::string* a = n.attr(key);
    return a ? toInt(*a) : def;
}

// Reads one <data> child into vm (simple value elements and the known composite nodes).
void readElement(const XmlNode& e, ValueMap& vm) {
    const std::string& n = e.name;
    if (n == "audio-optimizer-bands") {
        Values& f = vm[kAobFreq]; Values& l = vm[kAobL]; Values& r = vm[kAobR];
        for (auto& b : e.children) {
            f.push_back(attrInt(*b, "frequency"));
            l.push_back(attrInt(*b, "gain_left"));
            r.push_back(attrInt(*b, "gain_right"));
        }
    } else if (n == "regulator-tuning") {
        Values& f = vm[kRegFreq]; Values& lo = vm[kRegLow]; Values& hi = vm[kRegHigh]; Values& iso = vm[kRegIso];
        for (auto& b : e.children) {
            f.push_back(attrInt(*b, "frequency"));
            lo.push_back(attrInt(*b, "threshold_low"));
            hi.push_back(attrInt(*b, "threshold_high"));
            iso.push_back(attrInt(*b, "isolated_band"));
        }
    } else if (n == "virtual-bass-src-freqs" || n == "virtual-bass-mix-freqs") {
        vm[n == "virtual-bass-src-freqs" ? kVbSrc : kVbMix] = {attrInt(e, "frequency_low"),
                                                                attrInt(e, "frequency_high")};
    } else if (n == "virtual-bass-subgains") {
        vm[kVbSub] = {attrInt(e, "harmonic_2"), attrInt(e, "harmonic_3"), attrInt(e, "harmonic_4")};
    } else if (n == "output-mode") {
        Values& m = vm[kMix];
        if (const XmlNode* mm = e.child("mix_matrix"))
            for (auto& el : mm->children)
                if (const std::string* v = el->attr("value")) {
                    Values row = parseList(*v);
                    m.insert(m.end(), row.begin(), row.end());
                }
    } else if (n == kDrc) {
        // shortcut: only the empty <drc-metadata/> seen in the Moto/nabu tunings is handled; rows are ignored.
        vm[kDrc];
    } else if (const std::string* v = e.attr("value")) {
        vm[n] = parseList(*v);
    }
}

Values bandParam(const Values& freqs, std::initializer_list<const Values*> cols) {
    Values out{static_cast<int32_t>(freqs.size())};
    out.insert(out.end(), freqs.begin(), freqs.end());
    for (const Values* c : cols) out.insert(out.end(), c->begin(), c->end());
    return out;
}

const Values* find(const ValueMap& m, const std::string& k) {
    auto it = m.find(k);
    return it == m.end() ? nullptr : &it->second;
}

int first(const Values* v, int def = 0) { return v && !v->empty() ? (*v)[0] : def; }

}  // namespace

bool DaxModel::load(const std::string& xmlPath, std::string* err) {
    std::unique_ptr<XmlNode> root = parseXmlFile(xmlPath, err);
    if (!root) return false;
    for (auto& c : root->children) {
        const XmlNode& n = *c;
        if (n.name == "format_version") {
            mFormatVersion = attrInt(n, "major") * 1000000 + attrInt(n, "minor") * 1000 + attrInt(n, "maintenance");
        } else if (n.name == "preset") {
            const std::string* type = n.attr("type");
            const XmlNode* data = n.child("data");
            if (!type || !data) continue;
            Preset p;
            bool ieq = *type == "ieq";
            if (const XmlNode* bands = data->child(ieq ? "ieq-bands" : "graphic-equalizer-bands"))
                for (auto& b : bands->children) {
                    p.freqs.push_back(attrInt(*b, "frequency"));
                    p.gains.push_back(attrInt(*b, ieq ? "target" : "gain"));
                }
            (ieq ? mIeq : mGeq)[attrInt(n, "id")] = p;
            if (ieq && n.attr("name")) mIeqNames[attrInt(n, "id")] = *n.attr("name");
        } else if (n.name == "profile") {
            Profile p;
            p.id = attrInt(n, "id");
            if (const std::string* nm = n.attr("name")) p.name = *nm;
            if (const std::string* g = n.attr("group")) p.group = *g;
            ProfileState& s = p.defaults;
            for (int ep = 0; ep < kNumEndpoints; ep++) {
                // TuningFileParser::parseProfileEndpoint seeds these before reading the XML.
                s.endpoint[ep]["hearing-protection-enable"] = {0};
                s.endpoint[ep]["virtualizer-start-band"] = {0};
                s.endpoint[ep]["headphone-virtualizer-steerer-source-distance"] = {4};
                s.endpoint[ep][kVbon] = {1};
            }
            if (const XmlNode* data = n.child("data"))
                for (auto& e : data->children) {
                    if (e->name != "endpoint_type") {
                        readElement(*e, s.common);
                        continue;
                    }
                    const std::string* id = e->attr("id");
                    int ep = !id ? kOther : *id == "speaker" ? kSpeaker : *id == "headphone" ? kHeadphone : kOther;
                    for (auto& ee : e->children) {
                        if (ee->name == "include") {
                            s.ieqPreset[ep] = attrInt(*ee, "ieq_preset");
                            continue;
                        }
                        readElement(*ee, s.endpoint[ep]);
                    }
                    // The DMS keeps "IEQ off" as preset 0: an endpoint whose XML has ieq-enable false starts (and
                    // resets) at preset 0, not at its include's preset. Blob DMS on the phone, 2026-12-18:
                    // speaker (ieq-enable false, ieq_preset 2): set 104 2 -> reset -> get 104 = 0.
                    auto en = s.endpoint[ep].find("ieq-enable");
                    if (en != s.endpoint[ep].end() && !en->second.empty() && en->second[0] == 0) s.ieqPreset[ep] = 0;
                }
            mProfiles[p.id] = p;
        } else if (n.name == "tuning") {
            Tuning t;
            if (const std::string* nm = n.attr("name")) t.name = *nm;
            const std::string* ep = n.attr("endpoint_type");
            t.endpoint = !ep ? kOther : *ep == "speaker" ? kSpeaker : *ep == "headphone" ? kHeadphone : kOther;
            t.mono = attrInt(n, "mono_device") != 0;
            t.orientation = attrInt(n, "orientation");
            t.channels = attrInt(n, "output_channels", 2);
            for (auto& d : n.children) {
                if (d->name == "device_id") {
                    t.ids.push_back(d->attr("id") ? *d->attr("id") : "");
                    t.ports.push_back(d->attr("endpoint_port") ? *d->attr("endpoint_port") : "");
                } else if (d->name == "data") {
                    for (auto& e : d->children) readElement(*e, t.values);
                }
            }
            mTunings.push_back(t);
        }
    }
    for (auto& [id, p] : mProfiles) {
        auto g = mGeq.find(id);  // GEQ presets belong to the profile with the same id
        if (g != mGeq.end()) p.defaults.geqGains = g->second.gains;
        p.cur = p.defaults;
    }
    if (mProfiles.empty() || mTunings.empty()) {
        if (err) *err = xmlPath + ": no profiles or tunings";
        return false;
    }
    return true;
}

const Tuning* DaxModel::tuningByName(const std::string& name) const {
    for (auto& t : mTunings)
        if (t.name == name) return &t;
    return nullptr;
}

const Tuning* DaxModel::tuningForPort(const std::string& port) const {
    for (auto& t : mTunings)
        for (auto& p : t.ports)
            if (p == port) return &t;
    return nullptr;
}

std::vector<std::string> DaxModel::tuningDevices(const std::string& port) const {
    std::vector<std::string> out;
    for (auto& t : mTunings)
        for (size_t i = 0; i < t.ports.size(); i++)
            if (t.ports[i] == port) out.push_back(t.ids[i]);
    return out;
}

std::string DaxModel::defaultTuningDevice(const std::string& port) const {
    std::vector<std::string> ids = tuningDevices(port);
    for (auto& id : ids)
        if (id == "default_" + port) return id;
    return ids.empty() ? "" : ids[0];
}

const Tuning* DaxModel::tuningForDevice(const std::string& port, const std::string& id) const {
    for (auto& t : mTunings)
        for (size_t i = 0; i < t.ports.size(); i++)
            if (t.ports[i] == port && t.ids[i] == id) return &t;
    return nullptr;
}

std::string DaxModel::ieqPresetName(int id) const {
    auto it = mIeqNames.find(id);
    return it == mIeqNames.end() ? "" : it->second;
}

void DaxModel::resetProfile(int profile) {
    auto it = mProfiles.find(profile);
    if (it != mProfiles.end()) it->second.cur = it->second.defaults;
}

bool DaxModel::setEndpointValue(ProfileState& s, int ep, const std::string& elem, const Values& v) {
    // DsContext::setProfileParameter: virtual-bass-process-enable is speaker only.
    if (elem == "virtual-bass-process-enable" && ep != kSpeaker) return false;
    s.endpoint[ep][elem] = v;
    return true;
}

namespace {
// ParameterAdapter strategy table, indexed by id - 100.
enum Scope { kNone, kAllEndpoints, kOneEndpoint, kProfile, kGeq, kIeqPreset };
struct Strategy {
    Scope scope;
    const char* elem;
    int min, max;
    int endpoint;
};
const Strategy kStrategies[] = {
    {kNone, nullptr, 0, 0, 0},
    {kOneEndpoint, "virtualizer-enable", 0, 1, kHeadphone},     // 101
    {kOneEndpoint, "virtualizer-enable", 0, 1, kSpeaker},       // 102
    {kAllEndpoints, "volume-leveler-enable", 0, 1, 0},          // 103
    {kIeqPreset, nullptr, 0, -1, 0},                             // 104 (max = number of IEQ presets)
    {kAllEndpoints, "dialog-enhancer-enable", 0, 1, 0},         // 105
    {kAllEndpoints, "graphic-equalizer-enable", 0, 1, 0},       // 106
    {kAllEndpoints, "ieq-amount", 0, 16, 0},                    // 107
    {kAllEndpoints, "dialog-enhancer-amount", 0, 16, 0},        // 108
    {kAllEndpoints, "dialog-enhancer-ducking", 0, 16, 0},       // 109
    {kGeq, nullptr, -576, 576, 0},                               // 110
    {kAllEndpoints, "bass-enhancer-enable", 0, 1, 0},           // 111
    {kAllEndpoints, "virtual-bass-process-enable", 0, 1, 0},    // 112
    {kAllEndpoints, "headphone-virtualizer-steerer-source-distance", 4, 64, 0},  // 113
    {kProfile, "reverb-suppression-enable", 0, 1, 0},           // 114
    {kProfile, "reverb-suppression-amount", 0, 9, 0},           // 115
    {kAllEndpoints, "volume-leveler-amount", 0, 10, 0},         // 116
};
const Strategy* strategy(int id) {
    int i = id - 100;
    if (i < 0 || i >= static_cast<int>(sizeof(kStrategies) / sizeof(kStrategies[0]))) return nullptr;
    return kStrategies[i].scope == kNone ? nullptr : &kStrategies[i];
}
}  // namespace

bool DaxModel::setParameter(int profile, int id, Values v) {
    auto it = mProfiles.find(profile);
    const Strategy* st = strategy(id);
    if (it == mProfiles.end() || !st || v.empty()) return false;
    ProfileState& s = it->second.cur;
    int max = st->scope == kIeqPreset ? static_cast<int>(mIeq.size()) : st->max;
    for (auto& x : v) x = std::clamp<int32_t>(x, st->min, max);
    switch (st->scope) {
        case kAllEndpoints:
            for (int ep = 0; ep < kNumEndpoints; ep++) setEndpointValue(s, ep, st->elem, v);
            break;
        case kOneEndpoint:
            setEndpointValue(s, st->endpoint, st->elem, v);
            break;
        case kProfile:
            s.common[st->elem] = v;
            break;
        case kGeq:
            s.geqGains = v;
            break;
        case kIeqPreset:
            // DsContext::setProfileParameter(37): on a change, ieq-enable = (preset != 0), then select it.
            for (int ep = 0; ep < kNumEndpoints; ep++)
                if (s.ieqPreset[ep] != v[0]) {
                    s.endpoint[ep]["ieq-enable"] = {v[0] != 0};
                    s.ieqPreset[ep] = v[0];
                }
            break;
        default:
            return false;
    }
    if (id == 111) setParameter(profile, 112, v);  // DsManager::setParameter applies the bass toggle as 112 too
    return true;
}

bool DaxModel::getParameter(int profile, int id, Values* out) const {
    auto it = mProfiles.find(profile);
    const Strategy* st = strategy(id);
    if (it == mProfiles.end() || !st) return false;
    const ProfileState& s = it->second.cur;
    switch (st->scope) {
        case kAllEndpoints:
        case kOneEndpoint: {
            const Values* v = find(s.endpoint[st->scope == kOneEndpoint ? st->endpoint : kSpeaker], st->elem);
            if (!v) return false;
            *out = *v;
            return true;
        }
        case kProfile: {
            const Values* v = find(s.common, st->elem);
            if (!v) return false;
            *out = *v;
            return true;
        }
        case kGeq:
            *out = s.geqGains;
            return true;
        case kIeqPreset:
            *out = {s.ieqPreset[kSpeaker]};
            return true;
        default:
            return false;
    }
}

ParamSet DaxModel::sharedSet(int profile) const {
    ParamSet out;
    auto it = mProfiles.find(profile);
    if (it == mProfiles.end()) return out;
    const ProfileState& s = it->second.cur;
    for (auto& [name, elem] : kSimple)
        if (const Values* v = find(s.common, elem); v && !v->empty()) out[name] = *v;
    if (const Values* v = find(s.common, kDrc); v && !v->empty()) out["drcm"] = *v;
    auto g = mGeq.find(profile);
    if (g != mGeq.end() && g->second.freqs.size() == s.geqGains.size())
        out["gebs"] = bandParam(g->second.freqs, {&s.geqGains});
    return out;
}

ParamSet DaxModel::deviceSet(int profile, const Tuning& t) {
    ParamSet out;
    auto it = mProfiles.find(profile);
    if (it == mProfiles.end()) return out;
    const ProfileState& s = it->second.cur;
    ValueMap m = t.values;  // tuning, then the profile endpoint on top
    for (auto& [k, v] : s.endpoint[t.endpoint]) m[k] = v;
    auto get = [&](const char* k) { return find(m, k); };

    for (auto& [name, elem] : kSimple)
        if (const Values* v = get(elem); v && !v->empty()) out[name] = *v;

    if (const Values* v = get("dialog-enhancer-enable")) out["deon"] = out["mdee"] = *v;
    if (const Values* v = get("dialog-enhancer-amount"); v && !v->empty()) {
        Values a = *v;
        if (a[0] > 12) a[0] = 12;
        out["dea"] = a;
    }
    if (const Values* v = get("virtual-bass-process-enable")) out["vbm"] = {first(v) ? 3 : 0};
    if (const Values* v = get(kVbon)) out["vbon"] = *v;
    if (const Values* v = get(kVbSrc)) out["vbsf"] = *v;
    if (const Values* v = get(kVbMix)) out["vbmf"] = *v;
    if (const Values* v = get(kVbSub)) out["vbhg"] = *v;

    const int ch = t.channels;
    if (ch == 2) {  // shortcut: 4-channel layouts (surround columns) are not implemented; raphael tunings are 2ch
        if (const Values* f = get(kAobFreq))
            out["aobs"] = [&] {
                Values o{static_cast<int32_t>(f->size()), ch};
                for (const Values* c : {f, get(kAobL), get(kAobR)}) o.insert(o.end(), c->begin(), c->end());
                return o;
            }();
        if (const Values* stress = get("regulator-stress-amount")) {
            Values a{ch};
            a.insert(a.end(), stress->begin(), stress->end());
            out["arsa"] = a;
        }
        if (const Values* f = get(kRegFreq))
            out["arbs"] = bandParam(*f, {get(kRegLow), get(kRegHigh), get(kRegIso)});
        if (first(get("regulator-sibilance-suppress-enable")) == 1) {
            const Values* l = get("regulator-sibilance-suppress-amounts-left");
            const Values* r = get("regulator-sibilance-suppress-amounts-right");
            if (l && r) {
                Values a{ch, static_cast<int32_t>(l->size())};
                a.insert(a.end(), l->begin(), l->end());
                a.insert(a.end(), r->begin(), r->end());
                out["rssa"] = a;
            }
        }
        if (first(get("complex-equalizer-enable")) == 1) {
            const Values* l = get("complex-equalizer-tuning-left");
            const Values* r = get("complex-equalizer-tuning-right");
            if (l && r) {
                Values a{ch, static_cast<int32_t>(l->size())};
                a.insert(a.end(), l->begin(), l->end());
                a.insert(a.end(), r->begin(), r->end());
                out["ceqt"] = a;
            }
        }
    }
    if (first(get("bass-mbdrc-enable")) != 0)
        if (const Values* v = get("bass-mbdrc-tuning")) out["bmdt"] = *v;

    // OutputModeTranslator: [virtualizer, endpoint, orientation] + the speaker mix matrix; mono forces 0 / 1.
    Values dom{t.mono ? 0 : first(get("virtualizer-enable")), static_cast<int32_t>(t.endpoint),
               t.mono ? 1 : t.orientation};
    if (t.endpoint == kSpeaker)
        if (const Values* mix = get(kMix)) dom.insert(dom.end(), mix->begin(), mix->end());
    out["dom"] = dom;

    // IEQ bands only follow the selected preset while ieq-enable is on; otherwise the last ones stay.
    auto ieq = mIeq.find(s.ieqPreset[t.endpoint]);
    if (first(get("ieq-enable")) && ieq != mIeq.end())
        mLastIebs[t.name] = bandParam(ieq->second.freqs, {&ieq->second.gains});
    auto last = mLastIebs.find(t.name);
    if (last != mLastIebs.end()) out["iebs"] = last->second;
    return out;
}

}  // namespace dax
