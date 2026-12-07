// Vates IV engine self-test. Runs on every push (CI job "Engine self-test"); any failure turns the build red.

#include "vates/Edit.h"
#include "vates/Engine.h"
#include "vates/Types.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace vates;

static long checks = 0, failures = 0;
#define CHECK(cond, ...)                                                              \
    do { ++checks; if (! (cond)) { ++failures; if (failures < 60) {                   \
        std::printf ("FAIL line %d: %s   ", __LINE__, #cond); std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (0)

// ------------------------------------------------------------------------------------------------ harness

struct Msg { long long at; int status, d1, d2; bool passed; int index; };

struct Collect final : Sink
{
    std::vector<Msg>* out; long long base; const std::vector<InEvent>* in;
    void send (int offset, int status, int d1, int d2) override { out->push_back ({ base + offset, status, d1, d2, false, -1 }); }
    void pass (int index) override
    {
        const auto& e = (*in)[(size_t) index];
        out->push_back ({ base + e.offset, e.status, e.d1, e.d2, true, index });
    }
};

struct Rig
{
    Engine eng;
    State st = defaultState();
    Settings set;
    Transport tr;
    long long now = 0;
    double sr = 48000.0;
    std::vector<Msg> all;
    Rig (double rate = 48000.0) : sr (rate) { eng.prepare (sr); eng.setProgram (st.work, st.routing); }
    void program() { eng.setProgram (st.work, st.routing); }
    // Runs one block with the given events (offsets inside the block). Returns what came out.
    std::vector<Msg> block (std::vector<InEvent> ev, int n = 256, bool bypass = false)
    {
        std::vector<Msg> out;
        Collect c; c.out = &out; c.base = now; c.in = &ev;
        eng.process (set, tr, ev.data(), (int) ev.size(), n, bypass, c);
        if (tr.playing) tr.ppq += (double) n / sr * tr.bpm / 60.0;
        now += n;
        all.insert (all.end(), out.begin(), out.end());
        return out;
    }
};

static InEvent on (int ch, int note, int vel = 100, int at = 0) { return { at, (uint8_t) (0x90 | (ch - 1)), (uint8_t) note, (uint8_t) vel, true }; }
static InEvent off (int ch, int note, int at = 0) { return { at, (uint8_t) (0x80 | (ch - 1)), (uint8_t) note, 0, true }; }
static InEvent cc (int ch, int num, int val, int at = 0) { return { at, (uint8_t) (0xB0 | (ch - 1)), (uint8_t) num, (uint8_t) val, true }; }

static std::vector<std::pair<int,int>> onsOf (const std::vector<Msg>& v)   // (channel 1..16, pitch) of note-ons made
{
    std::vector<std::pair<int,int>> r;
    for (auto& m : v) if (! m.passed && (m.status & 0xF0) == 0x90) r.push_back ({ (m.status & 15) + 1, m.d1 });
    return r;
}
static std::vector<Msg> ofCh (const std::vector<Msg>& v, int ch) { std::vector<Msg> r; for (auto& m : v) if (! m.passed && (m.status & 15) == ch - 1) r.push_back (m); return r; }
static bool onlyOn (const std::vector<Msg>& v, int ch, int p) { auto o = onsOf (v); return o.size() == 1 && o[0].first == ch && o[0].second == p; }
static int countMade (const std::vector<Msg>& v) { int n = 0; for (auto& m : v) n += m.passed ? 0 : 1; return n; }

// A model of the instrument: what is sounding, counted per channel and pitch. Returns false on an off with nothing on.
struct Instrument
{
    int count[16][128] {};
    int strayOffs = 0;
    void feed (const std::vector<Msg>& v)
    {
        for (auto& m : v)
        {
            const int t = m.status & 0xF0, ch = m.status & 15;
            if (t == 0x90 && m.d2 > 0) ++count[ch][m.d1];
            else if (t == 0x80 || t == 0x90) { if (count[ch][m.d1] > 0) --count[ch][m.d1]; else ++strayOffs; }
            else if (t == 0xB0 && (m.d1 == 123 || m.d1 == 120)) for (auto& c : count[ch]) c = 0;
        }
    }
    int sounding() const { int n = 0; for (auto& r : count) for (int c : r) n += c; return n; }
};

// ------------------------------------------------------------------------------------------------ 1. the maths

static int refQuantize (uint16_t heard, double x)
{
    if (heard == 0) return kNoNote;
    int best = kNoNote; double bd = 1e9;
    for (int n = -40; n < 170; ++n)
        if (heard & (1u << (((n % 12) + 12) % 12)))
        {
            const double d = std::fabs (n - x);
            if (d < bd - 1e-9) { bd = d; best = n; }
        }
    return best;
}

static void testQuantizer()
{
    long n = 0;
    for (int mask = 0; mask < 4096; ++mask)
        for (int root = 0; root < 12; ++root)
        {
            Cell c; c.scale = (uint16_t) mask; c.root = (int8_t) root;
            const uint16_t heard = heardMask (c);
            // heard mask = stored mask moved up by root
            uint16_t expect = 0;
            for (int pc = 0; pc < 12; ++pc) if (mask & (1 << pc)) expect |= (uint16_t) (1u << ((pc + root) % 12));
            if (heard != expect) CHECK (false, "heard mask %d root %d", mask, root);
            for (int x = 0; x < 128; ++x)
            {
                ++n;
                const int q = quantize (c, x), r = refQuantize (heard, x);
                if (q != r) { CHECK (false, "quantize mask %d root %d note %d: %d, expected %d", mask, root, x, q, r); }
            }
        }
    CHECK (true, "%ld", n);
    std::printf ("quantizer: every scale (4096) x every root (12) x every note (128) = %ld cases against a brute-force search\n", n);
    // fractional inputs (CC) and the tie rule
    std::mt19937 rng (5);
    for (int i = 0; i < 200000; ++i)
    {
        Cell c; c.scale = (uint16_t) (rng() & 0xFFF); c.root = (int8_t) (rng() % 12);
        const double x = (rng() % 1280000) / 10000.0;
        CHECK (quantize (c, x) == refQuantize (heardMask (c), x), "fractional %f", x);
    }
    { Cell c; c.scale = (1u << 0) | (1u << 2); CHECK (quantize (c, 61) == 60, "C# between C and D goes down to C"); }
    { Cell c; c.scale = 0; CHECK (quantize (c, 60) == kNoNote && channelNote (c, 60, 5) == -1, "empty scale: silent"); }

    // channelNote: every transpose mode, amount, octave
    for (int mode = 0; mode < 4; ++mode)
        for (int amt = -24; amt <= 24; ++amt)
            for (int oct = -3; oct <= 3; ++oct)
                for (int x = 0; x < 128; x += 3)
                {
                    Cell c; c.scale = 0x0AB5; c.root = 2; c.trsp = (uint8_t) mode; c.octave = (int8_t) oct;   // D major
                    int expect;
                    if (mode == kTrspPre) expect = refQuantize (heardMask (c), x + amt);
                    else expect = refQuantize (heardMask (c), x);
                    if (mode == kTrspPost) expect += amt;
                    if (mode == kTrspOct) expect += 12 * (int) std::floor (amt / 12.0 + 0.5);
                    expect += 12 * oct;
                    while (expect < 0) expect += 12;
                    while (expect > 127) expect -= 12;
                    CHECK (channelNote (c, x, amt) == expect, "mode %d amount %d octave %d note %d", mode, amt, oct, x);
                }
}

// ------------------------------------------------------------------------------------------------ 2. state

static void randomise (State& s, std::mt19937& rng)
{
    auto cellR = [&] (Cell& c) {
        c.scale = (uint16_t) (rng() & 0xFFF); c.root = (int8_t) (rng() % 12); c.octave = (int8_t) ((int) (rng() % 7) - 3);
        c.trig = (uint8_t) (rng() % 2); c.gate = (uint8_t) (rng() % 3); c.trsp = (uint8_t) (rng() % 4); c.group = (uint8_t) (rng() % 3);
        c.arpMode = (uint8_t) (rng() % 5); c.arpSpread = (uint8_t) (1 + rng() % 4);
        for (auto& m : c.micro) m = (int8_t) ((int) (rng() % 101) - 50);
    };
    auto slotR = [&] (Slot& sl) {
        for (auto& r : sl.cell) for (auto& c : r) cellR (c);
        for (int k = 0; k < 4; ++k) { sl.arp[k] = rng() % 2; sl.interaction[k] = (uint8_t) (k ? rng() % 3 : 0); sl.midiMode[k] = (uint8_t) (rng() % 4); }
        sl.share = (uint8_t) (rng() % 3); sl.hold = (uint8_t) (rng() % 2);
    };
    slotR (s.work);
    for (auto& sl : s.slots) slotR (sl);
    s.current = (uint8_t) (rng() % 10);
    auto& r = s.routing;
    for (int k = 0; k < 4; ++k) { r.source[k] = (uint8_t) (rng() % 3); r.listen[k] = (uint8_t) (rng() % 17); r.cc[k] = (uint8_t) (rng() % 32); r.out[k] = (uint8_t) (1 + rng() % 16); }
    r.control = (uint8_t) (rng() % 17); r.ccLow = (uint8_t) (rng() % 60); r.ccHigh = (uint8_t) (61 + rng() % 60);
    r.harmonyCC = (int8_t) ((int) (rng() % 33) - 1); r.transposeCC = (int8_t) ((int) (rng() % 33) - 1);
    r.bendRange = (uint8_t) (rng() % 6); r.seed = (uint16_t) (1 + rng() % 9999); r.ccVelocity = (uint8_t) (1 + rng() % 127);
}

static void testState()
{
    std::mt19937 rng (11);
    for (int i = 0; i < 300; ++i)
    {
        State a = defaultState(); randomise (a, rng);
        const std::string t = serialize (a);
        State b; CHECK (parse (t, b), "parses");
        CHECK (serialize (b) == t, "round trip %d", i);
    }
    State d; CHECK (! parse ("", d) && ! parse ("hello\nslot W\n", d), "junk is refused");
    State e; CHECK (parse ("VATESIV 1\nslot W\ncell 0 0 99999 77 -9 5 9 9 9 9 9 900 -900 1 1 1 1 1 1 1 1 1 1\nroute 0 7 99 99 0\n", e), "out of range loads");
    CHECK (e.work.cell[0][0].scale == (99999 & 0xFFF) && e.work.cell[0][0].root == 11 && e.work.cell[0][0].octave == -3
           && e.work.cell[0][0].trig == 1 && e.work.cell[0][0].gate == 2 && e.work.cell[0][0].micro[0] == 50
           && e.work.cell[0][0].micro[1] == -50 && e.routing.source[0] == 2 && e.routing.out[0] == 1, "values kept in range");
    State f; CHECK (parse ("VATESIV 7\nsomething new 1 2 3\n", f) && serialize (f) == serialize (defaultState()), "a later version's unknown lines are ignored");
}

// ------------------------------------------------------------------------------------------------ 3. editing and groups

static void testEdit()
{
    Slot s = defaultSlot();
    edit::toggleNote (s, 1, 0, 2, false);   // channel 2 adds D at harmony 1
    CHECK (s.cell[1][0].scale == ((1u << 0) | (1u << 2)) && s.cell[1][1].scale == (1u << 2), "one harmony only");
    edit::toggleNote (s, 1, 0, 2, false);
    CHECK (s.cell[1][0].scale == 1u, "and off again");
    edit::toggleNote (s, 1, 3, 9, true);    // all harmonies: A on (decided at harmony 4, which has F only)
    for (int h = 0; h < 8; ++h) CHECK ((heardMask (s.cell[1][h]) & (1u << 9)) != 0, "A on at every harmony (%d)", h);
    edit::toggleNote (s, 1, 5, 9, true);    // at harmony 6 (A is its root) -> off everywhere
    for (int h = 0; h < 8; ++h) CHECK ((heardMask (s.cell[1][h]) & (1u << 9)) == 0, "A off at every harmony (%d)", h);

    // root moves the scale; the keyboard edits the heard notes
    Slot r; r.cell[0][0].scale = 1u; edit::setRoot (r, 0, 0, 7, false);
    CHECK (heardMask (r.cell[0][0]) == (1u << 7), "root 7: C becomes G");
    edit::toggleNote (r, 0, 0, 9, false);
    CHECK (heardMask (r.cell[0][0]) == ((1u << 7) | (1u << 9)) && r.cell[0][0].scale == ((1u << 0) | (1u << 2)), "click heard A = stored D");

    // groups: joining copies the group's lowest channel; edits spread by Share
    for (int share = 0; share < 3; ++share)
    {
        Slot g = defaultSlot();
        edit::setShare (g, share);
        edit::setOctave (g, 3, 0, 2, false);
        edit::setGroup (g, 1, 0, kGroupA, false);
        edit::setGroup (g, 3, 0, kGroupA, false);        // joins channel 2: takes its scale (C), and more by Share
        CHECK (g.cell[3][0].scale == 1u, "share %d: the scale is copied on joining", share);
        CHECK (g.cell[3][0].octave == (share >= 1 ? -1 : 2), "share %d: octave copied only from Scales+Edit", share);
        CHECK (edit::grouped (g, 1, 3, 0) && ! edit::grouped (g, 1, 3, 1) && ! edit::grouped (g, 0, 1, 0), "grouped at harmony 1 only");
        edit::toggleNote (g, 3, 0, 4, false);
        CHECK (g.cell[1][0].scale == ((1u << 0) | (1u << 4)), "share %d: a note added on channel 4 is on channel 2 too", share);
        CHECK (g.cell[1][1].scale == (1u << 2), "share %d: other harmonies untouched", share);
        edit::setTrsp (g, 1, 0, kTrspPre, false);
        CHECK (g.cell[3][0].trsp == (share >= 1 ? kTrspPre : kTrspOff), "share %d: transpose mode spreads with Scales+Edit", share);
        edit::setMicro (g, 1, 0, 4, 20, false);
        CHECK (g.cell[3][0].micro[4] == (share >= 2 ? 20 : 0), "share %d: microtuning spreads with Everything", share);
        edit::setRoot (g, 3, 0, 3, false);
        CHECK (g.cell[1][0].root == 3, "share %d: root is part of the scale", share);
        edit::setGroup (g, 3, 0, kGroupNone, false);
        edit::toggleNote (g, 3, 0, 11, false);
        CHECK ((heardMask (g.cell[1][0]) & (1u << 11)) == 0, "share %d: after leaving, edits stay on channel 4", share);
    }
    // two groups at once
    Slot two = defaultSlot();
    edit::setGroup (two, 0, 2, kGroupA, false); edit::setGroup (two, 2, 2, kGroupA, false);
    edit::setGroup (two, 1, 2, kGroupB, false); edit::setGroup (two, 3, 2, kGroupB, false);
    edit::toggleNote (two, 3, 2, 1, false);
    CHECK ((heardMask (two.cell[1][2]) & 2u) && ! (heardMask (two.cell[0][2]) & 2u) && ! (heardMask (two.cell[2][2]) & 2u), "group B edit stays in B");
    // all harmonies with groups
    Slot ah = defaultSlot();
    edit::setGroup (ah, 2, 0, kGroupA, true); edit::setGroup (ah, 3, 0, kGroupA, true);
    for (int h = 0; h < 8; ++h) CHECK (ah.cell[3][h].scale == ah.cell[2][h].scale, "grouped at every harmony (%d)", h);
}

// ------------------------------------------------------------------------------------------------ 4. playing

static std::vector<std::pair<int,int>> sorted (std::vector<std::pair<int,int>> v) { std::sort (v.begin(), v.end()); return v; }

static void testDefaults()
{
    Rig r;
    auto o = r.block ({ on (1, 60) });
    CHECK (sorted (onsOf (o)) == sorted ({ { 1, 60 }, { 2, 48 }, { 3, 64 }, { 4, 55 } }), "first load: C3 gives C3 C2 E3 G2 on channels 1-4");
    CHECK (countMade (o) == 4 && o.size() == 4, "nothing else (%d messages)", (int) o.size());
    // harmony V by the knob: G1 B2 D3 and C3 stays
    r.set.harmony = 4;
    o = r.block ({});
    CHECK (sorted (onsOf (o)) == sorted ({ { 2, 43 }, { 3, 59 }, { 4, 62 } }), "harmony 5: G1 B2 D3 (melody C3 kept)");
    int offs = 0; for (auto& m : o) offs += (m.status & 0xF0) == 0x80;
    CHECK (offs == 3, "the three changed voices re-strike (%d offs)", offs);
    // C#3 quantizes to C3 in C major: nothing at all changes
    o = r.block ({ on (1, 61) });
    CHECK (o.empty(), "C#3 after C3: same notes, nothing sent (%d)", (int) o.size());
    o = r.block ({ off (1, 61) });
    CHECK (o.empty(), "back to C3: nothing");
    o = r.block ({ off (1, 60) });
    CHECK (onsOf (o).empty() && countMade (o) == 4, "release: four offs");
    CHECK (r.eng.soundingCount() == 0, "silent");
    // the harmonies of the default table from C3, typed in from theory (I ii iii IV V vi vii° I)
    const int expect[8][4] = { { 60, 48, 64, 55 }, { 60, 50, 65, 57 }, { 60, 52, 55, 59 }, { 60, 53, 57, 60 },
                               { 60, 43, 59, 62 }, { 60, 45, 60, 64 }, { 60, 47, 62, 65 }, { 60, 48, 64, 55 } };
    for (int h = 0; h < 8; ++h)
    {
        Rig q; q.set.harmony = h;
        auto ons = onsOf (q.block ({ on (1, 60) }));
        std::map<int,int> byCh; for (auto& p : ons) byCh[p.first] = p.second;
        for (int k = 0; k < 4; ++k) CHECK (byCh[k + 1] == expect[h][k], "harmony %d channel %d: %d, expected %d", h + 1, k + 1, byCh[k + 1], expect[h][k]);
    }
}

static void testTriggerAndLegato()
{
    Rig r;
    r.st.work.cell[0][0].trig = kTrigLegato; r.program();
    r.block ({ on (1, 60) }, 512);
    auto o = ofCh (r.block ({ on (1, 62) }, 512), 1);       // channel 1: C3 -> D3 legato
    CHECK (o.size() == 2 && (o[0].status & 0xF0) == 0x90 && o[0].d1 == 62 && (o[1].status & 0xF0) == 0x80 && o[1].d1 == 60,
           "legato: the new note starts before the old one ends");
    r.st.work.cell[0][0].trig = kTrigEvery; r.program();
    o = ofCh (r.block ({ on (1, 64, 100, 10) }, 512), 1);
    CHECK (o.size() == 2 && (o[0].status & 0xF0) == 0x80 && o[0].d1 == 62 && (o[1].status & 0xF0) == 0x90 && o[1].d1 == 64 && o[0].at == o[1].at,
           "every change: old note ends, then the new one, at the same sample");
    CHECK (o.size() == 2 && o[1].at == r.now - 512 + 10, "at the key's own sample");
}

static void testHolds()
{
    // Track & Hold on channel 1 (gate key C1 on channel 16)
    Rig r;
    r.st.work.cell[0][0].gate = kGateHold; r.program();
    auto o = r.block ({ on (1, 62) });
    CHECK (ofCh (o, 1).empty(), "T&H, gate low: channel 1 stays silent");
    o = r.block ({ on (16, 36) });
    CHECK (onlyOn (o, 1, 62), "gate high: channel 1 plays D3");
    r.block ({ off (16, 36) });
    o = r.block ({ on (1, 65) });
    bool ch1 = false; for (auto& p : onsOf (o)) ch1 |= p.first == 1;
    CHECK (! ch1, "gate low: a new key does not move channel 1");
    o = r.block ({ on (16, 36) });
    CHECK (onlyOn (o, 1, 65), "gate high again: it follows F3");
    r.block ({ off (16, 36) });
    o = r.block ({ off (1, 65), off (1, 62) });
    CHECK (! r.eng.isSounding (0, 65), "releasing the keys ends the held note even with the gate low");
    CHECK (r.eng.soundingCount() == 0, "all silent");

    // Sample & Hold
    Rig s;
    s.st.work.cell[0][0].gate = kGateHold; s.st.work.hold = kHoldSample; s.program();
    s.block ({ on (1, 60) });
    CHECK (! s.eng.isSounding (0, 60), "S&H: nothing before the first rising gate");
    o = s.block ({ on (16, 36, 100, 5), off (16, 36, 6) });
    CHECK (s.eng.isSounding (0, 60), "rising gate takes C3");
    o = s.block ({ on (1, 64) });
    CHECK (s.eng.isSounding (0, 60) && ! s.eng.isSounding (0, 64), "between gates the note holds");
    o = s.block ({ on (16, 36) });
    CHECK (s.eng.isSounding (0, 64) && ! s.eng.isSounding (0, 60), "next rising gate: E3");
    o = s.block ({ on (1, 67) });
    CHECK (s.eng.isSounding (0, 64), "a held gate does not track in S&H");

    // the gates belong to their channels (C1..D#1 = 1..4)
    Rig g;
    for (int k = 0; k < 4; ++k) g.st.work.cell[k][0].gate = kGateHold;
    g.program();
    g.block ({ on (1, 60) });
    CHECK (g.eng.soundingCount() == 0, "all four held back");
    g.block ({ on (16, 38) });   // gate 3
    CHECK (g.eng.soundingCount() == 1 && g.eng.isSounding (2, 64), "gate 3 lets channel 3 play");
    CHECK (g.eng.view().gate[2] && ! g.eng.view().gate[0], "the panel sees gate 3");
}

static void testTransposeAndHarmonyInputs()
{
    Rig r;
    for (int k = 0; k < 4; ++k) r.st.work.cell[k][0].trsp = kTrspPost;
    r.program();
    r.set.transpose = 2;
    auto o = r.block ({ on (1, 60) });
    CHECK (sorted (onsOf (o)) == sorted ({ { 1, 62 }, { 2, 50 }, { 3, 66 }, { 4, 57 } }), "Post +2: everything up a tone");
    o = r.block ({ on (16, 74) });                          // transpose key D4 = +2, plus the knob's +2
    CHECK (r.eng.view().transpose == 4 && r.eng.isSounding (0, 64), "keys add to the knob (+4)");
    r.block ({ off (16, 74) });
    CHECK (r.eng.view().transpose == 2 && r.eng.isSounding (0, 62), "released: back to the knob");
    // Pre: quantized after moving
    r.st.work.cell[0][0].trsp = kTrspPre; r.program();
    r.set.transpose = 1;
    r.block ({});
    CHECK (r.eng.isSounding (0, 60), "Pre +1: C3+1 = C#3 quantizes back to C3");
    // Octave mode
    r.st.work.cell[0][0].trsp = kTrspOct; r.program();
    r.set.transpose = 7;
    r.block ({});
    CHECK (r.eng.isSounding (0, 72), "Octave mode: +7 rounds to one octave");
    r.set.transpose = 5;
    r.block ({});
    CHECK (r.eng.isSounding (0, 60), "+5 rounds to none");
    // Transpose CC replaces the knob
    r.st.routing.transposeCC = 9; r.program();
    r.block ({ cc (3, 9, 127), cc (3, 41, 127) });
    CHECK (r.eng.view().transpose == 24, "Transpose CC at the top: +24");

    // harmony keys while held, then the knob again; Harmony CC
    Rig h;
    h.block ({ on (1, 60) });
    h.block ({ on (16, 52) });                               // E2 = harmony 5
    CHECK (h.eng.view().harmony == 4 && h.eng.view().harmonyFrom == 1 && h.eng.isSounding (1, 43), "harmony key 5 while held");
    h.block ({ off (16, 52) });
    CHECK (h.eng.view().harmony == 0 && h.eng.isSounding (1, 48), "released: the knob's harmony 1");
    h.st.routing.harmonyCC = 20; h.program();
    h.block ({ cc (16, 20, 64), cc (16, 52, 0) });
    CHECK (h.eng.view().harmony == 4 && h.eng.view().harmonyFrom == 2, "Harmony CC half way: harmony 5");
    h.block ({ on (16, 49) });
    CHECK (h.eng.view().harmony == 1, "a harmony key beats the CC");
}

static void testCcInput()
{
    Rig r;
    r.st.routing.source[0] = kSrcCC; r.st.routing.cc[0] = 20; r.program();
    auto o = r.block ({ cc (16, 20, 64), cc (16, 52, 0) });
    CHECK (! r.eng.isSounding (0, 0) && r.eng.soundingCount() == 0, "a CC channel is silent while Logic is stopped");
    CHECK (o.empty(), "and the CCs are used, not passed on");
    r.tr.playing = true; r.tr.havePpq = true;
    o = r.block ({});
    // 64*128 / 16383 of C1..C6 = 36 + 0.50003 * 60 = 66.002 -> nearest note of C major: G3 (67)
    CHECK (r.eng.isSounding (0, 67), "half way in C1..C6 gives G3 in C major");
    o = r.block ({ cc (16, 20, 127), cc (16, 52, 127) });
    CHECK (r.eng.isSounding (0, 96), "the top gives C6");
    o = r.block ({ cc (16, 20, 0), cc (16, 52, 0) });
    CHECK (r.eng.isSounding (0, 36) && onsOf (o).size() == 1, "the bottom gives C1, one note change");
    // the fine part alone moves it (14 bit)
    o = r.block ({ cc (16, 52, 127) });
    CHECK (r.eng.isSounding (0, 36), "0.008 semitone: same note, nothing new");
    // 7-bit senders (no fine part ever)
    Rig s; s.st.routing.source[1] = kSrcCC; s.st.routing.cc[1] = 7; s.program();
    s.tr.playing = true; s.tr.havePpq = true;
    s.block ({ cc (2, 7, 127) });
    CHECK (s.eng.isSounding (1, 96 - 12), "7-bit CC at the top: C6, an octave down on channel 2");
    // stop silences it
    s.tr.playing = false;
    s.block ({});
    CHECK (s.eng.soundingCount() == 0, "stop: silent");
}

static void testPassThrough()
{
    Rig r;
    r.st.routing.listen[0] = r.st.routing.listen[1] = r.st.routing.listen[2] = r.st.routing.listen[3] = 1;   // only MIDI channel 1
    r.program();
    auto o = r.block ({ on (5, 70), { 3, 0xE4, 0, 64, true }, cc (5, 1, 10, 4), cc (1, 74, 3, 5) });
    CHECK (o.size() == 4 && o[0].passed && o[1].passed && o[2].passed && o[3].passed && o[1].at == r.now - 256 + 3,
           "a note on another channel, pitch bend, mod wheel and other CCs pass on unchanged, in order and in place");
    // change the routing while the passed note is held: its release still passes
    r.st.routing.listen[0] = 0; r.program();
    o = r.block ({ off (5, 70) });
    CHECK (o.size() == 1 && o[0].passed, "the passed note's release passes even after the routing changed");
    // a system message passes
    std::vector<InEvent> sx { { 2, 0xF0, 0, 0, false } };
    o = r.block (sx);
    CHECK (o.size() == 1 && o[0].passed, "system messages pass");
    // control channel notes never sound or pass
    o = r.block ({ on (16, 30), off (16, 30) });
    CHECK (o.empty(), "unused control keys are swallowed");
    // control channel off: channel 16 is an ordinary channel
    Rig c; c.st.routing.control = 0; c.program();
    o = c.block ({ on (16, 36) });
    CHECK (onsOf (o).size() == 4, "control channel Off: C1 on channel 16 is played");
}

static void testTransport()
{
    // stop
    Rig r; r.tr.playing = true; r.tr.havePpq = true;
    r.block ({ on (1, 60) });
    r.tr.playing = false;
    auto o = r.block ({});
    CHECK (countMade (o) == 4 && r.eng.soundingCount() == 0, "stop: all four end at once");
    o = r.block ({ off (1, 60) });
    CHECK (o.empty(), "the key's later release is swallowed");
    // keys while stopped play
    o = r.block ({ on (1, 62) });
    CHECK (onsOf (o).size() == 4, "keys still play while stopped");
    r.block ({ off (1, 62) });
    // jump while playing
    Rig j; j.tr.playing = true; j.tr.havePpq = true;
    j.block ({ on (1, 60) }); j.block ({});
    j.tr.ppq = 64.0;
    o = j.block ({});
    CHECK (j.eng.soundingCount() == 0, "a jump ends everything");
    // tempo changes are not jumps
    Rig t; t.tr.playing = true; t.tr.havePpq = true;
    t.block ({ on (1, 60) });
    for (int i = 0; i < 50; ++i) { t.tr.bpm = 60.0 + i * 4.0; t.block ({}, 512); }
    CHECK (t.eng.soundingCount() == 4, "tempo changing every block: no false jump");
    // cycle: back to the start
    t.tr.ppq = 0.0;
    t.block ({});
    CHECK (t.eng.soundingCount() == 0, "cycle jump: silent");
    // reset
    Rig s; s.block ({ on (1, 60) }); s.eng.requestReset();
    s.block ({});
    CHECK (s.eng.soundingCount() == 0, "Logic resetting the plugin: silent");
    // All Notes Off
    Rig a; a.block ({ on (1, 60) });
    o = a.block ({ cc (3, 123, 0, 7) });
    CHECK (a.eng.soundingCount() == 0 && o.back().passed, "All Notes Off: silent, and passed on");
    // bypass
    Rig b; b.block ({ on (1, 60) });
    o = b.block ({ on (1, 64) }, 64, true);
    CHECK (b.eng.soundingCount() == 0 && o.back().passed && o.back().d1 == 64, "bypass: our notes end, the key passes");
    o = b.block ({ off (1, 64) });
    CHECK (o.size() == 1 && o[0].passed, "after bypass the passed key's release passes");
    o = b.block ({ off (1, 60) });
    CHECK (o.empty(), "the cut key's release is swallowed");
    // channel On / Off and the output channel, while sounding
    Rig c; c.block ({ on (1, 60) });
    c.set.on[2] = false; o = c.block ({});
    CHECK (! c.eng.isSounding (2, 64) && countMade (o) == 1, "Channel 3 Off ends its note");
    c.set.on[2] = true; c.block ({});
    CHECK (c.eng.isSounding (2, 64), "and On plays it again");
    c.st.routing.out[2] = 9; c.program(); o = c.block ({});
    CHECK (c.eng.isSounding (8, 64) && ! c.eng.isSounding (2, 64), "a new MIDI channel: off on the old, on on the new");
}

// A 1-bar cycle at 120 BPM, a whole-bar C3 sent again on every pass, the cycle going round inside a block. The note
// must sound from the cycle's start (or its own early sample) to its note-off on every pass, at the same samples for
// every block size.
static void testCycle()
{
    const long long bar = 96000;                       // 4 quarter notes at 120 BPM, 48 kHz
    struct Case { const char* name; long long onAt, offAt; };          // positions in the bar; negative = before its end
    const Case cases[] = {
        { "note-off one sample before the end",       0,    bar - 1 },
        { "note-off at the end itself",               0,    0 },
        { "note-on one sample before the cycle turns", -1,  bar - 10 },
        { "note-on 2 ms before the cycle turns",      -96,  bar - 200 },
    };
    const int sizes[] = { 1, 64, 441, 512, 1000, 4096 };
    const long long starts[] = { 0, 12345 };           // where in the bar Play is pressed
    const int passes = 6;
    for (const auto& cs : cases)
        for (long long start : starts)
            for (int size : sizes)
            {
                Rig r;
                r.tr.playing = true; r.tr.havePpq = true; r.tr.bpm = 120.0;
                r.tr.looping = true; r.tr.loopStart = 16.0; r.tr.loopEnd = 20.0;
                const long long onPos = (cs.onAt + bar) % bar, offPos = cs.offAt % bar, total = passes * bar;
                while (r.now < total)
                {
                    std::vector<InEvent> ev;
                    for (int i = 0; i < size; ++i)
                    {
                        const long long g = r.now + i, pos = (start + g) % bar;
                        if (pos == offPos && g > 0) ev.push_back (off (1, 60, i));
                        if (pos == onPos) ev.push_back (on (1, 60, 100, i));
                    }
                    r.tr.ppq = 16.0 + 4.0 * (double) ((start + r.now) % bar) / (double) bar;   // as Logic reports it
                    r.block (ev, size);
                }
                // what should have come out of channel 1: (sample, 1 = note-on, 0 = note-off)
                std::vector<std::pair<long long, int>> want, got;
                bool sounding = false;
                for (long long g = 0; g < total; ++g)
                {
                    const long long pos = (start + g) % bar;
                    if (pos == offPos && sounding) { want.push_back ({ g, 0 }); sounding = false; }
                    if (pos == onPos) { want.push_back ({ g, 1 }); sounding = true; }
                }
                for (auto& m : r.all)
                    if (! m.passed && (m.status & 15) == 0 && m.at < total) got.push_back ({ m.at, (m.status & 0xF0) == 0x90 ? 1 : 0 });
                CHECK (want.size() >= 2 * (passes - 2), "%s: enough passes (%d)", cs.name, (int) want.size() / 2);
                CHECK (got == want, "cycle, %s, start %lld, block %d: %d messages, expected %d (first at %lld)", cs.name, start,
                       size, (int) got.size(), (int) want.size(), got.empty() ? -1LL : got[0].first);
                Instrument inst; inst.feed (r.all);
                r.tr.playing = false;
                inst.feed (r.block ({}));
                CHECK (inst.sounding() == 0 && inst.strayOffs == 0, "cycle, %s, block %d: stop leaves nothing", cs.name, size);
            }
    // A host that reports the new position as the cycle's start itself, not the start plus what is over.
    {
        Rig r; r.tr.playing = true; r.tr.havePpq = true; r.tr.looping = true; r.tr.loopStart = 0.0; r.tr.loopEnd = 4.0;
        r.tr.ppq = 4.0 - 1000.0 / 24000.0;
        r.block ({ on (1, 60, 100, 1000) }, 4096);
        r.tr.ppq = 0.0;
        r.block ({}, 4096);
        CHECK (r.eng.soundingCount() == 4, "the cycle's start reported after a turn is no jump (%d)", r.eng.soundingCount());
        r.tr.ppq = 64.0;
        r.block ({}, 4096);
        CHECK (r.eng.soundingCount() == 0, "a real jump after that still ends everything");
    }
    // Random cycles, tempos, block sizes, keys and bypasses: nothing left sounding, no stray note-offs.
    std::mt19937 rng (21);
    Rig r; r.tr.playing = true; r.tr.havePpq = true;
    Instrument inst;                                   // the plugin's own notes (keys passed on in bypass not counted)
    auto feedMade = [&inst] (const std::vector<Msg>& v) { std::vector<Msg> made; for (auto& m : v) if (! m.passed) made.push_back (m); inst.feed (made); };
    std::vector<int> held;
    double song = 0.0;
    for (int b = 0; b < 200000; ++b)
    {
        if (rng() % 200 == 0) { r.tr.looping = rng() % 4 != 0; r.tr.loopStart = (double) (rng() % 8); r.tr.loopEnd = r.tr.loopStart + 0.02 + (double) (rng() % 400) / 100.0; }
        if (rng() % 100 == 0) r.tr.bpm = 40.0 + (double) (rng() % 200);
        const int n = (int) (rng() % 5 == 0 ? rng() % 8 : rng() % 1024);
        std::vector<InEvent> ev;
        if (n > 0 && rng() % 3 == 0)
        {
            const int at = (int) (rng() % (unsigned) n), key = 48 + (int) (rng() % 24);
            if (rng() % 2) { ev.push_back (on (1, key, 100, at)); held.push_back (key); }
            else if (! held.empty()) { ev.push_back (off (1, held.back(), at)); held.pop_back(); }
        }
        r.tr.ppq = song;
        feedMade (r.block (ev, n, rng() % 500 == 0));
        const double next = song + (double) n / r.sr * r.tr.bpm / 60.0;
        song = (r.tr.looping && song < r.tr.loopEnd && next >= r.tr.loopEnd) ? r.tr.loopStart + (next - r.tr.loopEnd) : next;
        r.all.clear();
    }
    r.tr.playing = false;
    feedMade (r.block ({}));
    CHECK (inst.sounding() == 0 && r.eng.soundingCount() == 0 && inst.strayOffs == 0,
           "cycle fuzz: %d left sounding, %d stray note-offs", inst.sounding(), inst.strayOffs);
    std::printf ("cycle: 1-bar cycle at 6 block sizes sample for sample, and 200000 random blocks with the cycle on\n");
}

static void testSharedNotes()
{
    Rig r;
    for (int k = 0; k < 4; ++k) { r.st.routing.out[k] = 1; r.st.work.cell[k][0].scale = 1u; r.st.work.cell[k][0].octave = 0; }
    r.program();
    auto o = r.block ({ on (1, 60) });
    CHECK (onsOf (o).size() == 1, "four channels on the same pitch and MIDI channel: one note-on");
    r.st.work.cell[0][0].octave = 1; r.program();
    o = r.block ({});
    CHECK (onsOf (o).size() == 1 && countMade (o) == 1 && r.eng.isSounding (0, 60), "one moves away: the shared note keeps sounding");
    o = r.block ({ off (1, 60) });
    CHECK (countMade (o) == 2 && r.eng.soundingCount() == 0, "release: exactly one off per sounding note");
}

static void testLimiter()
{
    Rig r;
    const int lim = r.eng.limitSamples();
    CHECK (lim == 96, "2 ms at 48 kHz = 96 samples");
    r.block ({ on (1, 60, 100, 0) }, 512);
    auto o = r.block ({ on (1, 62, 100, 0), on (1, 64, 100, 10) }, 512);   // inside 2 ms of the first note? no: 512 later
    CHECK (r.eng.isSounding (0, 64), "outside 2 ms: E3 at once");
    Rig q;
    o = q.block ({ on (1, 60, 100, 0), on (1, 62, 100, 10) }, 256);
    long long dAt = -1; for (auto& m : o) if ((m.status & 0xF0) == 0x90 && m.d1 == 62 && (m.status & 15) == 0) dAt = m.at;
    CHECK (dAt == 96, "D3 inside 2 ms of C3: played when the 2 ms are over (%lld)", dAt);
    Rig w;   // the wait crosses into the next block
    w.block ({ on (1, 60, 100, 60) }, 64);
    o = w.block ({ on (1, 62, 100, 0) }, 64);
    o = w.block ({}, 64);
    long long at2 = -1; for (auto& m : w.all) if ((m.status & 0xF0) == 0x90 && m.d1 == 62 && (m.status & 15) == 0) at2 = m.at;
    CHECK (at2 == 60 + 96, "a wait across blocks lands on the exact sample (%lld)", at2);
    Rig x;   // released while waiting: nothing
    x.block ({ on (1, 60, 100, 0), on (1, 62, 100, 5), off (1, 62, 20), off (1, 60, 30) }, 256);
    CHECK (x.eng.soundingCount() == 0, "released before its turn: nothing left");
}

// ------------------------------------------------------------------------------------------------ 5. block sizes, rates, fuzz

struct Script { long long at; InEvent e; int kind; int value; };   // kind 0 MIDI, 1 harmony knob, 2 transpose knob, 3 edit

static std::vector<Script> makeScript (unsigned seed, long long length, double sr)
{
    std::mt19937 rng (seed);
    std::vector<Script> s;
    long long t = 0;
    std::vector<int> held;
    while (t < length)
    {
        t += (long long) (rng() % (unsigned) (sr * 0.02)) + 3;
        const int r = (int) (rng() % 20);
        Script x { t, {}, 0, 0 };
        if (r < 8)       { const int n = 40 + (int) (rng() % 40); x.e = on (1 + (int) (rng() % 2), n, 1 + (int) (rng() % 127)); held.push_back (n); }
        else if (r < 14 && ! held.empty()) { const size_t i = rng() % held.size(); x.e = off (1, held[i]); InEvent e2 = off (2, held[i]); s.push_back ({ t, e2, 0, 0 }); held.erase (held.begin() + (long) i); }
        else if (r < 15) x.e = on (16, 36 + (int) (rng() % 4));
        else if (r < 16) x.e = off (16, 36 + (int) (rng() % 4));
        else if (r < 17) x.e = (rng() % 2) ? on (16, 48 + (int) (rng() % 8)) : off (16, 48 + (int) (rng() % 8));
        else if (r < 18) { x.kind = 1; x.value = (int) (rng() % 8); }
        else if (r < 19) { x.kind = 2; x.value = (int) (rng() % 49) - 24; }
        else x.e = (rng() % 2) ? on (16, 60 + (int) (rng() % 25)) : off (16, 60 + (int) (rng() % 25));
        s.push_back (x);
    }
    return s;
}

// Plays a script (times in samples at rate sr) at a block size; returns made messages (absolute sample, status, d1).
static std::vector<std::tuple<long long,int,int>> play (const std::vector<Script>& s, int blockSize, double sr, const State& st)
{
    Rig r (sr);
    r.st = st; r.program();
    size_t i = 0;
    const long long end = s.empty() ? 0 : s.back().at + 4000;
    while (r.now < end)
    {
        std::vector<InEvent> ev;
        // knob changes take effect at the start of the block they fall in (as automation does in Logic)
        while (i < s.size() && s[i].at < r.now + blockSize)
        {
            if (s[i].kind == 0) { InEvent e = s[i].e; e.offset = (int) (s[i].at - r.now); ev.push_back (e); }
            ++i;
        }
        r.block (ev, blockSize);
    }
    std::vector<std::tuple<long long,int,int>> out;
    for (auto& m : r.all) if (! m.passed) out.push_back ({ m.at, m.status, m.d1 });
    return out;
}

static void testBlockSizesAndRates()
{
    State st = defaultState();
    st.work.cell[0][0].gate = kGateHold; st.work.cell[1][0].trsp = kTrspPre; st.work.cell[2][0].trsp = kTrspPost;
    st.work.cell[3][0].trig = kTrigLegato; st.work.cell[2][3].gate = kGateHold; st.work.hold = kHoldTrack;
    for (int h = 0; h < 8; ++h) st.work.cell[1][h].trsp = kTrspOct;
    st.routing.listen[1] = 2;
    const auto script = makeScript (99, 48000 * 6, 48000.0);
    const auto ref = play (script, 1, 48000.0, st);
    CHECK (ref.size() > 200, "the script makes notes (%d)", (int) ref.size());
    for (int bs : { 2, 3, 7, 16, 64, 100, 128, 256, 441, 512, 1024, 2048, 4096, 8192 })
    {
        const auto v = play (script, bs, 48000.0, st);
        CHECK (v == ref, "block size %d gives the same notes at the same samples as block size 1 (%d vs %d)", bs, (int) v.size(), (int) ref.size());
    }
    // sample rates: the same musical events at 44.1, 48, 88.2, 96 kHz give the same notes at the same times (to a sample)
    std::vector<std::tuple<double,int,int>> ref2;
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        auto sc = script;
        for (auto& x : sc) x.at = (long long) std::llround ((double) x.at * sr / 48000.0);
        const auto v = play (sc, 512, sr, st);
        std::vector<std::tuple<double,int,int>> secs;
        for (auto& [at, s, d] : v) secs.push_back ({ (double) at / sr, s, d });
        if (ref2.empty()) { ref2 = secs; continue; }
        bool same = secs.size() == ref2.size();
        for (size_t k = 0; same && k < secs.size(); ++k)
            same = std::get<1> (secs[k]) == std::get<1> (ref2[k]) && std::get<2> (secs[k]) == std::get<2> (ref2[k])
                && std::fabs (std::get<0> (secs[k]) - std::get<0> (ref2[k])) < 1.0 / 44100.0 + 1e-6;
        CHECK (same, "%.1f kHz: the same notes at the same times as 44.1 kHz", sr / 1000.0);
    }
}

static void fuzz (unsigned seed, long blocks)
{
    std::mt19937 rng (seed);
    Rig r;
    Instrument inst;
    std::vector<std::pair<int,int>> held;
    long events = 0;
    for (long b = 0; b < blocks; ++b)
    {
        const int n = (int) (rng() % 6 == 0 ? rng() % 3 : 1 + rng() % 1024);
        std::vector<InEvent> ev;
        const int ne = (int) (rng() % 6);
        std::vector<int> times;   // in time order, so a key's release never comes before its press
        for (int e = 0; e < ne; ++e) times.push_back (n > 0 ? (int) (rng() % (unsigned) n) : 0);
        std::sort (times.begin(), times.end());
        for (int e = 0; e < ne; ++e)
        {
            const int at = times[(size_t) e];
            const int r2 = (int) (rng() % 30);
            if (r2 < 10) { const int ch = 1 + (int) (rng() % 3), nt = 30 + (int) (rng() % 70); ev.push_back (on (ch, nt, 1 + (int) (rng() % 127), at)); held.push_back ({ ch, nt }); }
            else if (r2 < 18 && ! held.empty()) { const size_t i = rng() % held.size(); ev.push_back (off (held[i].first, held[i].second, at)); held.erase (held.begin() + (long) i); }
            else if (r2 < 21) { const int nt = 36 + (int) (rng() % 50); ev.push_back (on (16, nt, 100, at)); held.push_back ({ 16, nt }); }
            else if (r2 < 23) ev.push_back (cc (1 + (int) (rng() % 16), (int) (rng() % 64), (int) (rng() % 128), at));
            else if (r2 < 24) ev.push_back (cc (1, 123, 0, at));
            else if (r2 < 25) ev.push_back (on (1 + (int) (rng() % 3), 30 + (int) (rng() % 70), 0, at));   // velocity 0
            else ev.push_back ({ at, (uint8_t) (0xE0 | (rng() % 16)), 0, 64, true });
            ++events;
        }
        std::sort (ev.begin(), ev.end(), [] (const InEvent& a, const InEvent& c) { return a.offset < c.offset; });
        // things that change between blocks
        const int c = (int) (rng() % 40);
        if (c == 0) r.tr.playing = ! r.tr.playing, r.tr.havePpq = true;
        else if (c == 1) r.tr.ppq = (rng() % 100);
        else if (c == 2) r.tr.bpm = 40 + rng() % 200;
        else if (c == 3) r.eng.requestReset();
        else if (c == 4) r.set.harmony = (int) (rng() % 8);
        else if (c == 5) r.set.transpose = (int) (rng() % 49) - 24;
        else if (c == 6) r.set.on[rng() % 4] = rng() % 2;
        else if (c < 12)
        {   // an edit from the panel
            auto& cell = r.st.work.cell[rng() % 4][rng() % 8];
            switch (rng() % 7)
            {
                case 0: cell.scale = (uint16_t) (rng() % 4096); break;
                case 1: cell.octave = (int8_t) ((int) (rng() % 7) - 3); break;
                case 2: cell.root = (int8_t) (rng() % 12); break;
                case 3: cell.trsp = (uint8_t) (rng() % 4); break;
                case 4: cell.gate = (uint8_t) (rng() % 2); break;
                case 5: cell.trig = (uint8_t) (rng() % 2); break;
                default: r.st.work.hold = (uint8_t) (rng() % 2); break;
            }
            r.program();
        }
        else if (c < 15)
        {   // routing
            const int k = (int) (rng() % 4);
            switch (rng() % 5)
            {
                case 0: r.st.routing.source[k] = (uint8_t) (rng() % 3); break;
                case 1: r.st.routing.listen[k] = (uint8_t) (rng() % 4); break;
                case 2: r.st.routing.out[k] = (uint8_t) (1 + rng() % 16); break;
                case 3: r.st.routing.control = (uint8_t) (rng() % 2 ? 16 : rng() % 17); break;
                default: r.st.routing.cc[k] = (uint8_t) (rng() % 32); break;
            }
            r.program();
        }
        const bool bypass = rng() % 25 == 0;
        auto o = r.block (ev, n, bypass);
        inst.feed (o);
        // what the engine thinks is sounding must be what the instrument has from the engine
    }
    // finish: release every key, stop, and everything must be silent
    std::vector<InEvent> ev;
    for (auto& h : held) ev.push_back (off (h.first, h.second));
    inst.feed (r.block (ev));
    r.tr.playing = false;
    inst.feed (r.block ({}));
    // control keys still held keep nothing sounding by themselves; all notes off ends everything that could be left
    CHECK (r.eng.soundingCount() == 0, "fuzz %u: the engine has nothing sounding at the end (%d)", seed, r.eng.soundingCount());
    CHECK (inst.sounding() == 0, "fuzz %u: the instrument has nothing sounding at the end (%d)", seed, inst.sounding());
    std::printf ("stuck-note fuzz (seed %u): %ld blocks, %ld random events, nothing left sounding, %d stray note-offs passed on\n",
                 seed, blocks, events, inst.strayOffs);
}

// Every note the engine itself makes: each on matched by exactly one off, never an off for a note it did not start.
static void testEngineBalance()
{
    std::mt19937 rng (31);
    Rig r;
    int cnt[16][128] {};
    bool bad = false;
    std::vector<std::pair<int,int>> held;
    for (int b = 0; b < 60000; ++b)
    {
        std::vector<InEvent> ev;
        for (int e = 0; e < 3; ++e)
        {
            if (rng() % 2) { int nt = 40 + (int) (rng() % 40); ev.push_back (on (1, nt, 90, e)); held.push_back ({ 1, nt }); }
            else if (! held.empty()) { auto h = held.back(); held.pop_back(); ev.push_back (off (h.first, h.second, e)); }
        }
        if (rng() % 50 == 0) { r.st.work.cell[rng() % 4][rng() % 8].scale = (uint16_t) (rng() % 4096); r.program(); }
        if (rng() % 70 == 0) { r.st.routing.out[rng() % 4] = (uint8_t) (1 + rng() % 3); r.program(); }
        if (rng() % 40 == 0) r.set.harmony = (int) (rng() % 8);
        if (rng() % 300 == 0) { r.tr.playing = ! r.tr.playing; r.tr.havePpq = true; }
        auto o = r.block (ev, 1 + (int) (rng() % 300), rng() % 200 == 0);
        for (auto& m : o)
        {
            if (m.passed) continue;
            const int t = m.status & 0xF0, ch = m.status & 15;
            if (t == 0x90) { if (cnt[ch][m.d1]++ != 0) bad = true; }
            else if (t == 0x80) { if (cnt[ch][m.d1]-- != 1) bad = true; }
        }
    }
    r.eng.requestReset();
    for (auto& m : r.block ({}))
        if (! m.passed && (m.status & 0xF0) == 0x80) --cnt[m.status & 15][m.d1];
    int left = 0; for (auto& row : cnt) for (int c : row) left += c;
    CHECK (! bad, "engine notes: never two ons without an off between, never an off without an on");
    CHECK (left == 0, "engine notes: all matched after a reset (%d left)", left);
}

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    testQuantizer();
    testState();
    testEdit();
    testDefaults();
    testTriggerAndLegato();
    testHolds();
    testTransposeAndHarmonyInputs();
    testCcInput();
    testPassThrough();
    testTransport();
    testCycle();
    testSharedNotes();
    testLimiter();
    testBlockSizesAndRates();
    testEngineBalance();
    fuzz (1, 300000);
    fuzz (2, 300000);
    fuzz (3, 300000);
    std::printf ("engine tests: %ld checks, %ld failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
