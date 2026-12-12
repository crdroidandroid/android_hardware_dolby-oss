// Loads a Codec2 decoder library directly (CreateCodec2Factory, like a C2 store does), feeds it the frames of a
// raw AC-3 / E-AC-3 / AC-4 elementary stream and writes the decoded PCM. Used to check the Sony Dolby C2
// decoders on raphael without registering a C2 service.
// Usage: c2dec_test <decoder.so> <in.ac3|.eac3|.ac4> <out.pcm> [frame duration us, default 32000]
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

#include <condition_variable>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include <C2Component.h>
#include <C2Config.h>
#include <C2PlatformSupport.h>

namespace {

// Frame length of the sync frame at p (AC-3, E-AC-3 or AC-4), 0 if none.
size_t frameSize(const uint8_t* p, size_t left) {
    static const uint16_t kAc3Words[38][3] = {
        {64, 69, 96},     {64, 70, 96},     {80, 87, 120},    {80, 88, 120},    {96, 104, 144},   {96, 105, 144},
        {112, 121, 168},  {112, 122, 168},  {128, 139, 192},  {128, 140, 192},  {160, 174, 240},  {160, 175, 240},
        {192, 208, 288},  {192, 209, 288},  {224, 243, 336},  {224, 244, 336},  {256, 278, 384},  {256, 279, 384},
        {320, 348, 480},  {320, 349, 480},  {384, 417, 576},  {384, 418, 576},  {448, 487, 672},  {448, 488, 672},
        {512, 557, 768},  {512, 558, 768},  {640, 696, 960},  {640, 697, 960},  {768, 835, 1152}, {768, 836, 1152},
        {896, 975, 1344}, {896, 976, 1344}, {1024, 1114, 1536}, {1024, 1115, 1536}, {1152, 1253, 1728},
        {1152, 1254, 1728}, {1280, 1393, 1920}, {1280, 1394, 1920}};
    if (left < 7) return 0;
    if (p[0] == 0x0b && p[1] == 0x77) {
        int bsid = p[5] >> 3;
        if (bsid > 10) return ((((p[2] & 7) << 8) | p[3]) + 1) * 2;  // E-AC-3: frmsiz in 16-bit words - 1
        int fscod = p[4] >> 6, frmsizecod = p[4] & 0x3f;
        return fscod < 3 && frmsizecod < 38 ? kAc3Words[frmsizecod][fscod] * 2 : 0;
    }
    if (p[0] == 0xac && (p[1] == 0x40 || p[1] == 0x41)) {  // AC-4 sync frame: header + frame (+ CRC for 0xac41)
        size_t n = (p[2] << 8) | p[3], hdr = 4;
        if (n == 0xffff) n = (p[4] << 16) | (p[5] << 8) | p[6], hdr = 7;
        return hdr + n + (p[1] == 0x41 ? 2 : 0);
    }
    return 0;
}

struct Listener : C2Component::Listener {
    std::mutex lock;
    std::condition_variable cv;
    std::vector<uint8_t> pcm;
    int done = 0, errors = 0;
    bool eos = false;

    void onWorkDone_nb(std::weak_ptr<C2Component>, std::list<std::unique_ptr<C2Work>> items) override {
        std::lock_guard<std::mutex> l(lock);
        for (auto& w : items) {
            done++;
            if (w->result != C2_OK && w->result != C2_NOT_FOUND) errors++;
            if (w->worklets.empty()) continue;
            auto& out = w->worklets.front()->output;
            if (out.flags & C2FrameData::FLAG_END_OF_STREAM) eos = true;
            for (auto& b : out.buffers) {
                if (!b) continue;
                for (auto& blk : b->data().linearBlocks()) {
                    C2ReadView v = blk.map().get();
                    pcm.insert(pcm.end(), v.data(), v.data() + v.capacity());
                }
            }
        }
        cv.notify_all();
    }
    void onTripped_nb(std::weak_ptr<C2Component>, std::vector<std::shared_ptr<C2SettingResult>>) override {}
    void onError_nb(std::weak_ptr<C2Component>, uint32_t code) override {
        fprintf(stderr, "component error 0x%x\n", code);
        std::lock_guard<std::mutex> l(lock);
        errors++;
        eos = true;
        cv.notify_all();
    }
};

}  // namespace

int main(int argc, char** argv) {
    // Binder thread pool, so oneway callbacks (e.g. DMS onEvent parameter pushes to the decoder) get delivered.
    if (void* b = dlopen("libbinder_ndk.so", RTLD_NOW)) {
        if (auto start = (void (*)())dlsym(b, "ABinderProcess_startThreadPool")) start();
    }
    if (argc != 4 && argc != 5) {
        fprintf(stderr, "usage: %s decoder.so in out.pcm [frame-us]\n", argv[0]);
        return 2;
    }
    void* lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return 1;
    }
    auto create = reinterpret_cast<C2ComponentFactory* (*)()>(dlsym(lib, "CreateCodec2Factory"));
    C2ComponentFactory* factory = create ? create() : nullptr;
    std::shared_ptr<C2Component> comp;
    if (!factory || factory->createComponent(1, &comp, [](C2Component* c) { delete c; }) != C2_OK || !comp) {
        fprintf(stderr, "createComponent failed\n");
        return 1;
    }
    printf("component: %s\n", comp->intf()->getName().c_str());

    std::ifstream f(argv[2], std::ios::binary);
    std::vector<uint8_t> in((std::istreambuf_iterator<char>(f)), {});
    auto listener = std::make_shared<Listener>();
    comp->setListener_vb(listener, C2_MAY_BLOCK);
    std::shared_ptr<C2BlockPool> pool;
    if (android::GetCodec2BlockPool(C2BlockPool::BASIC_LINEAR, comp, &pool) != C2_OK || comp->start() != C2_OK) {
        fprintf(stderr, "pool/start failed\n");
        return 1;
    }

    uint64_t frameUs = argc == 5 ? strtoull(argv[4], nullptr, 10) : 32000;
    // "C2FR" input: a list of {u32 flags, u32 len, data} records (flags: 1 = codec config), for streams
    // that are not self-delimiting or need a config buffer first.
    bool framed = in.size() > 4 && !memcmp(in.data(), "C2FR", 4);
    int frames = 0;
    for (size_t off = framed ? 4 : 0; off < in.size();) {
        uint32_t flags = 0;
        size_t n;
        if (framed) {
            if (off + 8 > in.size()) break;
            memcpy(&flags, &in[off], 4);
            uint32_t len;
            memcpy(&len, &in[off + 4], 4);
            off += 8, n = len;
        } else {
            n = frameSize(in.data() + off, in.size() - off);
        }
        if (!n || off + n > in.size()) break;
        std::shared_ptr<C2LinearBlock> blk;
        if (pool->fetchLinearBlock(n, {C2MemoryUsage::CPU_READ, C2MemoryUsage::CPU_WRITE}, &blk) != C2_OK) return 1;
        C2WriteView wv = blk->map().get();
        memcpy(wv.data(), in.data() + off, n);
        auto work = std::make_unique<C2Work>();
        work->input.flags = flags & 1 ? C2FrameData::FLAG_CODEC_CONFIG : C2FrameData::flags_t(0);
        work->input.ordinal.frameIndex = frames;
        work->input.ordinal.timestamp = uint64_t(frames) * frameUs;
        work->input.ordinal.customOrdinal = uint64_t(frames) * frameUs;  // CCodec sets it to the timestamp too
        work->input.buffers.push_back(C2Buffer::CreateLinearBuffer(blk->share(0, n, C2Fence())));
        work->worklets.emplace_back(new C2Worklet);
        std::list<std::unique_ptr<C2Work>> items;
        items.push_back(std::move(work));
        if (comp->queue_nb(&items) != C2_OK) return 1;
        frames++, off += n;
    }
    auto eos = std::make_unique<C2Work>();
    eos->input.flags = C2FrameData::FLAG_END_OF_STREAM;
    eos->input.ordinal.frameIndex = frames;
    eos->worklets.emplace_back(new C2Worklet);
    std::list<std::unique_ptr<C2Work>> items;
    items.push_back(std::move(eos));
    comp->queue_nb(&items);

    std::unique_lock<std::mutex> l(listener->lock);
    listener->cv.wait_for(l, std::chrono::seconds(20), [&] { return listener->eos; });

    std::vector<std::unique_ptr<C2Param>> params;
    C2StreamSampleRateInfo::output rate(0u);
    C2StreamChannelCountInfo::output ch(0u);
    comp->intf()->query_vb({&rate, &ch}, {}, C2_DONT_BLOCK, &params);
    printf("frames in %d, works done %d, errors %d, eos %d, pcm bytes %zu, rate %u, channels %u\n", frames,
           listener->done, listener->errors, listener->eos, listener->pcm.size(), rate.value, ch.value);
    std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<char*>(listener->pcm.data()), listener->pcm.size());
    l.unlock();
    comp->stop();
    return listener->pcm.empty() ? 1 : 0;
}
