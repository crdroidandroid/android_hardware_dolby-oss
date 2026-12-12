// Ask the running DMS what Sony's decoders ask it, through Sony's libdmshal (dolby::DmsHal::create(), AIDL then
// HIDL), and print the answers: the reference for an OSS DMS. Vtable slots and layouts are from libdeccfg's
// DecDynamicConfig::connectService()/checkShareConfig() (Sony DAX3 3.7). usage: dms_probe (prints every read-only call)
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include <utils/KeyedVector.h>

namespace dolby {
struct IDmsHal;
struct DmsHal { static std::shared_ptr<IDmsHal> create(); };
struct DapParamCache;
}  // namespace dolby

using Vfn = void*;
template <typename F> static F slot(void* obj, size_t off) { return reinterpret_cast<F>((*reinterpret_cast<Vfn**>(obj))[off / 8]); }
static void fourcc(int v, char* s) { for (int i = 0; i < 4; i++) s[i] = char(v >> (8 * i)); s[4] = 0; }

int main() {
    std::shared_ptr<dolby::IDmsHal> dms = dolby::DmsHal::create();
    if (!dms) { printf("no DMS\n"); return 1; }
    void* d = dms.get();
    // 0x50: int getIntParams(const std::vector<int>& keys, std::vector<long>* values)
    const char keys[] = "MKPSPKPSVEDATCHCOPADMAEDOMPA";
    std::vector<int> k(7);
    for (int i = 0; i < 7; i++) k[i] = *reinterpret_cast<const int*>(keys + 4 * i);
    std::vector<long> v(7, -12345);
    int r = slot<int (*)(void*, const std::vector<int>&, std::vector<long>*)>(d, 0x50)(d, k, &v);
    printf("getIntParams -> %d\n", r);
    for (int i = 0; i < 7; i++) { char s[5]; fourcc(k[i], s); printf("  %s = %ld\n", s, v[i]); }
    // 0x48: int getIntParam(int key, long* value)
    for (int key : {0x42425f48, 0x42425f4c, 0x44564c41, 0x44465341, 0x44445341, 0x44485341, 0x44544656, 0x434c544d,
                    0x434c5450, 0x44434350, 0x44474541}) {
        long x = -12345; char s[5]; fourcc(key, s);
        int rr = slot<int (*)(void*, int, long*)>(d, 0x48)(d, key, &x);
        printf("getIntParam(%s) -> %d, %ld\n", s, rr, x);
    }
    // 0x68: int getStoredParams(bool, int, std::vector<int>*, KeyedVector<audio_devices_t, shared_ptr<DapParamCache>>*, bool*)
    std::vector<int> profiles;
    android::KeyedVector<uint32_t, std::shared_ptr<dolby::DapParamCache>> caches;
    bool flag = false;
    r = slot<int (*)(void*, bool, int, std::vector<int>*, void*, bool*)>(d, 0x68)(d, false, 0, &profiles, &caches, &flag);
    printf("getStoredParams -> %d, flag %d, %zu ints, %zu devices\n", r, flag, profiles.size(), caches.size());
    for (int p : profiles) printf("  int %d\n", p);
    for (size_t i = 0; i < caches.size(); i++) {
        // DapParamCache: +8 entries {int id; Values* v} (16 bytes), +0x10 count; Values: {int n; int* data at +8}
        const char* c = reinterpret_cast<const char*>(caches.valueAt(i).get());
        const char* e = *reinterpret_cast<const char* const*>(c + 8);
        int n = *reinterpret_cast<const int*>(c + 0x10);
        printf("  device 0x%x: %d params\n", caches.keyAt(i), n);
        for (int j = 0; j < n; j++) {
            int id = *reinterpret_cast<const int*>(e + 16 * j);
            const char* val = *reinterpret_cast<const char* const*>(e + 16 * j + 8);
            int cnt = *reinterpret_cast<const int*>(val);
            const int* data = *reinterpret_cast<const int* const*>(val + 8);
            char s[5]; fourcc(id, s); printf("    %s #%d:", s, cnt);
            for (int q = 0; q < cnt && q < 24; q++) printf(" %d", data[q]);
            printf("%s\n", cnt > 24 ? " ..." : "");
        }
    }
    // Slots (declaration order of dolby::IDmsHal, anchored by 0x48/0x50/0x68/0xa0 above): 0x10 getActiveDevice,
    // 0x18 getAvailableTuningDevices, 0x20 ...Len, 0x28 getChannelCount, 0x40 getIeqPresetName, 0x58 getProfileName,
    // 0x60 getSelectedTuningDevice.
    int iv = -1;
    r = slot<int (*)(void*, int*)>(d, 0x10)(d, &iv);
    printf("getActiveDevice -> %d, %d\n", r, iv);
    iv = -1;
    r = slot<int (*)(void*, int*)>(d, 0x28)(d, &iv);
    printf("getChannelCount -> %d, %d\n", r, iv);
    for (int port = 0; port < 7; port++) {
        int len = -1;
        int rl = slot<int (*)(void*, int, int*)>(d, 0x20)(d, port, &len);
        std::vector<uint8_t> names, sel;
        int rn = slot<int (*)(void*, int, std::vector<uint8_t>*)>(d, 0x18)(d, port, &names);
        int rs = slot<int (*)(void*, int, std::vector<uint8_t>*)>(d, 0x60)(d, port, &sel);
        printf("port %d: len %d (%d) names[%zu]='%.*s' (%d) selected='%.*s' (%d)\n", port, len, rl, names.size(),
               int(names.size()), (const char*)names.data(), rn, int(sel.size()), (const char*)sel.data(), rs);
    }
    for (int i = -1; i < 12; i++) {
        std::string pn, in;
        int rp = slot<int (*)(void*, int, std::string*)>(d, 0x58)(d, i, &pn);
        int ri = slot<int (*)(void*, int, std::string*)>(d, 0x40)(d, i, &in);
        printf("profile %d: '%s' (%d)  ieq %d: '%s' (%d)\n", i, pn.c_str(), rp, i, in.c_str(), ri);
    }
    return 0;
}
