#include "vates/Engine.h"
#include "vates/Edit.h"

#include <cmath>
#include <climits>
#include <cstring>

namespace vates
{
namespace
{
    int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
    int fold (int p)
    {
        while (p < 0) p += 12;
        while (p > 127) p -= 12;
        return p;
    }
    constexpr int64_t kNoLine = INT64_MIN;
    uint64_t mix (uint64_t x)                                       // splitmix64
    {
        x += 0x9E3779B97F4A7C15ull;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }
    int octaveOf (int transpose) { return transpose >= 0 ? (transpose + 6) / 12 : -((-transpose + 5) / 12); }   // half goes up
    int ccRaw (int msb, int lsb, bool lsbSeen)
    {
        return lsbSeen ? msb * 128 + lsb : (msb * 16383 + 63) / 127;   // 7-bit senders: spread over the whole range
    }
}

// ------------------------------------------------------------------------------------------------ maths

int quantize (const Cell& c, double x)
{
    const uint16_t m = heardMask (c);
    if (m == 0) return kNoNote;
    const int base = (int) std::floor (x);
    int best = kNoNote; double bestD = 1e9;
    for (int n = base - 12; n <= base + 13; ++n)
    {
        if ((m & (1u << mod12 (n))) == 0) continue;
        const double d = std::fabs ((double) n - x);
        if (d < bestD - 1e-9) { bestD = d; best = n; }      // ascending: on a tie the lower note stays
    }
    return best;
}

int channelNote (const Cell& c, double x, int transpose)
{
    if (c.trsp == kTrspPre) x += transpose;
    int q = quantize (c, x);
    if (q == kNoNote) return -1;
    if (c.trsp == kTrspPost) q += transpose;
    else if (c.trsp == kTrspOct)
    {
        q += 12 * octaveOf (transpose);
    }
    q += 12 * c.octave;
    return fold (q);
}

// ------------------------------------------------------------------------------------------------ engine

namespace
{
    // channelNote, also giving the pitch class of the scale note it used (for the microtuning), -1 if none.
    int noteAndPc (const Cell& c, double x, int transpose, int& pc)
    {
        pc = -1;
        if (c.trsp == kTrspPre) x += transpose;
        int q = quantize (c, x);
        if (q == kNoNote) return -1;
        pc = mod12 (q);
        if (c.trsp == kTrspPost) q += transpose;
        else if (c.trsp == kTrspOct) q += 12 * octaveOf (transpose);
        q += 12 * c.octave;
        return fold (q);
    }
}

Engine::Engine()
{
    std::memset (passThru_, 0, sizeof (passThru_));
    std::memset (count_, 0, sizeof (count_));
    for (int m = 0; m < 16; ++m) { lastBend_[m] = 8192; bent_[m] = false; bendOwner_[m] = -1; }
    for (auto& l : lineAt_) l = kNoLine;
    slot_ = defaultSlot();
}

void Engine::prepare (double sampleRate)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    limit_ = (int) std::lround (sampleRate_ * 0.002);
    if (limit_ < 1) limit_ = 1;
    // passThru_ is kept: notes that went past the plugin may still be sounding, and their releases must still pass.
    // lastBend_ / bent_ are kept too: a bend that was sent can still be put back.
    std::memset (count_, 0, sizeof (count_));
    for (auto& c : ch_) c = Chan();
    for (auto& i : in_) i = Input();
    for (auto& i : midi_) i = Input();
    for (auto& m : bendOwner_) m = -1;
    harmonyCc_ = transposeCc_ = CcIn();
    resetInputs();
    stamp_ = 0;
    now_ = 0;
    playing_ = wasPlaying_ = wasBypassed_ = pendingReset_ = haveExpected_ = justWrapped_ = turnDone_ = false;
    view_ = View();
}

void Engine::setProgram (const Slot& work, const Routing& r)
{
    // A changed input or control channel forgets the keys held through it (their releases may no longer reach it).
    for (int k = 0; k < kChannels; ++k)
        if (r.source[k] != routing_.source[k] || r.listen[k] != routing_.listen[k])
        {
            in_[k].n = 0;
            if (r.source[k] != routing_.source[k] || r.cc[k] != routing_.cc[k]) in_[k].seen = in_[k].lsbSeen = false;
        }
    for (int k = 0; k < kChannels; ++k)
        if (r.cc[k] != routing_.cc[k]) in_[k].seen = in_[k].lsbSeen = false;
    if (r.control != routing_.control)
    {
        nHarm_ = nTrsp_ = 0;
        for (auto& c : ch_) c.gate = c.rise = false;
    }
    // A changed MIDI mode or interaction forgets that channel's MIDI keys, shift register and arpeggiator.
    for (int k = 0; k < kChannels; ++k)
    {
        if (work.midiMode[k] != slot_.midiMode[k] || work.interaction[k] != slot_.interaction[k])
        {
            midi_[k].n = 0; scaleKeys_[k][0] = scaleKeys_[k][1] = 0; scaleH_[k] = -1;
            reg_[k] = Reg(); arp_[k] = Arp();
        }
        if (work.arp[k] != slot_.arp[k]) arp_[k] = Arp();
    }
    if (r.harmonyCC != routing_.harmonyCC) harmonyCc_ = CcIn();
    if (r.transposeCC != routing_.transposeCC) transposeCc_ = CcIn();
    slot_ = work;
    for (int k = 0; k < kChannels; ++k)           // scales set by MIDI that the plugin has not taken yet
        for (int h = 0; h < kHarmonies; ++h)
            if (scaleDirty_ & (1u << (k * kHarmonies + h))) slot_.cell[k][h].scale = scaleEdit_[k][h];
    routing_ = r;
}

void Engine::takeScaleEdits (Slot& w)
{
    for (int k = 0; k < kChannels; ++k)
        for (int h = 0; h < kHarmonies; ++h)
            if (scaleDirty_ & (1u << (k * kHarmonies + h))) w.cell[k][h].scale = scaleEdit_[k][h];
    scaleDirty_ = 0;
}

bool Engine::listens (int k, int midiCh) const
{
    if (routing_.control != 0 && routing_.control == midiCh + 1) return false;
    return routing_.listen[k] == 0 || routing_.listen[k] == midiCh + 1;
}

bool Engine::listenedByAny (int midiCh) const
{
    for (int k = 0; k < kChannels; ++k)
        if (routing_.source[k] == kSrcNotes && ! midiNotes (k) && listens (k, midiCh)) return true;
    return false;
}

int Engine::midiOwner (int midiCh, bool isControl) const
{
    if (isControl || midiCh < 0 || midiCh >= kChannels) return -1;
    return slot_.midiMode[midiCh] != kMidiOff ? midiCh : -1;
}

int Engine::soundingCount() const
{
    int n = 0;
    for (auto& row : count_) for (auto c : row) n += c > 0 ? 1 : 0;
    return n;
}

void Engine::resetInputs()
{
    for (auto& i : in_) { i.n = 0; i.ons = 0; }
    for (auto& i : midi_) { i.n = 0; i.ons = 0; }
    for (auto& c : ch_) { c.gate = c.rise = false; c.valid = false; c.pending = false; c.heldSrc = c.heldKey = -1; }
    nHarm_ = nTrsp_ = 0;
    for (int k = 0; k < kChannels; ++k)
    {
        reg_[k] = Reg(); regClocks_[k] = 0; arp_[k] = Arp();
        scaleKeys_[k][0] = scaleKeys_[k][1] = 0; scaleH_[k] = -1;
    }
}

int Engine::bendValue (int cents) const
{
    const int range = kBendRanges[routing_.bendRange];
    if (range <= 0 || cents == 0) return 8192;
    return clampi (8192 + (int) std::lround (cents * 8192.0 / (100.0 * range)), 0, 16383);
}

void Engine::sendBend (int m, int v, int t, Sink& out)
{
    if (v == lastBend_[m] || (! bent_[m] && v == 8192)) return;   // nothing is sent to a channel never bent
    out.send (t, 0xE0 | m, v & 127, v >> 7);
    lastBend_[m] = v;
    bent_[m] = v != 8192 || bent_[m];
}

void Engine::recentre (int m, int t, Sink& out)
{
    if (! bent_[m]) return;
    if (lastBend_[m] != 8192) out.send (t, 0xE0 | m, 0, 64);
    lastBend_[m] = 8192; bent_[m] = false; bendOwner_[m] = -1;
}

void Engine::noteOut (int k, int pitch, int midiCh, int vel, int cents, int t, Sink& out)
{
    if (kBendRanges[routing_.bendRange] > 0)       // the bend first, so the note starts in tune
    {
        const int v = bendValue (cents);
        // A tuned note sends its bend every time, even if unchanged: an instrument whose settings were changed
        // (or that was reset) since the last one has forgotten it.
        if (v != 8192) lastBend_[midiCh] = -1;
        sendBend (midiCh, v, t, out);
        bendOwner_[midiCh] = k;
    }
    if (count_[midiCh][pitch]++ == 0) out.send (t, 0x90 | midiCh, pitch, clampi (vel, 1, 127));
    ch_[k].outPitch = pitch; ch_[k].outCh = midiCh;
}

void Engine::noteEnd (int k, int t, Sink& out)
{
    auto& c = ch_[k];
    if (c.outPitch < 0) return;
    auto& n = count_[c.outCh][c.outPitch];
    if (n > 0 && --n == 0) out.send (t, 0x80 | c.outCh, c.outPitch, 0);
    c.outPitch = -1;
}

void Engine::allOff (int t, Sink& out)
{
    for (int k = 0; k < kChannels; ++k) { noteEnd (k, t, out); ch_[k].pending = false; }
    for (int m = 0; m < 16; ++m) recentre (m, t, out);
}

void Engine::controlKey (int note, bool down)
{
    auto list = [] (uint8_t* keys, int& n, int cap, int key, bool add) {
        for (int i = 0; i < n; ++i)
            if (keys[i] == key) { for (int j = i; j < n - 1; ++j) keys[j] = keys[j + 1]; --n; break; }
        if (add && n < cap) keys[n++] = (uint8_t) key;
    };
    if (note >= 36 && note <= 39)
    {
        auto& c = ch_[note - 36];
        if (down && ! c.gate) c.rise = true;
        c.gate = down;
    }
    else if (note >= 48 && note <= 55) list (harmKeys_, nHarm_, 8, note, down);
    else if (note >= 60 && note <= 84) list (trspKeys_, nTrsp_, 25, note, down);
}

int Engine::playingHarmony (int& from) const
{
    if (nHarm_ > 0) { from = 1; return harmKeys_[nHarm_ - 1] - 48; }
    if (routing_.harmonyCC >= 0 && harmonyCc_.seen)
    {
        from = 2;
        return clampi (ccRaw (harmonyCc_.msb, harmonyCc_.lsb, harmonyCc_.lsbSeen) * 8 / 16384, 0, 7);
    }
    from = 0;
    return clampi (settings_.harmony, 0, kHarmonies - 1);
}

int Engine::transposeAmount() const
{
    int base = settings_.transpose;
    if (routing_.transposeCC >= 0 && transposeCc_.seen)
        base = (int) std::lround (-24.0 + 48.0 * ccRaw (transposeCc_.msb, transposeCc_.lsb, transposeCc_.lsbSeen) / 16383.0);
    return base + (nTrsp_ > 0 ? trspKeys_[nTrsp_ - 1] - 72 : 0);
}

// Shift register in the MIDI-to-note modes: each note-on moves the channel's previous note on to the next channel.
void Engine::pushReg (int k, double value, int vel)
{
    const Reg old = reg_[k];
    reg_[k] = { true, value, vel };
    ++regClocks_[k];
    if (k + 1 < kChannels && midiNotes (k + 1) && slot_.interaction[k + 1] == kInterShift && old.valid)
        pushReg (k + 1, old.value, old.vel);
}

// MIDI mode "Scale": the keys held on the channel's MIDI channel become its scale at harmony h (and that of the
// channels grouped with it there).
void Engine::writeScale (int k, int h)
{
    const unsigned heard = scaleMask_[k] & 0xFFFu;
    for (int c = 0; c < kChannels; ++c)
    {
        if (c != k && ! edit::grouped (slot_, k, c, h)) continue;
        Cell& cell = slot_.cell[c][h];
        const int r = mod12 (cell.root);
        const uint16_t stored = (uint16_t) (((heard >> r) | (heard << (12 - r))) & 0xFFFu);
        cell.scale = stored;
        scaleEdit_[c][h] = stored;
        scaleDirty_ |= 1u << (c * kHarmonies + h);
    }
    scaleH_[k] = h;
}

void Engine::handle (const InEvent& e, int index, int t, Sink& out)
{
    if (! e.isShort) { out.pass (index); return; }
    const int type = e.status & 0xF0, mc = e.status & 0x0F;
    const bool on = type == 0x90 && e.d2 > 0, off = type == 0x80 || (type == 0x90 && e.d2 == 0);
    const bool isControl = routing_.control != 0 && routing_.control == mc + 1;
    const int note = e.d1 & 127;
    auto push = [&] (Input& in) {
        for (int i = 0; i < in.n; ++i)            // the same key again: it moves to the top
            if (in.stack[i].ch == mc && in.stack[i].note == note) { for (int j = i; j < in.n - 1; ++j) in.stack[j] = in.stack[j + 1]; --in.n; break; }
        if (in.n == 16) { for (int j = 0; j < 15; ++j) in.stack[j] = in.stack[j + 1]; in.n = 15; }
        in.stack[in.n++] = { (uint8_t) mc, (uint8_t) note, e.d2, stamp_ };
        ++in.ons;
    };
    auto remove = [&] (Input& in) {
        for (int i = 0; i < in.n; ++i)
            if (in.stack[i].ch == mc && in.stack[i].note == note)
            {
                for (int j = i; j < in.n - 1; ++j) in.stack[j] = in.stack[j + 1];
                --in.n; return true;
            }
        return false;
    };

    if (type == 0xE0) { lastBend_[mc] = e.d1 | (e.d2 << 7); out.pass (index); return; }   // passes; now known

    if (on)
    {
        if (isControl) { controlKey (note, true); return; }
        ++stamp_;
        const int owner = midiOwner (mc, false);
        if (owner >= 0)                            // the channel's MIDI mode takes these keys (never heard)
        {
            if (slot_.midiMode[owner] == kMidiScale)
            {
                auto& ks = scaleKeys_[owner];
                if (ks[0] == 0 && ks[1] == 0) scaleMask_[owner] = 0;   // a new chord after all keys were up
                ks[note >> 6] |= 1ull << (note & 63);
                scaleMask_[owner] = (uint16_t) (scaleMask_[owner] | (1u << (note % 12)));
                int from = 0;
                writeScale (owner, playingHarmony (from));
            }
            else
            {
                push (midi_[owner]);
                pushReg (owner, note, e.d2);
            }
            return;
        }
        bool any = false;
        for (int k = 0; k < kChannels; ++k)
        {
            if (routing_.source[k] != kSrcNotes || midiNotes (k) || ! listens (k, mc)) continue;
            push (in_[k]);
            any = true;
        }
        if (! any) { if (passThru_[mc][note] < 255) ++passThru_[mc][note]; out.pass (index); }
        return;
    }
    if (off)
    {
        bool found = false;
        for (auto& in : in_) found = remove (in) || found;
        if (mc < kChannels) found = remove (midi_[mc]) || found;
        const int owner = midiOwner (mc, isControl);
        if (owner >= 0 && slot_.midiMode[owner] == kMidiScale) scaleKeys_[owner][note >> 6] &= ~(1ull << (note & 63));
        if (isControl) controlKey (note, false);
        if (passThru_[mc][note] > 0) { --passThru_[mc][note]; out.pass (index); }
        else if (! found && ! isControl && owner < 0 && ! listenedByAny (mc)) out.pass (index);
        return;
    }
    if (type == 0xB0)
    {
        const int num = e.d1, val = e.d2;
        if (num == 120 || num == 123)       // All Sound Off / All Notes Off
        {
            allOff (t, out);
            resetInputs();
            out.pass (index);
            return;
        }
        bool used = false;
        for (int k = 0; k < kChannels; ++k)
        {
            if (routing_.source[k] != kSrcCC || midiNotes (k) || ! (routing_.listen[k] == 0 || routing_.listen[k] == mc + 1)) continue;
            auto& in = in_[k];
            if (num == routing_.cc[k])           { in.msb = val; in.seen = true; used = true; }
            else if (num == routing_.cc[k] + 32) { in.lsb = val; in.lsbSeen = true; in.seen = true; used = true; }
        }
        auto key = [&] (CcIn& c, int coarse) {
            if (coarse < 0) return;
            if (num == coarse)           { c.msb = val; c.seen = true; used = true; }
            else if (num == coarse + 32) { c.lsb = val; c.lsbSeen = true; c.seen = true; used = true; }
        };
        key (harmonyCc_, routing_.harmonyCC);
        key (transposeCc_, routing_.transposeCC);
        if (! used) out.pass (index);
        return;
    }
    out.pass (index);
}

Engine::Eff Engine::ownInput (int k) const
{
    Eff e;
    auto keys = [&] (const Input& in, int src) {
        e.keyed = true; e.clocks = in.ons; e.src = src;
        if (in.n == 0) return;
        const Key& top = in.stack[in.n - 1];
        e.active = true; e.value = top.note; e.vel = top.vel; e.stamp = top.stamp; e.key = top.note;
    };
    if (midiNotes (k)) { keys (midi_[k], kChannels + k); return e; }
    switch (routing_.source[k])
    {
        case kSrcNotes: keys (in_[k], k); break;
        case kSrcCC:
            if (playing_ && in_[k].seen)
            {
                e.active = true; e.vel = routing_.ccVelocity;
                const double raw = ccRaw (in_[k].msb, in_[k].lsb, in_[k].lsbSeen) / 16383.0;
                e.value = routing_.ccLow + raw * (double) (routing_.ccHigh - routing_.ccLow);
            }
            break;
        default: break;
    }
    return e;
}

int Engine::arpNote (int k, const Cell& cell, double base, int64_t pos, uint64_t randKey, int trsp, int& pc) const
{
    pc = -1;
    int pool[48]; int n = 0;
    const uint16_t m = heardMask (cell);
    const double x = base + (cell.trsp == kTrspPre ? trsp : 0);
    const int b = 12 * (int) std::floor (x / 12.0);
    for (int p = b; p < b + 12 * cell.arpSpread && n < 48; ++p)
        if (m & (1u << mod12 (p))) pool[n++] = p;
    if (n == 0) return -1;
    if (pos < 0) pos = 0;
    int64_t i = 0;
    switch (cell.arpMode)
    {
        case kArpDown:     i = n - 1 - pos % n; break;
        case kArpPendulum: if (n > 1) { const int64_t p2 = pos % (2 * n - 2); i = p2 < n ? p2 : 2 * n - 2 - p2; } break;
        case kArpSpiral:   { const int64_t j = pos % n; i = (j % 2 == 0) ? j / 2 : n - 1 - j / 2; break; }
        case kArpRandom:   i = (int64_t) (mix (((uint64_t) routing_.seed << 32) ^ ((uint64_t) k << 56) ^ mix (randKey)) % (uint64_t) n); break;
        default:           i = pos % n; break;
    }
    int q = pool[i];
    pc = mod12 (q);
    if (cell.trsp == kTrspPost) q += trsp;
    else if (cell.trsp == kTrspOct) q += 12 * octaveOf (trsp);
    q += 12 * cell.octave;
    return fold (q);
}

void Engine::arpStep (int k, const Cell& cell, double base, int64_t pos, uint64_t randKey, int trsp)
{
    arp_[k].note = arpNote (k, cell, base, pos, randKey, trsp, arp_[k].pc);
}

// The next grid line of a tempo-clocked arpeggiator at or after sample `from` (and not later than `last`) that it has
// not stepped on yet: its sample (or 1 << 30) and grid number. A line falls at the first sample at or past it.
int Engine::nextLine (int k, int from, int last, int64_t& grid) const
{
    const Arp& a = arp_[k];
    if (a.clock <= 0 || blkPs_ <= 0.0) return 1 << 30;
    const double len = kClockQuarters[a.clock];
    for (int seg = 0; seg < 2; ++seg)
    {
        const bool post = seg == 1;                  // after the cycle went round in this block
        int lo, hi;
        if (! post) { lo = from; hi = shiftFrom_ - 1 < last ? shiftFrom_ - 1 : last; }
        else { if (shiftFrom_ > last) break; lo = from > shiftFrom_ ? from : shiftFrom_; hi = last; }
        if (lo > hi) continue;
        const double base = blkPpq_ - (post ? loopLen_ : 0.0);
        int64_t g = (int64_t) std::floor ((base + lo * blkPs_) / len) - 1;
        if (g <= a.lastGrid) g = a.lastGrid + 1;
        for (int it = 0; it < 64; ++it, ++g)
        {
            const double xs = ((double) g * len - base) / blkPs_;
            if (xs > (double) hi + 1.0) break;
            int64_t sm = (int64_t) std::ceil (xs - 1.0e-4);
            if (sm < lo)
            {
                if (lo == 0 && sm >= -1) sm = 0;     // a line on the block's edge (rounding)
                else continue;                       // passed: an arpeggiator that fell behind catches up
            }
            if (sm > hi) break;
            grid = g;
            return (int) sm;
        }
    }
    return 1 << 30;
}

void Engine::evaluate (int t, Sink& out)
{
    int from = 0;
    const int harm = playingHarmony (from);
    const int trsp = transposeAmount();
    const int64_t at = now_ + t;

    // Pitch bends: a MIDI channel no voice plays on any more (or Bend Range Off) goes back to the centre.
    for (int m = 0; m < 16; ++m)
        if (bent_[m])
        {
            bool used = false;
            if (kBendRanges[routing_.bendRange] > 0)
                for (int k = 0; k < kChannels; ++k) used = used || routing_.out[k] - 1 == m;
            if (! used) recentre (m, t, out);
        }

    // MIDI mode "Scale": keys still held when the harmony changes set the new harmony's scale too.
    for (int k = 0; k < kChannels; ++k)
        if (slot_.midiMode[k] == kMidiScale && (scaleKeys_[k][0] | scaleKeys_[k][1]) != 0 && scaleH_[k] != harm)
            writeScale (k, harm);

    // Shift register (MIDI modes Off and Scale): each rise of gate 1 moves every shifting channel's value on by one.
    if (ch_[0].rise)
        for (int k = kChannels - 1; k >= 1; --k)
            if (! midiNotes (k) && slot_.interaction[k] == kInterShift)
            {
                reg_[k] = { ch_[k - 1].valid, ch_[k - 1].held, ch_[k - 1].vel };
                ++regClocks_[k];
            }

    // Each channel's input after the channel interactions.
    Eff eff[kChannels];
    for (int k = 0; k < kChannels; ++k)
    {
        const Cell& cell = slot_.cell[k][harm];
        Eff e = ownInput (k);
        const int inter = k > 0 ? slot_.interaction[k] : (int) kInterNone;
        if (inter == kInterShift)
        {
            if (midiNotes (k))                       // sounds while keys are held on its own or an earlier MIDI channel
            {
                bool any = false;
                for (int j = 0; j <= k; ++j) any = any || (midiNotes (j) && midi_[j].n > 0);
                Eff r; r.active = any && reg_[k].valid; r.value = reg_[k].value; r.vel = reg_[k].vel;
                r.keyed = true; r.clocks = regClocks_[k];
                e = r;
            }
            else if (! e.active && cell.gate == kGateHold)   // its own input silent: the register, while channel 1 plays
            {
                Eff r; r.active = eff[0].active && reg_[k].valid; r.value = reg_[k].value; r.vel = reg_[k].vel;
                r.keyed = eff[0].keyed; r.clocks = regClocks_[k]; r.shifted = true;
                e = r;
            }
        }
        else if (inter == kInterNormalise)
        {
            const Eff& p = eff[k - 1];
            if (slot_.midiMode[k] == kMidiNotesQuantize)   // the guide: the OR of the previous and own MIDI channels
            {
                const int clocks = e.clocks + p.clocks;
                if (p.active && (! e.active || p.stamp > e.stamp)) e = p;
                e.clocks = clocks;
            }
            else if (! e.active) e = p;                    // an empty channel follows the previous one
        }
        eff[k] = e;
    }

    auto holdsKey = [this] (int src, int key) {
        const Input& in = src < kChannels ? in_[src] : midi_[src - kChannels];
        for (int i = 0; i < in.n; ++i) if (in.stack[i].note == key) return true;
        return false;
    };

    for (int k = 0; k < kChannels; ++k)
    {
        auto& c = ch_[k];
        const Cell& cell = slot_.cell[k][harm];
        const Eff& e = eff[k];
        const int mode = slot_.midiMode[k];
        const bool rose = c.rise;

        // the hold
        auto take = [&] { c.held = e.value; c.valid = true; c.heldSrc = e.src; c.heldKey = e.key; };
        if (! e.active) c.valid = false;
        else if (e.shifted || cell.gate != kGateHold) take();
        else if (slot_.hold == kHoldTrack) { if (c.gate) take(); }
        else if (c.rise) take();
        c.rise = false;
        if (e.active) c.vel = e.vel;
        // MIDI to note: releasing the held key ends its note even while the hold keeps it (note-offs are never ignored)
        if (mode == kMidiNotes && c.valid && c.heldSrc >= 0 && c.heldKey >= 0 && ! holdsKey (c.heldSrc, c.heldKey))
            c.valid = false;
        const bool act = e.active && c.valid;

        int target = -1, pc = -1;
        if (slot_.arp[k] && mode != kMidiNotes)
        {
            auto& a = arp_[k];
            const int clk = clampi (settings_.clock[k], 0, kNumClocks - 1);
            if (clk != a.clock)
            {
                if (a.active && clk > 0 && a.clock > 0 && timed_)    // tempo to tempo: carry on, no step
                {
                    a.lastGrid = (int64_t) std::floor (posAt (t) / kClockQuarters[clk] + 1.0e-9);
                    a.origin = a.keyed ? a.lastGrid - a.lastPos : 0;
                }
                else { if (clk == 0 && a.clock > 0 && a.active) a.steps = a.lastPos; a.active = false; }
                a.clock = clk;
            }
            if (rose && cell.gate == kGateReset) a.resetNext = true;
            if (clk == 0)                                         // each incoming note is a step
            {
                if (act && e.clocks > 0)
                {
                    const int64_t pos = a.resetNext ? e.clocks - 1 : a.steps + e.clocks;
                    a.resetNext = false; a.steps = pos; a.lastPos = pos;
                    const uint64_t key = timed_ ? (uint64_t) (int64_t) std::floor ((posAt (t) + 0.002) * 16.0) : (uint64_t) pos;
                    arpStep (k, cell, c.held, pos, key, trsp);
                }
                a.active = act;
            }
            else
            {
                const double len = kClockQuarters[clk];
                if (! act) a.active = false;
                else if (! timed_)                                // Logic stopped: the first note, held
                {
                    if (! a.active) { a.active = true; a.keyed = e.keyed; a.lastPos = 0; a.resetNext = false; arpStep (k, cell, c.held, 0, 0, trsp); }
                }
                else if (! a.active)                              // starts: a held key at the press, else on the grid
                {
                    const int64_t g = (int64_t) std::floor ((posAt (t) + 0.010 * bpm_ / 60.0) / len);
                    a.active = true; a.keyed = e.keyed; a.lastGrid = g; a.origin = a.keyed ? g : 0; a.resetNext = false;
                    a.lastPos = g - a.origin;
                    arpStep (k, cell, c.held, a.lastPos, (uint64_t) g, trsp);
                }
                else if (lineAt_[k] != kNoLine && lineAt_[k] > a.lastGrid)
                {
                    const int64_t g = lineAt_[k];
                    a.lastGrid = g;
                    if (a.resetNext) { a.origin = g; a.resetNext = false; }
                    a.lastPos = g - a.origin;
                    arpStep (k, cell, c.held, a.lastPos, (uint64_t) g, trsp);
                }
            }
            if (act && heardMask (cell) != 0) { target = a.note; pc = a.pc; }
        }
        else if (mode == kMidiNotes)                              // no quantizer: the key itself, moved
        {
            if (act)
            {
                int q = (int) std::lround (c.held);
                if (cell.trsp == kTrspPre || cell.trsp == kTrspPost) q += trsp;
                else if (cell.trsp == kTrspOct) q += 12 * octaveOf (trsp);
                target = fold (q + 12 * cell.octave);
            }
        }
        else if (act) target = noteAndPc (cell, c.held, trsp, pc);
        if (! settings_.on[k]) target = -1;
        const int cents = (target >= 0 && pc >= 0) ? cell.micro[pc] : 0;
        view_.outCents[k] = target >= 0 ? cents : 0;
        view_.inActive[k] = e.active;

        const int targetCh = routing_.out[k] - 1;
        if (target == c.outPitch && (target < 0 || targetCh == c.outCh))
        {
            c.pending = false;
            if (target >= 0)
            {
                c.outPc = pc;
                if (bendOwner_[c.outCh] == k && kBendRanges[routing_.bendRange] > 0)   // cents edited while it sounds
                    sendBend (c.outCh, bendValue (cents), t, out);
            }
            continue;
        }
        if (target < 0) { noteEnd (k, t, out); c.pending = false; continue; }
        if (at < c.lastOn + limit_) { c.pending = true; c.wake = c.lastOn + limit_; continue; }
        if (c.outPitch >= 0 && cell.trig == kTrigLegato)
        {
            const int oldPitch = c.outPitch, oldCh = c.outCh;
            noteOut (k, target, targetCh, c.vel, cents, t, out);
            auto& n = count_[oldCh][oldPitch];
            if (n > 0 && --n == 0) out.send (t, 0x80 | oldCh, oldPitch, 0);
        }
        else
        {
            noteEnd (k, t, out);
            noteOut (k, target, targetCh, c.vel, cents, t, out);
        }
        c.outPc = pc;
        c.lastOn = at;
        c.pending = false;
    }
    for (int k = 0; k < kChannels; ++k) { in_[k].ons = 0; midi_[k].ons = 0; regClocks_[k] = 0; }
    view_.harmony = harm; view_.harmonyFrom = from; view_.transpose = trsp;
}

void Engine::process (const Settings& s, const Transport& tr, const InEvent* ev, int n, int numSamples, bool bypassed, Sink& out)
{
    if (numSamples < 0) numSamples = 0;
    const int last = numSamples > 0 ? numSamples - 1 : 0;
    settings_ = s;

    // Transport: stop and jumps (the cycle too) end everything.
    const bool timed = tr.playing && tr.havePpq && tr.bpm > 0.0;
    const bool cycling = timed && tr.looping && tr.loopEnd - tr.loopStart > 0.01;
    const double perSample = tr.bpm / 60.0 / sampleRate_;          // quarter notes
    bool jumped = false;
    if (tr.playing && wasPlaying_ && tr.havePpq && haveExpected_ && std::fabs (tr.ppq - expectedPpq_) > 0.02) jumped = true;
    // Landing at the cycle's start is no jump if that turn has already been dealt with.
    if (jumped && cycling && (justWrapped_ || turnDone_) && tr.ppq >= tr.loopStart - 0.001
        && tr.ppq <= (turnDone_ ? tr.loopStart : expectedPpq_) + 0.02)
        jumped = false;

    // Where the cycle goes round, if it does in this block (turnAt: where everything ends for it, -1 = not here).
    int turnAt = -1;
    bool wrapped = false, carried = false;
    if (cycling && tr.ppq < tr.loopEnd - 1.0e-9)
    {
        const double x = (tr.loopEnd - tr.ppq) / perSample;        // samples to the cycle's end
        const int64_t turn = x < 1.0e12 ? (x > 0.0 ? (int64_t) std::ceil (x - 1.0e-4) : 0) : (int64_t) 1000000000000;
        wrapped = turn < numSamples;
        if (! (turnDone_ && turn <= limit_))
        {
            turnDone_ = false;
            for (int i = 0; i < n; ++i)                            // a note-on in the last 2 ms belongs to the new pass
            {
                const int at = clampi (ev[i].offset, 0, last);
                if (ev[i].isShort && (ev[i].status & 0xF0) == 0x90 && ev[i].d2 > 0 && at >= turn - limit_ && at < turn)
                {
                    turnAt = at;
                    turnDone_ = true;
                    break;
                }
            }
            if (turnAt < 0 && wrapped) turnAt = (int) turn;
        }
        else carried = true;                                       // the turn was already made in the last block
        if (wrapped) turnDone_ = false;
    }
    else turnDone_ = false;

    const bool stopped = wasPlaying_ && ! tr.playing;
    const bool started = ! wasPlaying_ && tr.playing;
    playing_ = tr.playing;
    wasPlaying_ = tr.playing;
    justWrapped_ = wrapped;
    if (timed)
    {
        expectedPpq_ = tr.ppq + (double) numSamples * perSample;
        if (wrapped)                                               // the next block starts at the start plus what is over
            expectedPpq_ = tr.loopStart + std::fmod (std::fmax (0.0, expectedPpq_ - tr.loopEnd), tr.loopEnd - tr.loopStart);
        haveExpected_ = true;
    }
    else haveExpected_ = false;

    // This block's song position for the tempo-clocked arpeggiators: after the cycle's turn it reads one cycle back.
    timed_ = timed && numSamples > 0;
    blkPpq_ = tr.ppq; blkPs_ = perSample; bpm_ = tr.bpm;
    loopLen_ = cycling ? tr.loopEnd - tr.loopStart : 0.0;
    shiftFrom_ = carried ? 0 : (turnAt >= 0 ? turnAt : 1 << 30);

    if (bypassed)
    {
        if (! wasBypassed_) { allOff (0, out); resetInputs(); }
        wasBypassed_ = true;
        turnDone_ = false;
        for (int i = 0; i < n; ++i)
        {
            const auto& e = ev[i];
            if (e.isShort)
            {
                const int type = e.status & 0xF0, mc = e.status & 0x0F;
                if (type == 0x90 && e.d2 > 0) { if (passThru_[mc][e.d1 & 127] < 255) ++passThru_[mc][e.d1 & 127]; }
                else if ((type == 0x80 || type == 0x90) && passThru_[mc][e.d1 & 127] > 0) --passThru_[mc][e.d1 & 127];
                else if (type == 0xE0) lastBend_[mc] = (e.d1 & 127) | ((e.d2 & 127) << 7);
            }
            out.pass (i);
        }
        now_ += numSamples;
        return;
    }
    wasBypassed_ = false;

    if (started)                                                   // playing starts: the arpeggiators start again
        for (auto& a : arp_) a = Arp();
    if (pendingReset_ || stopped || jumped || turnAt == 0)
    {
        pendingReset_ = false;
        allOff (0, out);
        resetInputs();
        if (turnAt == 0) turnAt = -1;
    }

    evaluate (0, out);
    int i = 0, from = 0;
    for (;;)
    {
        const int nextEv = i < n ? clampi (ev[i].offset, 0, last) : 1 << 30;
        int t = nextEv;
        for (auto& c : ch_)
            if (c.pending)
            {
                const int64_t w = c.wake - now_;
                const int wt = w < from ? from : (int) (w > (1 << 29) ? (1 << 29) : w);
                if (wt <= last && wt < t) t = wt;
            }
        if (turnAt >= 0 && turnAt < t) t = turnAt;
        int64_t grid[kChannels]; int lineT[kChannels];
        for (int k = 0; k < kChannels; ++k)
        {
            lineT[k] = 1 << 30;
            if (timed_ && slot_.arp[k] && slot_.midiMode[k] != kMidiNotes && arp_[k].active && arp_[k].clock > 0)
            {
                lineT[k] = nextLine (k, from, last, grid[k]);
                if (lineT[k] < t) t = lineT[k];
            }
        }
        if (t == 1 << 30) break;
        if (t == turnAt)                          // the cycle goes round: before the new pass's events
        {
            allOff (t, out);
            resetInputs();
            turnAt = -1;
        }
        while (i < n && clampi (ev[i].offset, 0, last) == t) { handle (ev[i], i, t, out); ++i; }
        for (int k = 0; k < kChannels; ++k) lineAt_[k] = lineT[k] == t ? grid[k] : kNoLine;
        evaluate (t, out);
        for (auto& l : lineAt_) l = kNoLine;
        from = t + 1;
    }

    for (int k = 0; k < kChannels; ++k)
    {
        view_.outPitch[k] = ch_[k].outPitch;
        view_.outChannel[k] = ch_[k].outPitch >= 0 ? ch_[k].outCh : routing_.out[k] - 1;
        view_.gate[k] = ch_[k].gate;
    }
    now_ += numSamples;
}
}
