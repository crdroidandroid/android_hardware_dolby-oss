// Replays an oracle capture of the blob DMS (see test/oracle_to_txt.py) against DaxModel and reports every
// difference. Usage: oracle_replay <dax-default.xml> <oracle.txt> [start profile]   Exit 0 = identical.
// The start profile is the one the DMS had selected when the capture began (it restores it from its database).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "../core/DaxModel.h"

using namespace dax;

namespace {

std::string fmt(const Values& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + std::to_string(v[i]);
    return s + "]";
}

const Tuning* tuningForDevice(const DaxModel& m, unsigned dev) {
    switch (dev) {
        case 0x2: return m.tuningForPort("internal_speaker");
        case 0x8: case 0x4: return m.tuningForPort("headphone");
        case 0x80: return m.tuningForPort("bluetooth");
        case 0x4000: return m.tuningForPort("usb");
    }
    return nullptr;
}

int compare(const std::string& step, unsigned dev, const ParamSet& want, const ParamSet& got) {
    int bad = 0;
    for (auto& [k, v] : want) {
        auto it = got.find(k);
        if (it == got.end()) {
            printf("[%s] dev 0x%x: missing %s = %s\n", step.c_str(), dev, k.c_str(), fmt(v).c_str());
            bad++;
        } else if (it->second != v) {
            printf("[%s] dev 0x%x: %s want %s got %s\n", step.c_str(), dev, k.c_str(), fmt(v).c_str(),
                   fmt(it->second).c_str());
            bad++;
        }
    }
    for (auto& [k, v] : got)
        if (!want.count(k)) {
            printf("[%s] dev 0x%x: extra %s = %s\n", step.c_str(), dev, k.c_str(), fmt(v).c_str());
            bad++;
        }
    return bad;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        fprintf(stderr, "usage: %s dax-default.xml oracle.txt [start-profile]\n", argv[0]);
        return 2;
    }
    DaxModel m;
    std::string err;
    if (!m.load(argv[1], &err)) {
        fprintf(stderr, "load: %s\n", err.c_str());
        return 2;
    }
    std::ifstream in(argv[2]);
    std::string line, step = "init";
    std::map<unsigned, ParamSet> sent;
    int profile = argc == 4 ? atoi(argv[3]) : 0, bad = 0, checked = 0;

    auto finish = [&]() {
        for (auto& [dev, want] : sent) {
            if (dev == 0) continue;  // device 0 is libhwdap's own off set, not DMS output
            ParamSet got;
            if (dev == 0x40000000) {
                got = m.sharedSet(profile);
            } else if (const Tuning* t = tuningForDevice(m, dev)) {
                got = m.deviceSet(profile, *t);
            } else {
                printf("[%s] no tuning for device 0x%x\n", step.c_str(), dev);
                bad++;
                continue;
            }
            bad += compare(step, dev, want, got);
            checked++;
        }
        sent.clear();
    };

    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string kind;
        ss >> kind;
        if (kind == "STEP") {
            finish();
            std::getline(ss >> std::ws, step);
            std::istringstream c(step);
            std::string cmd;
            c >> cmd;
            if (cmd == "profile") {
                c >> profile;
            } else if (cmd == "reset") {
                int p;
                c >> p;
                m.resetProfile(p);
            } else if (cmd == "set") {
                int p, id, v;
                Values vals;
                c >> p >> id;
                while (c >> v) vals.push_back(v);
                m.setParameter(p, id, vals);
            }
        } else if (kind == "SENT") {
            std::string dev, cc;
            ss >> dev >> cc;
            Values v;
            int x;
            while (ss >> x) v.push_back(x);
            sent[static_cast<unsigned>(std::stoul(dev, nullptr, 16))][cc] = v;
        }
    }
    finish();
    printf("%d device sets checked, %d differences\n", checked, bad);
    return bad == 0 && checked > 0 ? 0 : 1;
}
