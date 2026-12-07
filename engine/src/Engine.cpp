#include "vates/Engine.h"

#include <cmath>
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
        const int oct = transpose >= 0 ? (transpose + 6) / 12 : -((-transpose + 5) / 12);   // nearest octave, half goes up
        q += 12 * oct;
    }
    q += 12 * c.octave;
    return fold (q);
}

// ------------------------------------------------------------------------------------------------ engine

Engine::Engine()
{
    std::memset (passThru_, 0, sizeof (passThru_));
    std::memset (count_, 0, sizeof (count_));
    slot_ = defaultSlot();
}

void Engine::prepare (double sampleRate)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    limit_ = (int) std::lround (sampleRate_ * 0.002);
    if (limit_ < 1) limit_ = 1;
    // passThru_ is kept: notes that went past the plugin may still be sounding, and their releases must still pass.
    std::memset (count_, 0, sizeof (count_));
    for (auto& c : ch_) c = Chan();
    for (auto& i : in_) i = Input();
    harmonyCc_ = transposeCc_ = CcIn();
    nHarm_ = nTrsp_ = 0;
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
    if (r.harmonyCC != routing_.harmonyCC) harmonyCc_ = CcIn();
    if (r.transposeCC != routing_.transposeCC) transposeCc_ = CcIn();
    slot_ = work;
    routing_ = r;
}

bool Engine::listens (int k, int midiCh) const
{
    if (routing_.control != 0 && routing_.control == midiCh + 1) return false;
    return routing_.listen[k] == 0 || routing_.listen[k] == midiCh + 1;
}

bool Engine::listenedByAny (int midiCh) const
{
    for (int k = 0; k < kChannels; ++k)
        if (routing_.source[k] == kSrcNotes && listens (k, midiCh)) return true;
    return false;
}

int Engine::soundingCount() const
{
    int n = 0;
    for (auto& row : count_) for (auto c : row) n += c > 0 ? 1 : 0;
    return n;
}

void Engine::resetInputs()
{
    for (auto& i : in_) i.n = 0;
    for (auto& c : ch_) { c.gate = c.rise = false; c.valid = false; c.pending = false; }
    nHarm_ = nTrsp_ = 0;
}

void Engine::noteOut (int k, int pitch, int midiCh, int vel, int t, Sink& out)
{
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

void Engine::handle (const InEvent& e, int index, int t, Sink& out)
{
    if (! e.isShort) { out.pass (index); return; }
    const int type = e.status & 0xF0, mc = e.status & 0x0F;
    const bool on = type == 0x90 && e.d2 > 0, off = type == 0x80 || (type == 0x90 && e.d2 == 0);
    const bool isControl = routing_.control != 0 && routing_.control == mc + 1;

    if (on)
    {
        if (isControl) { controlKey (e.d1, true); return; }
        bool any = false;
        for (int k = 0; k < kChannels; ++k)
        {
            if (routing_.source[k] != kSrcNotes || ! listens (k, mc)) continue;
            auto& in = in_[k];
            for (int i = 0; i < in.n; ++i)        // the same key again: it moves to the top
                if (in.stack[i].ch == mc && in.stack[i].note == e.d1) { for (int j = i; j < in.n - 1; ++j) in.stack[j] = in.stack[j + 1]; --in.n; break; }
            if (in.n == 16) { for (int j = 0; j < 15; ++j) in.stack[j] = in.stack[j + 1]; in.n = 15; }
            in.stack[in.n++] = { (uint8_t) mc, e.d1, e.d2 };
            any = true;
        }
        if (! any) { if (passThru_[mc][e.d1 & 127] < 255) ++passThru_[mc][e.d1 & 127]; out.pass (index); }
        return;
    }
    if (off)
    {
        bool found = false;
        for (auto& in : in_)
            for (int i = 0; i < in.n; ++i)
                if (in.stack[i].ch == mc && in.stack[i].note == e.d1)
                {
                    for (int j = i; j < in.n - 1; ++j) in.stack[j] = in.stack[j + 1];
                    --in.n; found = true; break;
                }
        if (isControl) controlKey (e.d1, false);
        if (passThru_[mc][e.d1 & 127] > 0) { --passThru_[mc][e.d1 & 127]; out.pass (index); }
        else if (! found && ! isControl && ! listenedByAny (mc)) out.pass (index);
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
            if (routing_.source[k] != kSrcCC || ! (routing_.listen[k] == 0 || routing_.listen[k] == mc + 1)) continue;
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

void Engine::evaluate (int t, Sink& out)
{
    int from = 0;
    const int harm = playingHarmony (from);
    const int trsp = transposeAmount();
    const int64_t at = now_ + t;
    for (int k = 0; k < kChannels; ++k)
    {
        auto& c = ch_[k];
        const Cell& cell = slot_.cell[k][harm];
        bool active = false; double value = 0.0; int vel = 100;
        switch (routing_.source[k])
        {
            case kSrcNotes:
                if (in_[k].n > 0) { active = true; value = in_[k].stack[in_[k].n - 1].note; vel = in_[k].stack[in_[k].n - 1].vel; }
                break;
            case kSrcCC:
                if (playing_ && in_[k].seen)
                {
                    active = true; vel = routing_.ccVelocity;
                    const double raw = ccRaw (in_[k].msb, in_[k].lsb, in_[k].lsbSeen) / 16383.0;
                    value = routing_.ccLow + raw * (double) (routing_.ccHigh - routing_.ccLow);
                }
                break;
            default: break;
        }

        // the hold
        if (! active) c.valid = false;
        else if (cell.gate != kGateHold) { c.held = value; c.valid = true; }
        else if (slot_.hold == kHoldTrack) { if (c.gate) { c.held = value; c.valid = true; } }
        else if (c.rise) { c.held = value; c.valid = true; }
        c.rise = false;
        if (active) c.vel = vel;

        const int target = (settings_.on[k] && active && c.valid) ? channelNote (cell, c.held, trsp) : -1;
        const int targetCh = routing_.out[k] - 1;
        if (target == c.outPitch && (target < 0 || targetCh == c.outCh)) { c.pending = false; continue; }
        if (target < 0) { noteEnd (k, t, out); c.pending = false; continue; }
        if (at < c.lastOn + limit_) { c.pending = true; c.wake = c.lastOn + limit_; continue; }
        if (c.outPitch >= 0 && cell.trig == kTrigLegato)
        {
            const int oldPitch = c.outPitch, oldCh = c.outCh;
            noteOut (k, target, targetCh, c.vel, t, out);
            auto& n = count_[oldCh][oldPitch];
            if (n > 0 && --n == 0) out.send (t, 0x80 | oldCh, oldPitch, 0);
        }
        else
        {
            noteEnd (k, t, out);
            noteOut (k, target, targetCh, c.vel, t, out);
        }
        c.lastOn = at;
        c.pending = false;
    }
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
    bool wrapped = false;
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
        if (wrapped) turnDone_ = false;
    }
    else turnDone_ = false;

    const bool stopped = wasPlaying_ && ! tr.playing;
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
            }
            out.pass (i);
        }
        now_ += numSamples;
        return;
    }
    wasBypassed_ = false;

    if (pendingReset_ || stopped || jumped || turnAt == 0)
    {
        pendingReset_ = false;
        allOff (0, out);
        resetInputs();
        if (turnAt == 0) turnAt = -1;
    }

    evaluate (0, out);
    int i = 0, done = 0;
    for (;;)
    {
        const int nextEv = i < n ? clampi (ev[i].offset, 0, last) : 1 << 30;
        int nextWake = 1 << 30;
        for (auto& c : ch_)
            if (c.pending)
            {
                const int64_t w = c.wake - now_;
                const int wt = w <= done ? done + 1 : (int) (w > (1 << 29) ? (1 << 29) : w);
                if (wt <= last && wt < nextWake) nextWake = wt;
            }
        int t = nextEv < nextWake ? nextEv : nextWake;
        if (turnAt >= 0 && turnAt <= t) t = turnAt;
        if (t == 1 << 30) break;
        if (t == turnAt)                          // the cycle goes round: before the new pass's events
        {
            allOff (t, out);
            resetInputs();
            turnAt = -1;
        }
        while (i < n && clampi (ev[i].offset, 0, last) == t) { handle (ev[i], i, t, out); ++i; }
        evaluate (t, out);
        done = t;
    }

    for (int k = 0; k < kChannels; ++k)
    {
        view_.outPitch[k] = ch_[k].outPitch;
        view_.outChannel[k] = ch_[k].outPitch >= 0 ? ch_[k].outCh : routing_.out[k] - 1;
        view_.gate[k] = ch_[k].gate;
        view_.inActive[k] = routing_.source[k] == kSrcNotes ? in_[k].n > 0
                          : (routing_.source[k] == kSrcCC ? (playing_ && in_[k].seen) : false);
    }
    now_ += numSamples;
}
}
