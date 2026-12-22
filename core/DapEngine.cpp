#include "DapEngine.h"
#include "DaxState.h"

#include <cstring>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef __ANDROID__
#define LOG_TAG "DaxOssEngine"
#include <log/log.h>
#else
#include <cstdio>
#define ALOGD(...) ((void)0)
#define ALOGE(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

namespace dax {
namespace {

constexpr uint32_t kDapModule = 0x100108db;

// fourcc -> DSP param id of module 0x100108db (libhwdap qdspParamIdForParam, docs/qdsp-gef.md).
// ver and vnbs map to 0xffffffff there (never sent), so they are left out.
const std::map<std::string, uint32_t> kDspIds = {
    {"preg", 0x10728}, {"pstg", 0x10729}, {"dvle", 0x1073c}, {"dvli", 0x1073e}, {"dvlo", 0x1073f},
    {"dvla", 0x1073d}, {"vmb", 0x10757},  {"dvme", 0x10740}, {"dvmc", 0x10741}, {"ieon", 0x10743},
    {"iea", 0x1076a},  {"deon", 0x10738}, {"dea", 0x10739},  {"ded", 0x1073a},  {"ngon", 0x10736},
    {"geon", 0x10748}, {"aoon", 0x10759}, {"arod", 0x10764}, {"artp", 0x10765}, {"plb", 0x10768},
    {"vol", 0x1072a},  {"iebs", 0x108ea}, {"aron", 0x108f4}, {"arde", 0x108f7}, {"arsa", 0x108f6},
    {"arbs", 0x108f5}, {"dom", 0x108de},  {"dsb", 0x108e4},  {"gebs", 0x108eb}, {"beon", 0x108ee},
    {"beb", 0x108ef},  {"becf", 0x108f0}, {"bew", 0x108f1},  {"vbon", 0x10727}, {"vbm", 0x108f8},
    {"vbsf", 0x108f9}, {"vbog", 0x108fa}, {"vbsg", 0x108fb}, {"vbhg", 0x108fc}, {"vbmf", 0x108fd},
    {"aobs", 0x108ec}, {"msce", 0x108e8}, {"miee", 0x108e5}, {"mdle", 0x108e6}, {"mdee", 0x108e7},
    {"mave", 0x108e9}, {"vcbs", 0x108fe}, {"dfsa", 0x108e1}, {"dsa", 0x108e2},  {"dhsa", 0x108e3},
    {"svsb", 0x1075c}, {"dhfm", 0x108ed}, {"bexe", 0x108f2}, {"bexf", 0x108f3}, {"ceon", 0x108df},
    {"ceqt", 0x108e0}, {"ards", 0x10763}, {"dvlc", 0x1073b}, {"mvbe", 0x10751}, {"rsse", 0x1074e},
    {"rssa", 0x1074f}, {"dplp", 0x10750}, {"hpon", 0x10752}, {"hptw", 0x10753}, {"hpat", 0x10754},
    {"hpaa", 0x10755}, {"hpar", 0x10756}, {"bmde", 0x1075a}, {"bmdt", 0x1075b}, {"rvse", 0x10745},
    {"rvsa", 0x10746}, {"vssd", 0x10744}, {"vbbg", 0x10732}, {"vbct", 0x10735}, {"vbhm", 0x10731},
    {"vbhb", 0x10733}, {"vbmx", 0x10734}, {"vbrg", 0x10730},
};

// "Parameterized OFF" set (the DMS device-0 set). aron instead of arde: the regulator hook from the
// patched libhwdap, so "off" also stops the regulator.
const char* const kOffSwitches[] = {"deon", "dvle", "ieon", "dvme", "dom",  "msce", "miee", "mdle",
                                    "mdee", "mave", "mvbe", "ngon", "rvse", "ceon", "geon", "aoon",
                                    "beon", "vbm",  "bexe", "rsse", "hpon", "bmde", "aron"};

// Device classes with their own tuning (portForDevice gives the endpoint port).
const uint32_t kTunedDevices[] = {0x2, 0x8, 0x80, 0x4000};

// libhwdap eventCallback: HAL "data" 1..3 -> DMS profile (table at 0x17eb8), anything else -> 0.
int halProfile(uint32_t data) {
    static const int kTable[] = {2, 1, 8};
    return data - 1 < 3 ? kTable[data - 1] : 0;
}

// The DMS dom ([virtualizer, endpoint, orientation, per-layout mix matrices]) becomes the DSP's 18-word
// processing-mode struct: libhwdap QdspDriver::setParam, template at 0x17e70.
// monoSpeaker: libhwdap QdspDriver +0x90, set through EffectQdspDap::setMonoSpeaker from the DMS SPKM answer
// (the selected internal_speaker tuning's mono_device). raphael has one loudspeaker and its tunings say so.
Values domToDsp(uint32_t dev, const Values& dom, bool monoSpeaker) {
    Values d = {1, 2, 16384, 0, 0, 16384, 11583, 11583, 8192, 8192, 16384, 0, 0, 16384, 16384, 0, 0, 16384};
    if (dom[0] != 0) d[0] = dom[1] == 1 ? 8 : dom[1] == 0 ? 10 : 1;  // headphone / speaker virtualizer
    if (dev == 0x2 && monoSpeaker) {
        d[0] = 0;
        d[1] = 1;
    } else if (dev == 0x2 && dom.size() > 2 && dom[2] == 0) {
        d[0] = 0;
        d[1] = 2;
        d[2] = d[3] = 0x4000;
    }
    return d;
}

}  // namespace

uint32_t DapEngine::deviceClass(uint32_t d) {
    // Same buckets as libhwdap's GEF eventCallback.
    if (d & 0x1bf0400) return 0x400;
    if (d & 0x2008000) return 0x8000;
    if (d & 0x3f0) return 0x80;
    if (d & 0x4006000) return 0x4000;
    if (d & 0x1800180c) return 0x8;
    return (d & 0x400003) ? 0x2 : 0;
}

bool DapEngine::init(const std::string& xmlPath, const std::string& statePath, const GefApi& gef,
                     std::string* err) {
    std::lock_guard<std::mutex> l(mLock);
    if (!mModel.load(xmlPath, err)) return false;
    mStatePath = statePath;
    DaxState st = readState(statePath);
    if (mModel.hasProfile(st.profile)) mProfile = st.profile;
    mDsOn = st.dsOn;  // the DMS keeps DS on/off across restarts; the device comes from the HAL instead
    for (auto& [p, id, v] : st.sets)
        if (mModel.setParameter(p, id, v)) mUserSets[{p, id}] = v;
    mSelected = st.tuning;
    mChannels = st.channels;
    if (!selectTunings(err)) return false;
    mGef = gef;
    mHandle = mGef.registerSession({{0x9d4921da, 0x4f298225, 0x5339aefa, 0xaabc047a}});
    if (!mHandle) {
        *err = "gef_register_session failed";
        return false;
    }
    ParamSet off;
    for (const char* k : kOffSwitches) off[k] = {0};
    update(kDevOff, off);
    refresh();
    return true;
}

bool DapEngine::selectTunings(std::string* err) {
    DaxState st;
    st.tuning = mSelected;
    for (uint32_t dev : kTunedDevices) {
        const Tuning* t = selectedTuning(mModel, st, portForDevice(dev));
        if (!t) {
            if (err) *err = std::string("no tuning for port ") + portForDevice(dev);
            return false;
        }
        mTunings[dev] = t;
    }
    return true;
}

void DapEngine::update(uint32_t dev, const ParamSet& in) {
    ParamSet set = in;
    auto dom = set.find("dom");
    if (dom != set.end()) {
        if (dom->second.empty() || (dom->second[0] != 0 && dom->second.size() < 3)) {
            ALOGE("dom too short with virtualizer on, dropped");  // libhwdap rejects it the same way
            set.erase(dom);
        } else {
            auto spk = mTunings.find(0x2);
            dom->second = domToDsp(dev, dom->second, spk != mTunings.end() && spk->second && spk->second->mono);
        }
    }
    Cache& c = mCache[dev];
    for (auto& [k, v] : set) {
        if (dev == kDevShared) {
            // libhwdap: a shared param that is set marks the same param modified in every device cache,
            // so a device value that overrides it is sent again. The OFF set is no device: it never
            // overrides a shared value, and marking it would resend the unchanged OFF switches on every
            // change while the effect is inactive (ACDB-LOADER -100 with no stream open).
            for (auto& [d, other] : mCache)
                if (d != kDevShared && d != kDevOff && d != kDevOffSpeaker && other.count(k))
                    other[k].modified = true;
        }
        auto it = c.find(k);
        if (it == c.end()) {
            c[k] = Entry{v, true};
        } else if (it->second.v != v) {
            it->second.v = v;
            it->second.modified = true;
        }
    }
}

void DapEngine::refresh() {
    // Like the DMS: recompute every device's set (deviceSet() keeps per-tuning state) and the shared set.
    for (auto& [dev, t] : mTunings) {
        ParamSet set = mModel.deviceSet(mProfile, *t);
        if (dev == 0x2) {
            // raphael's speaker has no other correction since the Dirac module left its COPP topology: its
            // tuning's audio optimizer carries the speaker curve, so it stays on when Dolby is off. So does the
            // calibration boost, which makes up for Dirac's gain ahead of the DAP's peak limiter.
            ParamSet spk{{"aoon", {1}}};
            for (const char* k : {"aobs", "plb"})
                if (auto it = set.find(k); it != set.end()) spk[k] = it->second;
            update(kDevOffSpeaker, spk);
        }
        update(dev, set);
    }
    update(kDevShared, mModel.sharedSet(mProfile));
}

GefCalInfo DapEngine::calInfo() const {
    auto a = mAcdb.find(mDevice);
    auto r = mRate.find(mDevice);
    GefCalInfo ci{};
    ci.appType = 0x11130;
    ci.acdbId = a != mAcdb.end() ? a->second : 9;  // 9: libhwdap's KeyedVector default
    ci.sampleRate = r != mRate.end() ? r->second : 48000;
    ci.topology = (mDevice & 0x2) ? 0x1000a100 : 0x1000a101;  // speaker: DAP-only topology
    ci.calType = 1;
    ci.persist = 1;
    return ci;
}

void DapEngine::doCommit(Cache& c, bool changedOnly) {
    if (mDevice & 0x401) return;  // earpiece / HDMI: libhwdap ignores them
    std::vector<uint32_t> buf;
    int n = 0;
    for (auto& [k, e] : c) {
        if (changedOnly && !e.modified) continue;
        e.modified = false;
        auto id = kDspIds.find(k);
        if (id == kDspIds.end() || e.v.empty()) continue;
#ifdef __ANDROID__
        std::string vals;  // same line format as libhwdap's doCommit, so captures of both can be diffed
        for (int32_t x : e.v) vals += (vals.empty() ? "" : ",") + std::to_string(x);
        ALOGD("doCommit() committing modified=1 %s = #%zu[%s]", k.c_str(), e.v.size(), vals.c_str());
#endif
        buf.insert(buf.end(), {kDapModule, 0, id->second, uint32_t(e.v.size() * 4)});
        buf.insert(buf.end(), e.v.begin(), e.v.end());
        n++;
    }
    if (!n) return;
    GefCalInfo ci = calInfo();
    ALOGD("doCommit() with ACDB device id %u, sample rate %u, device 0x%08x", ci.acdbId, ci.sampleRate, mDevice);
    GefData d{buf.data(), uint32_t(buf.size() * 4)};
    // Both playback app types get every change (16-bit deep buffer 0x11130, 24-bit / offload 0x11134), like
    // libhwdap. The HAL stores it in the ACDB cache (what a stream gets when it opens) and then sends it to the
    // open stream; with no stream of that type open, the send logs ACDB-LOADER -100 "active device/stream not
    // found" on every commit. So app types the HAL has not reported active on this device only get the store.
    // Until a device event arrives, both are sent live (never miss a live update).
    const std::set<uint32_t>& live = mLiveApps[mDevice];
    int r = 0;
    for (uint32_t app : {0x11130u, 0x11134u}) {
        ci.appType = app;
        bool send = live.empty() || live.count(app) || !mGef.storeParam;
        r |= send ? mGef.setParam(mHandle, &ci, &d) : mGef.storeParam(mHandle, &ci, &d);
    }
    ALOGD("committed %d params (%u bytes) acdb %u: %d", n, d.size, ci.acdbId, r);
}

void DapEngine::commit(uint32_t dev, bool changedOnly) {
    if ((dev == kDevOff) == mActive) return;           // parameterized OFF: off set only while inactive
    if ((dev & ~kDevShared) && dev != mDevice) return;  // device sets only for the current device
    auto c = mCache.find(dev);
    if (c == mCache.end()) return;
    doCommit(c->second, changedOnly);
    if (dev == kDevOff && mDevice == 0x2) {  // after the OFF switches, so aoon ends up 1
        auto s = mCache.find(kDevOffSpeaker);
        if (s != mCache.end()) doCommit(s->second, changedOnly);
    }
    if (dev == kDevShared) {
        auto d = mCache.find(mDevice);
        if (d != mCache.end()) doCommit(d->second, changedOnly);  // device values override shared ones
    }
}

void DapEngine::applyEnabled() {
    bool active = mDsOn && mFxEnabled;
    if (active == mActive) return;
    mActive = active;
    if (active) {
        mGef.enableEffect(mHandle);
        commit(kDevShared, false);
    } else {
        mGef.disableEffect(mHandle);
        commit(kDevOff, false);
    }
}

void DapEngine::setEnabled(bool fxEnabled) {
    std::lock_guard<std::mutex> l(mLock);
    mFxEnabled = fxEnabled;
    applyEnabled();
}

void DapEngine::setOutputDevice(uint32_t halDevices) {
    std::lock_guard<std::mutex> l(mLock);
    uint32_t dev = deviceClass(halDevices);
    if ((dev == mDevice && mDeviceCommitted) || (dev & 0x8401) || !dev) return;
    if (dev != mDevice) mLiveApps.erase(mDevice);  // streams on the old device are rerouted or closed
    mDevice = dev;
    mDeviceCommitted = true;
    saveState();  // the OSS DMS reports it to the decoders
    commit(mActive ? kDevShared : kDevOff, false);
}

void DapEngine::onDeviceConfig(uint32_t halDevices, uint32_t sampleRate, uint32_t acdbId, uint32_t appType,
                               uint32_t data) {
    if ((appType | 4) != 0x11134 || (halDevices & 0x401)) return;
    {  // any event means a stream of this app type is open, even the ones the checks below skip
        std::lock_guard<std::mutex> l(mLock);
        mLiveApps[deviceClass(halDevices)].insert(appType);
    }
    if (sampleRate < 32000) return;
    if (data > 0) {  // libhwdap: a HAL profile request only selects the profile, no device update
        int32_t cmd[] = {kCmdProfile, 1, halProfile(data)};
        setCpdp(cmd, 3);
        return;
    }
    {
        std::lock_guard<std::mutex> l(mLock);
        uint32_t dev = deviceClass(halDevices);
        if (mAcdb[dev] != acdbId && (halDevices & 0x2) && dev != 2 && mAcdb[2] == acdbId) {
            // libhwdap: speaker + other route; the speaker's ACDB id is not the other device's calibration
            ALOGD("Ignore ACDB id %u for combo device 0x%x", acdbId, halDevices);
        } else if (mAcdb[dev] != acdbId) {
            mAcdb[dev] = acdbId;
            mDeviceCommitted = false;
        }
        if (appType != 0x11131 && mRate[dev] != sampleRate) {
            mRate[dev] = sampleRate;
            mDeviceCommitted = false;
        }
    }
    setOutputDevice(halDevices);
}

int DapEngine::setCpdp(const int32_t* v, size_t n) {
    if (n < 3 || v[1] < 1 || size_t(v[1]) > n - 2) return -22;
    std::lock_guard<std::mutex> l(mLock);
    switch (v[0]) {
        case kCmdEnable:
            mDsOn = v[2] != 0;
            saveState();
            applyEnabled();
            return 0;
        case kCmdProfile:
            if (!mModel.hasProfile(v[2])) return -22;
            mProfile = v[2];
            break;
        case kCmdReset:
            mModel.resetProfile(v[2]);
            for (auto it = mUserSets.begin(); it != mUserSets.end();)
                it = it->first.first == v[2] ? mUserSets.erase(it) : std::next(it);
            break;
        case kCmdSetProfileParam: {
            // {cmd, n+1, profile, id, n values}: the count covers id + values, not the profile
            if (v[1] < 2 || size_t(v[1]) + 3 > n) return -22;
            Values vals(v + 4, v + 3 + v[1]);
            if (!mModel.setParameter(v[2], v[3], vals)) return -22;
            mUserSets[{v[2], v[3]}] = vals;
            break;
        }
        default:
            return -22;
    }
    saveState();
    refresh();
    commit(mActive ? kDevShared : kDevOff, true);
    return 0;
}

void DapEngine::saveState() {
    if (mStatePath.empty()) return;
    std::string tmp = mStatePath + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        // shortcut: ids are replayed in id order, not set order; fine while no id overrides another
        for (auto& [k, v] : mUserSets) {
            f << "set " << k.first << " " << k.second;
            for (int32_t x : v) f << " " << x;
            f << "\n";
        }
        f << "profile " << mProfile << "\ndson " << mDsOn << "\ndevice " << mDevice << "\nchannels " << mChannels
          << "\n";
        for (auto& [port, id] : mSelected) f << "tuning " << port << " " << id << "\n";
        if (!f) return;
    }
    std::rename(tmp.c_str(), mStatePath.c_str());  // atomic replace: a crash never leaves half a file
}

void DapEngine::setChannelCount(int channels) {
    std::lock_guard<std::mutex> l(mLock);
    if (channels == mChannels) return;
    mChannels = channels;
    saveState();
}

int DapEngine::setTuningDevice(int port, const std::string& id) {
    if (port < 0 || port >= DaxModel::kNumPorts) return -22;
    std::lock_guard<std::mutex> l(mLock);
    const char* name = DaxModel::kPorts[port];
    if (!mModel.tuningForDevice(name, id)) return -22;  // DsManager::setSelectedTuning validates the same way
    mSelected[name] = id;
    selectTunings(nullptr);
    saveState();
    refresh();
    commit(mActive ? kDevShared : kDevOff, true);
    return 0;
}

std::string DapEngine::tuningDevice(int port) {
    if (port < 0 || port >= DaxModel::kNumPorts) return "";
    std::lock_guard<std::mutex> l(mLock);
    DaxState st;
    st.tuning = mSelected;
    return selectedDevice(mModel, st, DaxModel::kPorts[port]);
}

std::string DapEngine::tuningList(int port) {
    if (port < 0 || port >= DaxModel::kNumPorts) return "";
    std::lock_guard<std::mutex> l(mLock);
    std::string out;
    for (auto& id : mModel.tuningDevices(DaxModel::kPorts[port])) out += id + " ";
    return out;
}

std::string DapEngine::profileName(int profile) {
    std::lock_guard<std::mutex> l(mLock);
    const Profile* p = mModel.profile(profile);
    return p ? p->name : "";
}

std::string DapEngine::ieqPresetName(int preset) {
    std::lock_guard<std::mutex> l(mLock);
    return mModel.ieqPresetName(preset);
}

int DapEngine::formatVersion() {
    std::lock_guard<std::mutex> l(mLock);
    return mModel.formatVersion();
}

int DapEngine::getCpdp(int32_t param, int32_t* out, size_t maxValues, size_t* nOut) {
    std::lock_guard<std::mutex> l(mLock);
    Values v;
    if (param == kCpdp + kCmdEnable) {
        v = {mDsOn};
    } else if (param == kCpdp + kCmdProfile) {
        v = {mProfile};
    } else if ((param & 0xff0000ff) == kCmdGetProfileParam) {
        if (!mModel.getParameter((param >> 8) & 0xff, (param >> 16) & 0xff, &v)) return -22;
    } else {
        return -22;
    }
    if (v.size() > maxValues) v.resize(maxValues);
    std::memcpy(out, v.data(), v.size() * 4);
    *nOut = v.size();
    return 0;
}

}  // namespace dax
