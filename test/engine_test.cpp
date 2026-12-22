// Host test of DapEngine against a fake libqtigef: checks the commit protocol recovered from libhwdap.
// Usage: engine_test <dax-default.xml>
#include <cassert>
#include <cstdio>
#include <map>
#include <vector>

#include "../core/DapEngine.h"
#include "../core/DaxState.h"

using namespace dax;

struct Call {
    GefCalInfo ci;
    std::map<uint32_t, std::vector<int32_t>> params;  // dsp id -> values
    bool store = false;                                // gef_store_cacheparam_v1 (no live send)
};
static std::vector<Call> calls;
static int enables, disables;

static void* fakeRegister(GefUuid u) {
    return u.w[0] == 0x9d4921da && u.w[3] == 0xaabc047a ? &calls : nullptr;
}
static int fakeEnable(void*) { return enables++, 0; }
static int fakeDisable(void*) { return disables++, 0; }
static int fakeSet(void*, GefCalInfo* ci, GefData* d) {
    Call c{*ci, {}};
    auto* p = static_cast<uint32_t*>(d->data);
    for (uint32_t off = 0; off < d->size / 4;) {
        assert(p[off] == 0x100108db && p[off + 1] == 0);
        uint32_t n = p[off + 3] / 4;
        c.params[p[off + 2]].assign(p + off + 4, p + off + 4 + n);
        off += 4 + n;
    }
    calls.push_back(c);
    return 0;
}

static int fakeStore(void* h, GefCalInfo* ci, GefData* d) {
    fakeSet(h, ci, d);
    calls.back().store = true;
    return 0;
}

static void set(DapEngine& e, std::vector<int32_t> v) { assert(e.setCpdp(v.data(), v.size()) == 0); }

int main(int argc, char** argv) {
    assert(argc == 2);
    DapEngine e;
    std::string err;
    const char* state = "engine_test.state";
    remove(state);
    if (!e.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet}, &err)) {
        fprintf(stderr, "init: %s\n", err.c_str());
        return 1;
    }
    assert(calls.empty());  // like libhwdap, nothing is committed before enable/route events

    // dsOn + enable: shared set, then the speaker set, full, for app types 0x11130 and 0x11134.
    set(e, {DapEngine::kCmdEnable, 1, 1});
    assert(calls.empty());  // effect itself not enabled yet
    e.setEnabled(true);
    assert(enables == 1 && calls.size() == 4 && calls[0].ci.appType == 0x11130 && calls[1].ci.appType == 0x11134);
    assert(calls[2].ci.acdbId == 10011 && calls[2].ci.topology == 0x1000a100 && calls[2].ci.sampleRate == 48000);
    assert(calls[0].params.count(0x108e8) /* msce, shared */ && calls[2].params.count(0x108de) /* dom, device */);
    size_t full = calls[2].params.size();

    // A setting change commits only what changed: DE on (default off) on the current profile -> deon + mdee only.
    calls.clear();
    set(e, {DapEngine::kCmdSetProfileParam, 2, 0, 105, 1});
    assert(!calls.empty());
    for (auto& c : calls)
        for (auto& [id, v] : c.params) assert((id == 0x10738 || id == 0x108e7) && v == std::vector<int32_t>{1});
    int32_t out[4];
    size_t n = 0;
    assert(e.getCpdp(0x1000005 + (105 << 16), out, 4, &n) == 0 && n == 1 && out[0] == 1);
    assert(e.getCpdp(DapEngine::kCpdp, out, 4, &n) == 0 && out[0] == 1);

    // An unchanged value commits nothing.
    calls.clear();
    set(e, {DapEngine::kCmdSetProfileParam, 2, 0, 105, 1});
    assert(calls.empty());

    // Route change to wired headphones: full commit with the headphone ACDB id and the MiSound+DAP topology.
    calls.clear();
    e.setOutputDevice(0x8);
    assert(calls.size() == 4 && calls[2].ci.acdbId == 10 && calls[2].ci.topology == 0x1000a101);
    // HAL reports the real ACDB id: recommit with it.
    calls.clear();
    e.onDeviceConfig(0x8, 48000, 10012, 0x11130, 0);
    assert(calls.size() == 4 && calls[0].ci.acdbId == 10012);
    // Speaker + headphone combo route carrying the speaker's ACDB id: libhwdap ignores it, nothing commits.
    calls.clear();
    e.onDeviceConfig(0xa, 48000, 10011, 0x11130, 0);
    assert(calls.empty());
    // HAL profile request (data 1..3 -> profiles 2, 1, 8): profile only, no device update.
    e.onDeviceConfig(0x8, 48000, 10012, 0x11130, 3);
    assert(e.getCpdp(DapEngine::kCpdp + DapEngine::kCmdProfile, out, 4, &n) == 0 && out[0] == 8);
    e.onDeviceConfig(0x8, 48000, 10012, 0x11130, 1);
    assert(e.getCpdp(DapEngine::kCpdp + DapEngine::kCmdProfile, out, 4, &n) == 0 && out[0] == 2);
    set(e, {DapEngine::kCmdProfile, 1, 0});

    // Tuning selection (libhwdap params 1/2/4) and names (6/7/8).
    const std::string spk = "default_internal_speaker speaker_landscape default_internal_speaker_270 "
                            "speaker_landscape_270 speaker_portrait ";
    assert(e.tuningList(0) == spk && e.tuningDevice(0) == "default_internal_speaker");
    assert(e.tuningList(3) == "default_headphone headphone " && e.tuningList(7).empty());
    assert(e.setTuningDevice(0, "headphone") != 0 && e.setTuningDevice(7, "x") != 0);
    calls.clear();
    assert(e.setTuningDevice(0, "speaker_portrait") == 0 && e.tuningDevice(0) == "speaker_portrait");
    e.setOutputDevice(0x2);  // the speaker set now comes from the portrait tuning: full commit
    assert(calls.size() == 4 && calls[2].ci.acdbId == 10011);
    {
        // dom on the speaker: libhwdap's mono override {0, 1} when the speaker tuning is mono, else the portrait
        // template {0, 2, 0x4000, 0x4000} (setParam 0xb3aa); which one depends on the XML's mono_device.
        DaxModel tm;
        assert(tm.load(argv[1], &err));
        bool mono = tm.tuningForDevice("internal_speaker", "speaker_portrait")->mono;
        const std::vector<int32_t>* dom = nullptr;
        for (auto& c : calls)
            if (c.params.count(0x108de)) dom = &c.params.at(0x108de);
        assert(dom && dom->size() == 18 && (*dom)[0] == 0);
        assert(mono ? (*dom)[1] == 1 && (*dom)[2] == 16384 && (*dom)[3] == 0 : (*dom)[1] == 2 && (*dom)[3] == 0x4000);
    }
    e.setOutputDevice(0x8);
    assert(e.profileName(2) == "Music" && e.profileName(99).empty());
    assert(e.ieqPresetName(2) == "balanced" && e.ieqPresetName(0).empty());
    assert(e.formatVersion() == 3004001);
    e.setChannelCount(6);

    // Disable: off set only.
    calls.clear();
    e.setEnabled(false);
    assert(disables == 1 && calls.size() == 2 && calls[0].params.size() == 23);
    assert(calls[0].params.count(0x108f4) && !calls[0].params.count(0x108f7));  // aron, not arde

    // Bad input is rejected.
    int32_t bad[] = {DapEngine::kCmdSetProfileParam, 50, 0, 105};
    assert(e.setCpdp(bad, 4) != 0);

    // Same device again: nothing (already committed); profile persists across engine restarts.
    calls.clear();
    e.setOutputDevice(0x8);
    assert(calls.empty());
    set(e, {DapEngine::kCmdProfile, 1, 2});
    DapEngine e2;
    assert(e2.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet}, &err));
    assert(e2.getCpdp(DapEngine::kCpdp + DapEngine::kCmdProfile, out, 4, &n) == 0 && out[0] == 2);
    assert(e2.getCpdp(0x1000005 + (105 << 16), out, 4, &n) == 0 && out[0] == 1);  // profile 0 DE stays on
    assert(e2.getCpdp(DapEngine::kCpdp, out, 4, &n) == 0 && out[0] == 1);  // DS on persists too

    // What the OSS DMS reads back from the same file and reports to the decoders.
    DaxModel base;
    assert(base.load(argv[1], &err));
    DaxState st = readState(state);
    assert(st.profile == 2 && st.dsOn && st.device == 0x8 && st.channels == 6);
    assert(st.tuning.at("internal_speaker") == "speaker_portrait");
    DaxModel m = applyState(base, st);
    assert(dmsIntParam(m, st, 0x4441504f /* OPAD */) == 1 && dmsIntParam(m, st, 0x41444556 /* VEDA */) == 8);
    assert(dmsIntParam(m, st, 0x53504b4d /* MKPS */) == m.tuningForDevice("internal_speaker", "speaker_portrait")->mono);
    assert(dmsIntParam(m, st, 0x41504d4f /* OMPA */) == 0);
    assert(dmsIntParam(m, st, 0x4445414d /* MAED */) == 0);  // profile 2 DE off
    st.profile = 0;  // DE on in profile 0 (set above): the amount
    Values amt;
    assert(m.getParameter(0, 108, &amt) && dmsIntParam(m, st, 0x4445414d) == amt[0]);
    st.profile = 4;
    assert(dmsIntParam(m, st, 0x41504d4f) == 1);  // Mobility_default
    assert(dmsIntParam(m, st, 0x42425f48) == -1);
    assert(dmsIntParam(m, st, 0x53504b50 /* SPKP */) == 1 && dmsIntParam(m, st, 0x43484354 /* CHCT */) == 6);
    assert(dmsIntParam(m, st, 0x44544656 /* DTFV */) == 3004001);
    assert(dmsIntParam(m, st, 0x44465341 /* DFSA */) == 10 && dmsIntParam(m, st, 0x44485341 /* DHSA */) == 10);
    printf("DVLA %lld DDSA %lld\n", (long long)dmsIntParam(m, st, 0x44564c41),
           (long long)dmsIntParam(m, st, 0x44445341));
    st.tuning.clear();
    assert(dmsIntParam(m, st, 0x53504b50) == 0);  // default speaker tuning is landscape
    set(e2, {DapEngine::kCmdReset, 1, 0});
    DapEngine e3;
    assert(e3.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet}, &err));
    assert(e3.getCpdp(0x1000005 + (105 << 16), out, 4, &n) == 0 && out[0] == 0);  // reset forgets it

    // IEQ preset 0 = off (blob DMS on the phone, 2026-12-18, profile 2 speaker: XML ieq-enable false, ieq_preset 2):
    // default get 104 = 0; set 104 2 turns IEQ on; reset -> 0 again; set 104 2 is a change again; a repeat is not.
    const int32_t ieqGet = 0x1000005 + (104 << 16) + (2 << 8);
    auto ieqOn = [] {  // speaker ieon in the last calls: 1, 0, or -1 when not committed
        int on = -1;
        for (auto& c : calls)
            if (c.ci.acdbId == 10011 && c.params.count(0x10743)) on = c.params.at(0x10743)[0];
        return on;
    };
    set(e3, {DapEngine::kCmdReset, 1, 2});
    assert(e3.getCpdp(ieqGet, out, 4, &n) == 0 && out[0] == 0);
    set(e3, {DapEngine::kCmdProfile, 1, 2});
    e3.setEnabled(true);
    e3.setOutputDevice(0x2);
    set(e3, {DapEngine::kCmdEnable, 1, 1});
    calls.clear();
    set(e3, {DapEngine::kCmdSetProfileParam, 2, 2, 104, 2});
    assert(ieqOn() == 1 && e3.getCpdp(ieqGet, out, 4, &n) == 0 && out[0] == 2);
    calls.clear();
    set(e3, {DapEngine::kCmdReset, 1, 2});
    assert(ieqOn() == 0 && e3.getCpdp(ieqGet, out, 4, &n) == 0 && out[0] == 0);
    calls.clear();
    set(e3, {DapEngine::kCmdSetProfileParam, 2, 2, 104, 2});
    assert(ieqOn() == 1);
    calls.clear();
    set(e3, {DapEngine::kCmdSetProfileParam, 2, 2, 104, 2});
    assert(ieqOn() == -1);
    {
        // the OSS DMS (applyState on the XML defaults) reports the same speaker preset 0
        Values sp;
        assert(applyState(base, DaxState{}).getParameter(2, 104, &sp) && sp[0] == 0);
    }
    remove(state);

    // App types without an open stream get the ACDB store only (no live send, no ACDB-LOADER -100 per commit).
    {
        DapEngine e5;
        assert(e5.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet, fakeStore}, &err));
        e5.setEnabled(true);
        auto split = [](uint32_t app) {  // (live sends, stores) of the last calls for an app type
            int live = 0, store = 0;
            for (auto& c : calls)
                if (c.ci.appType == app) (c.store ? store : live)++;
            return std::make_pair(live, store);
        };
        calls.clear();
        set(e5, {DapEngine::kCmdEnable, 1, 1});  // DS on, speaker, no HAL event yet: both app types live
        assert(split(0x11130).first > 0 && split(0x11130).second == 0 && split(0x11134).second == 0);
        calls.clear();
        e5.onDeviceConfig(0x2, 48000, 10011, 0x11134, 0);  // 24-bit deep buffer opened on the speaker
        set(e5, {DapEngine::kCmdSetProfileParam, 2, 0, 103, 1});
        assert(split(0x11134).first > 0 && split(0x11134).second == 0);
        assert(split(0x11130).first == 0 && split(0x11130).second > 0);
        calls.clear();
        e5.onDeviceConfig(0x2, 48000, 10011, 0x11130, 0);  // 16-bit stream too: both live
        set(e5, {DapEngine::kCmdSetProfileParam, 2, 0, 103, 0});
        assert(split(0x11130).second == 0 && split(0x11134).second == 0 && split(0x11130).first > 0);
        calls.clear();
        e5.setOutputDevice(0x8);  // new device: nothing reported there yet -> both live
        assert(split(0x11130).first > 0 && split(0x11130).second == 0);
        calls.clear();
        e5.setOutputDevice(0x2);  // back: the speaker's old streams were rerouted or closed
        assert(split(0x11134).second == 0 && split(0x11130).second == 0);
        remove(state);
    }
    // While inactive, a settings change must not resend the unchanged OFF switches.
    {
        DapEngine e7;
        assert(e7.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet, fakeStore}, &err));
        e7.setOutputDevice(0x2);
        set(e7, {DapEngine::kCmdProfile, 1, 2});  // the first OFF commit sends the switches once
        calls.clear();
        set(e7, {DapEngine::kCmdProfile, 1, 1});
        set(e7, {DapEngine::kCmdSetProfileParam, 2, 1, 103, 1});
        assert(calls.empty());
        remove(state);
    }
    // Speaker: Dolby off keeps the audio optimizer (the speaker curve) on, after the OFF switches.
    {
        DapEngine e8;
        assert(e8.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet, fakeStore}, &err));
        e8.setEnabled(true);
        e8.setOutputDevice(0x2);
        set(e8, {DapEngine::kCmdEnable, 1, 1});  // DS on
        calls.clear();
        set(e8, {DapEngine::kCmdEnable, 1, 0});  // DS off
        assert(calls.size() == 4);          // OFF set, then the speaker AO, each to both app types
        assert(calls[0].params.size() == 23 && calls[0].params.at(0x10759) == std::vector<int32_t>{0});
        assert(calls[2].params.size() == 3 && calls[2].params.at(0x10759) == std::vector<int32_t>{1});
        assert(calls[2].params.count(0x108ec) && calls[2].params.at(0x108ec).size() > 2);
        assert(calls[2].params.at(0x10768).size() == 1);  // calibration boost
        calls.clear();
        e8.setOutputDevice(0x8);            // headphones: OFF set only, AO off
        assert(calls.size() == 2 && calls[0].params.at(0x10759) == std::vector<int32_t>{0});
        remove(state);
    }
    // Events the engine otherwise ignores (HAL profile request, rate < 32 kHz) still mark their stream open.
    for (auto [rate, data] : {std::make_pair(48000u, 3u), std::make_pair(16000u, 0u)}) {
        DapEngine e6;
        assert(e6.init(argv[1], state, {fakeRegister, fakeEnable, fakeDisable, fakeSet, fakeStore}, &err));
        e6.setEnabled(true);
        set(e6, {DapEngine::kCmdEnable, 1, 1});  // DS on: an inactive engine sends nothing for a profile param
        e6.onDeviceConfig(0x2, rate, 10011, 0x11130, data);
        e6.onDeviceConfig(0x2, 48000, 10011, 0x11134, 0);
        set(e6, {DapEngine::kCmdProfile, 1, 0});  // the HAL request may have selected another profile
        calls.clear();
        set(e6, {DapEngine::kCmdSetProfileParam, 2, 0, 103, 1});
        int store = 0;
        for (auto& c : calls) store += c.store;
        assert(!calls.empty() && store == 0);
        remove(state);
    }

    printf("engine_test OK (device set %zu params)\n", full);
    return 0;
}
