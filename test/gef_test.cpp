// Host self-check for gef/QtiGef.cpp: session list, event fan-out, replay, HAL-less returns.
// g++ -std=c++17 -Itest/hoststub test/gef_test.cpp -ldl -lpthread && ./a.out
#include "../gef/QtiGef.cpp"
#include <assert.h>

static int nDev, nToggle;
static uint32_t lastApp, lastUuid0, lastData = 1;
static void cb(void*, int type, Event ev) {
    if (type == 1) { nDev++; lastApp = ev.appType; lastUuid0 = ev.uuid.w[0]; lastData = ev.data; }
    else { nToggle++; assert(ev.flag == 1 || ev.flag == 0); }
}

int main() {
    void* gef = gef_init(reinterpret_cast<void*>(0x1));
    gef_device_config_cb(gef, 2, 3, 48000, 10011, 0x11134);   // before anyone listens
    gef_device_config_cb(gef, 2, 3, 48000, 10011, 0x11134);   // same app: one replay slot
    gef_device_config_cb(gef, 2, 3, 48000, 10011, 0x11131);
    void* a = gef_register_session(Uuid{{0x9d4921da, 1, 2, 3}});
    void* b = gef_register_session(Uuid{{0x1eab784c, 1, 2, 3}});
    assert(a && b && a != b);
    assert(gef_register_callback(a, cb, nullptr) == 0);
    assert(nDev == 2 && lastApp == 0x11131 && lastUuid0 == 0x9d4921da && lastData == 0);  // replayed
    gef_device_config_cb(gef, 2, 3, 48000, 10011, 0x11130);
    assert(nDev == 3 && lastApp == 0x11130);
    assert(gef_enable_effect(b) == 0 && nToggle == 1);   // a hears about b
    assert(gef_enable_effect(a) == 0 && nToggle == 1);   // not about itself
    CalInfoV1 ci{};
    Data d{nullptr, 0};
    assert(gef_set_param_v1(a, &ci, &d) == -ENOSYS);     // no HAL on the host
    assert(gef_store_cacheparam_v1(a, &ci, &d) == 0);    // blob quirk
    assert(gef_set_param_v1(nullptr, &ci, &d) == -EINVAL);
    assert(gef_deregister_session(b) == 0 && gef_deregister_session(a) == 0);
    gef_device_config_cb(gef, 2, 3, 48000, 10011, 0x11134);
    assert(nDev == 3);
    uint32_t v2[] = {7, 99, 1, 2}, v1[3] = {};
    copy_v2_to_v1(v1, v2, sizeof(v1));
    assert(v1[0] == 7 && v1[1] == 1 && v1[2] == 2);
    puts("gef_test OK");
}
