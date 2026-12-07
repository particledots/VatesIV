#include "vates/Types.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace vates
{
namespace
{
    int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

    void clampCell (Cell& c)
    {
        c.scale &= 0xFFFu;
        c.root = (int8_t) clampi (c.root, 0, 11);
        c.octave = (int8_t) clampi (c.octave, -3, 3);
        c.trig = (uint8_t) clampi (c.trig, 0, 1);
        c.gate = (uint8_t) clampi (c.gate, 0, 2);
        c.trsp = (uint8_t) clampi (c.trsp, 0, 3);
        c.group = (uint8_t) clampi (c.group, 0, 2);
        c.arpMode = (uint8_t) clampi (c.arpMode, 0, kNumArpModes - 1);
        c.arpSpread = (uint8_t) clampi (c.arpSpread, 1, 4);
        for (auto& m : c.micro) m = (int8_t) clampi (m, -50, 50);
    }

    void clampSlot (Slot& s)
    {
        for (auto& ch : s.cell) for (auto& c : ch) clampCell (c);
        for (int k = 0; k < kChannels; ++k)
        {
            s.interaction[k] = (uint8_t) (k == 0 ? 0 : clampi (s.interaction[k], 0, 2));
            s.midiMode[k] = (uint8_t) clampi (s.midiMode[k], 0, 3);
        }
        s.share = (uint8_t) clampi (s.share, 0, 2);
        s.hold = (uint8_t) clampi (s.hold, 0, 1);
    }

    void writeSlot (std::ostringstream& o, const Slot& s, const char* name)
    {
        o << "slot " << name << "\n";
        for (int k = 0; k < kChannels; ++k)
            for (int h = 0; h < kHarmonies; ++h)
            {
                const Cell& c = s.cell[k][h];
                o << "cell " << k << " " << h << " " << c.scale << " " << (int) c.root << " " << (int) c.octave << " "
                  << (int) c.trig << " " << (int) c.gate << " " << (int) c.trsp << " " << (int) c.group << " "
                  << (int) c.arpMode << " " << (int) c.arpSpread;
                for (int m : c.micro) o << " " << m;
                o << "\n";
            }
        for (int k = 0; k < kChannels; ++k)
            o << "chan " << k << " " << (s.arp[k] ? 1 : 0) << " " << (int) s.interaction[k] << " " << (int) s.midiMode[k] << "\n";
        o << "opt " << (int) s.share << " " << (int) s.hold << "\n";
    }
}

Slot defaultSlot()
{
    Slot s;
    const uint16_t major = (1u << 0) | (1u << 2) | (1u << 4) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 11);
    const int deg[7] = { 0, 2, 4, 5, 7, 9, 11 };
    for (int h = 0; h < kHarmonies; ++h)
    {
        const int d = h % 7;                                 // I ii iii IV V vi vii° I
        s.cell[0][h].scale = major;
        s.cell[1][h].scale = (uint16_t) (1u << deg[d]);                // root
        s.cell[1][h].octave = -1;
        s.cell[2][h].scale = (uint16_t) (1u << deg[(d + 2) % 7]);      // third
        s.cell[3][h].scale = (uint16_t) (1u << deg[(d + 4) % 7]);      // fifth
    }
    return s;
}

State defaultState()
{
    State st;
    st.work = defaultSlot();
    for (auto& sl : st.slots) sl = defaultSlot();   // M2 fills the factory tables
    return st;
}

void clampAll (State& st)
{
    clampSlot (st.work);
    for (auto& s : st.slots) clampSlot (s);
    st.current = (uint8_t) clampi (st.current, 0, kSlots - 1);
    auto& r = st.routing;
    for (int k = 0; k < kChannels; ++k)
    {
        r.source[k] = (uint8_t) clampi (r.source[k], 0, 2);
        r.listen[k] = (uint8_t) clampi (r.listen[k], 0, 16);
        r.cc[k] = (uint8_t) clampi (r.cc[k], 0, 31);
        r.out[k] = (uint8_t) clampi (r.out[k], 1, 16);
    }
    r.control = (uint8_t) clampi (r.control, 0, 16);
    r.ccLow = (uint8_t) clampi (r.ccLow, 0, 126);
    r.ccHigh = (uint8_t) clampi (r.ccHigh, r.ccLow + 1, 127);
    r.harmonyCC = (int8_t) clampi (r.harmonyCC, -1, 31);
    r.transposeCC = (int8_t) clampi (r.transposeCC, -1, 31);
    r.bendRange = (uint8_t) clampi (r.bendRange, 0, kNumBendRanges - 1);
    r.seed = (uint16_t) clampi (r.seed, 1, 9999);
    r.ccVelocity = (uint8_t) clampi (r.ccVelocity, 1, 127);
}

std::string serialize (const State& st)
{
    std::ostringstream o;
    o << "VATESIV 1\n";
    writeSlot (o, st.work, "W");
    for (int i = 0; i < kSlots; ++i) writeSlot (o, st.slots[i], std::to_string (i).c_str());
    o << "current " << (int) st.current << "\n";
    const auto& r = st.routing;
    for (int k = 0; k < kChannels; ++k)
        o << "route " << k << " " << (int) r.source[k] << " " << (int) r.listen[k] << " " << (int) r.cc[k] << " " << (int) r.out[k] << "\n";
    o << "control " << (int) r.control << "\n";
    o << "ccrange " << (int) r.ccLow << " " << (int) r.ccHigh << "\n";
    o << "keycc " << (int) r.harmonyCC << " " << (int) r.transposeCC << "\n";
    o << "bend " << (int) r.bendRange << "\n";
    o << "seed " << (int) r.seed << "\n";
    o << "ccvel " << (int) r.ccVelocity << "\n";
    return o.str();
}

bool parse (const std::string& text, State& out)
{
    std::istringstream in (text);
    std::string line;
    if (! std::getline (in, line) || line.rfind ("VATESIV ", 0) != 0) return false;
    State st = defaultState();
    Slot* cur = nullptr;
    auto nums = [] (std::istringstream& ls, std::vector<long>& v) {
        long x; v.clear();
        while (ls >> x) v.push_back (x);
    };
    std::vector<long> v;
    while (std::getline (in, line))
    {
        std::istringstream ls (line);
        std::string key;
        if (! (ls >> key)) continue;
        if (key == "slot")
        {
            std::string name; ls >> name;
            if (name == "W") cur = &st.work;
            else
            {
                char* end = nullptr;
                const long i = std::strtol (name.c_str(), &end, 10);
                cur = (end != name.c_str() && *end == 0 && i >= 0 && i < kSlots) ? &st.slots[i] : nullptr;
            }
            continue;
        }
        nums (ls, v);
        if (key == "cell" && cur != nullptr && v.size() >= 23)
        {
            if (v[0] < 0 || v[0] >= kChannels || v[1] < 0 || v[1] >= kHarmonies) continue;
            Cell& c = cur->cell[v[0]][v[1]];
            c.scale = (uint16_t) (v[2] & 0xFFF); c.root = (int8_t) clampi ((int) v[3], 0, 11);
            c.octave = (int8_t) clampi ((int) v[4], -3, 3); c.trig = (uint8_t) clampi ((int) v[5], 0, 1);
            c.gate = (uint8_t) clampi ((int) v[6], 0, 2); c.trsp = (uint8_t) clampi ((int) v[7], 0, 3);
            c.group = (uint8_t) clampi ((int) v[8], 0, 2); c.arpMode = (uint8_t) clampi ((int) v[9], 0, kNumArpModes - 1);
            c.arpSpread = (uint8_t) clampi ((int) v[10], 1, 4);
            for (int m = 0; m < 12; ++m) c.micro[m] = (int8_t) clampi ((int) v[(size_t) (11 + m)], -50, 50);
        }
        else if (key == "chan" && cur != nullptr && v.size() >= 4 && v[0] >= 0 && v[0] < kChannels)
        {
            cur->arp[v[0]] = v[1] != 0;
            cur->interaction[v[0]] = (uint8_t) clampi ((int) v[2], 0, 2);
            cur->midiMode[v[0]] = (uint8_t) clampi ((int) v[3], 0, 3);
        }
        else if (key == "opt" && cur != nullptr && v.size() >= 2)
        {
            cur->share = (uint8_t) clampi ((int) v[0], 0, 2);
            cur->hold = (uint8_t) clampi ((int) v[1], 0, 1);
        }
        else if (key == "current" && v.size() >= 1) st.current = (uint8_t) clampi ((int) v[0], 0, kSlots - 1);
        else if (key == "route" && v.size() >= 5 && v[0] >= 0 && v[0] < kChannels)
        {
            const int k = (int) v[0];
            st.routing.source[k] = (uint8_t) clampi ((int) v[1], 0, 2);
            st.routing.listen[k] = (uint8_t) clampi ((int) v[2], 0, 16);
            st.routing.cc[k] = (uint8_t) clampi ((int) v[3], 0, 31);
            st.routing.out[k] = (uint8_t) clampi ((int) v[4], 1, 16);
        }
        else if (key == "control" && v.size() >= 1) st.routing.control = (uint8_t) clampi ((int) v[0], 0, 16);
        else if (key == "ccrange" && v.size() >= 2) { st.routing.ccLow = (uint8_t) clampi ((int) v[0], 0, 127); st.routing.ccHigh = (uint8_t) clampi ((int) v[1], 0, 127); }
        else if (key == "keycc" && v.size() >= 2) { st.routing.harmonyCC = (int8_t) clampi ((int) v[0], -1, 31); st.routing.transposeCC = (int8_t) clampi ((int) v[1], -1, 31); }
        else if (key == "bend" && v.size() >= 1) st.routing.bendRange = (uint8_t) clampi ((int) v[0], 0, kNumBendRanges - 1);
        else if (key == "seed" && v.size() >= 1) st.routing.seed = (uint16_t) clampi ((int) v[0], 1, 9999);
        else if (key == "ccvel" && v.size() >= 1) st.routing.ccVelocity = (uint8_t) clampi ((int) v[0], 1, 127);
    }
    clampAll (st);
    out = st;
    return true;
}
}
