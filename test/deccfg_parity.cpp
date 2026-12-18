// Runs the same scenarios against whichever libdeccfg.so the linker finds and prints every result,
// so the output of Dolby's library and of deccfg/ can be diffed. The subclass also checks the ABI:
// Dolby's code calls back into it (setSpecialParams, isSpeakerEndp, ...) through our vtable layout.
//
//   LD_LIBRARY_PATH=<dir with Dolby's libdeccfg.so>:/vendor/lib64 LD_PRELOAD=libshim_dolby.so ./deccfg_parity > blob.txt
//   LD_LIBRARY_PATH=<dir with ours>:/vendor/lib64 ./deccfg_parity > oss.txt
#include <stdio.h>

#include <algorithm>
#include <vector>

#include "../deccfg/DecConfig.h"
#include "../deccfg/DecProfiles.inc"

using namespace dolby;

struct TestConfig : DecDynamicConfig {
    int specialCalls = 0;
    TestConfig() : DecDynamicConfig(-1) {}
    void setSpecialParams(DapParamCache*) override { specialCalls++; }
};

static std::vector<int> allParams() {
    std::vector<int> ids;
    for (const int32_t* t : {kDynamicParams, kMovieParams, kMusicParams, kCustomParams,
                             kAtmosMusicParams, kOffParams, kCommonParams}) {
        const int32_t* p = t + 2;
        for (int i = 0; i < t[1]; i++, p += 3 + p[2]) ids.push_back(p[1]);
    }
    ids.push_back(0x6e6f6569 + 1);  // never set
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

static void dump(const char* what, DapParamCache* c) {
    printf("  %s:", what);
    for (int id : allParams()) {
        DapParamCache::Cache* e = c->get(id);
        if (!e) continue;
        int v[64];
        int n = e->values.get(v, 64);
        printf(" %x%s[", id, e->modified ? "*" : "");
        for (int i = 0; i < n; i++) printf(i ? ",%d" : "%d", v[i]);
        printf("]");
    }
    printf("\n");
}

static void state(TestConfig& t, const char* when) {
    printf("%s: changed=%d dev=%#x prof=%u de=%d out=%d drc=%d ch=%u dax=%d off=%d special=%d\n", when,
           t.isConfigChanged(), t.getActiveDevice(), t.getProfileIndex(), t.getDeGain(),
           t.getOutputLevel(), t.getDrcLevel(), t.getOutChannelCount(), t.getDaxOn(),
           t.needApplyOffParams(), t.specialCalls);
}

int main() {
    TestConfig t;
    state(t, "init");
    printf("setDaxOn(0,1)=%#x setProfileIndex(5)=%#x (2)=%#x\n", t.setDaxOn(false, true),
           t.setProfileIndex(5, false), t.setProfileIndex(2, false));
    printf("setDeGain(10,1)=%#x (3,0)=%#x de=%d (3,1)=%#x de=%d\n", t.setDeGain(10, true),
           t.setDeGain(3, false), t.getDeGain(), t.setDeGain(3, true), t.getDeGain());
    printf("setOutputLevel(-30)=%#x (-24)=%#x (-23)=%#x (-11)=%#x (-10)=%#x (-12)=%#x\n",
           t.setOutputLevel(-30, true), t.setOutputLevel(-24, true), t.setOutputLevel(-23, true),
           t.setOutputLevel(-11, true), t.setOutputLevel(-10, true), t.setOutputLevel(-12, true));
    printf("setActiveDevice(8) virtual=%#x\n", t.setActiveDevice(AUDIO_DEVICE_OUT_WIRED_HEADPHONE, false));
    t.updateCodecType(2);
    state(t, "after setters");
    t.setConfigChanged(false);

    // Not 0x4 (wired headphone): Dolby's getDapParams() crashes on a device without a table.
    const unsigned devices[] = {0x2, 0x8, 0x80, 0x4000, 0x400, 0x8000};
    for (unsigned d : devices) {
        t.DecConfig::setActiveDevice(static_cast<audio_devices_t>(d), false);
        for (int mode = 0; mode < (d == 0x2 ? 4 : 1); mode++) {
            t.setMonoInternalSpeaker(mode & 1);
            t.setSpeakerPortraitMode(mode & 2);
            for (unsigned p = 0; p <= 4; p++) {
                t.setProfileIndex(p, true);
                char when[64];
                snprintf(when, sizeof(when), "dev %#x mode %d profile %u", d, mode, p);
                state(t, when);
                dump("dap", t.getDapParams());
                dump("off", t.getOffParams());
                t.setConfigChanged(false);
            }
        }
    }
    const int ieon = 0x6e6f6569, on = 1, geq[3] = {5, 6, 7};
    printf("setDapParam(2,ieon)=%d changed=%d\n", t.setDapParam(AUDIO_DEVICE_OUT_SPEAKER, ieon, &on, 1),
           t.isConfigChanged());
    t.setConfigChanged(false);
    printf("again=%d changed=%d\n", t.setDapParam(AUDIO_DEVICE_OUT_SPEAKER, ieon, &on, 1), t.isConfigChanged());
    printf("setDapParam(0x20000,x)=%d changed=%d\n",
           t.setDapParam(static_cast<audio_devices_t>(0x20000), ieon, geq, 3), t.isConfigChanged());
    t.DecConfig::setActiveDevice(AUDIO_DEVICE_OUT_SPEAKER, false);
    t.setDapParam(AUDIO_DEVICE_OUT_SPEAKER, 0x6d6f64, geq, 3);
    dump("dap after setDapParam", t.getDapParams());
    state(t, "end");
    return 0;
}
