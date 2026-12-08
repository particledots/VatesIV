#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

bool VtDisplay::Snapshot::operator== (const Snapshot& o) const
{
    for (int k = 0; k < 4; ++k)
        if (outPitch[k] != o.outPitch[k] || outCh[k] != o.outCh[k] || outCents[k] != o.outCents[k] || inActive[k] != o.inActive[k] || gate[k] != o.gate[k]) return false;
    return harmony == o.harmony && harmonyFrom == o.harmonyFrom && transpose == o.transpose;
}

bool VtDisplay::read (Snapshot& s) const
{
    const uint32_t a = seq.load (std::memory_order_acquire);
    if (a & 1u) return false;
    for (int k = 0; k < 4; ++k)
    {
        s.outPitch[k] = outPitch[k].load(); s.outCh[k] = outCh[k].load(); s.outCents[k] = outCents[k].load();
        s.inActive[k] = inActive[k].load(); s.gate[k] = gate[k].load();
    }
    s.harmony = harmony.load(); s.harmonyFrom = harmonyFrom.load(); s.transpose = transpose.load();
    return seq.load (std::memory_order_acquire) == a;
}

VatesAudioProcessor::VatesAudioProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "VatesIV", VtParams::createLayout()),
      state (vates::defaultState())
{
    events.reserve (4096);
    raws.reserve (4096);
    engine.prepare (sampleRate);
    engine.setProgram (state.work, state.routing);
}

bool VatesAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so the
// next block starts by switching off every note the plugin has sent.
void VatesAudioProcessor::prepareToPlay (double sr, int)
{
    if (sr > 0.0) sampleRate = sr;   // the engine takes a new rate at the start of the next block
    pendingReset = true;
    out.ensureSize (8192);
}
void VatesAudioProcessor::releaseResources() { pendingReset = true; }
void VatesAudioProcessor::reset()            { pendingReset = true; }

void VatesAudioProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void VatesAudioProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void VatesAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void VatesAudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

namespace
{
    struct BufferSink final : vates::Sink
    {
        juce::MidiBuffer& buffer;
        int last;
        std::function<void (int)> passFn;
        BufferSink (juce::MidiBuffer& b, int lastSample) : buffer (b), last (lastSample) {}
        void send (int offset, int status, int d1, int d2) override
        {
            buffer.addEvent (juce::MidiMessage (status, d1, d2), juce::jlimit (0, last, offset));
        }
        void pass (int index) override { passFn (index); }
    };
}

// The whole MIDI path. Every event keeps its sample position; nothing is delayed (see the engine for the rules).
void VatesAudioProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    out.clear();
    const int last = juce::jmax (0, numSamples - 1);

    if (pendingReset.exchange (false))
    {
        // A reset may follow a new sample rate; nothing of ours can be sounding after Logic resets the plugin.
        // The engine's notes are switched off first (at sample 0), then the rate is taken.
        struct Ends final : vates::Sink
        {
            juce::MidiBuffer& b; explicit Ends (juce::MidiBuffer& x) : b (x) {}
            void send (int, int status, int d1, int d2) override { b.addEvent (juce::MidiMessage (status, d1, d2), 0); }
            void pass (int) override {}
        } ends (out);
        engine.requestReset();
        vates::Transport stopped;
        engine.process (VtParams::read (apvts), stopped, nullptr, 0, 0, false, ends);
        if (std::abs (sampleRate - engineRate) > 0.5) { engine.prepare (sampleRate); engineRate = sampleRate; }
        engineVersion = 0;
    }

    const auto settings = VtParams::read (apvts);

    // The Slot control (automation, or a change in Logic's own controls) loads that slot. Never waits: if the panel is
    // writing just now, the next block does it. A project being loaded never loads a slot (slotSeen = -2).
    const int seen = slotSeen.load();
    if (seen != -2 && settings.slot != seen && stateLock.tryEnter())
    {
        vates::edit::loadSlot (state, settings.slot);
        slotSeen = settings.slot;
        ++stateVersion;
        stateLock.exit();
    }

    // New settings from the panel (never waits: if the panel is writing just now, the next block takes them)
    const uint32_t v = stateVersion.load();
    if (v != engineVersion && stateLock.tryEnter())
    {
        engine.setProgram (state.work, state.routing);
        engineVersion = v;
        stateLock.exit();
    }

    vates::Transport tr;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            tr.playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) { tr.havePpq = true; tr.ppq = *p; }
            if (auto b = pos->getBpm()) tr.bpm = *b;
            if (auto l = pos->getLoopPoints())
            {
                tr.looping = pos->getIsLooping();
                tr.loopStart = l->ppqStart;
                tr.loopEnd = l->ppqEnd;
            }
        }

    events.clear();
    raws.clear();
    for (const auto meta : midi)
    {
        vates::InEvent e;
        e.offset = juce::jlimit (0, last, meta.samplePosition);
        const auto* d = meta.data;
        e.isShort = meta.numBytes >= 1 && meta.numBytes <= 3 && d[0] >= 0x80 && d[0] < 0xF0;
        if (e.isShort)
        {
            e.status = d[0];
            e.d1 = meta.numBytes > 1 ? (juce::uint8) (d[1] & 127) : 0;
            e.d2 = meta.numBytes > 2 ? (juce::uint8) (d[2] & 127) : 0;
        }
        events.push_back (e);
        raws.push_back ({ d, meta.numBytes, e.offset });
    }

    BufferSink sink (out, last);
    sink.passFn = [this] (int i) { const auto& r = raws[(size_t) i]; out.addEvent (r.data, r.size, r.pos); };
    engine.process (settings, tr, events.data(), (int) events.size(), numSamples, bypassed, sink);
    midi.swapWith (out);

    // Scales played in on MIDI (MIDI mode Scale) go into the saved state (and so to the panel).
    if (engine.scaleEdited() && stateLock.tryEnter())
    {
        engine.takeScaleEdits (state.work);
        const bool current = engineVersion == stateVersion.load();
        const uint32_t nv = ++stateVersion;
        if (current) engineVersion = nv;          // the engine already plays these scales
        stateLock.exit();
    }
    publish();
}

void VatesAudioProcessor::publish()
{
    const auto& v = engine.view();
    display.seq.fetch_add (1, std::memory_order_acq_rel);
    for (int k = 0; k < 4; ++k)
    {
        display.outPitch[k] = v.outPitch[k]; display.outCh[k] = v.outChannel[k]; display.outCents[k] = v.outCents[k];
        display.inActive[k] = v.inActive[k]; display.gate[k] = v.gate[k];
    }
    display.harmony = v.harmony; display.harmonyFrom = v.harmonyFrom; display.transpose = v.transpose;
    display.seq.fetch_add (1, std::memory_order_acq_rel);
}

vates::State VatesAudioProcessor::getStateCopy() const
{
    const juce::SpinLock::ScopedLockType l (stateLock);
    return state;
}

void VatesAudioProcessor::editState (const std::function<void (vates::State&)>& change)
{
    {
        const juce::SpinLock::ScopedLockType l (stateLock);
        change (state);
        vates::clampAll (state);
    }
    ++stateVersion;
}

void VatesAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = apvts.copyState();
    if (auto xml = tree.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        auto* v = xml->createNewChildElement ("VatesState");
        v->setAttribute ("data", juce::String (vates::serialize (getStateCopy())));
        v->setAttribute ("channel", view.channel);
        v->setAttribute ("editHarmony", view.editHarmony);
        v->setAttribute ("follow", view.follow ? 1 : 0);
        v->setAttribute ("allHarmonies", view.allHarmonies ? 1 : 0);
        v->setAttribute ("zoom", view.zoom);
        v->setAttribute ("microNote", view.microNote);
        v->setAttribute ("slotTarget", view.slotTarget);
        copyXmlToBinary (*xml, destData);
    }
}

void VatesAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    slotSeen = -2;                        // loading a project restores what played; it never loads a slot
    if (auto* v = xml->getChildByName ("VatesState"))
    {
        vates::State st;
        if (vates::parse (v->getStringAttribute ("data").toStdString(), st))
            editState ([&] (vates::State& s) { s = st; });
        view.channel = juce::jlimit (0, 3, v->getIntAttribute ("channel", 0));
        view.editHarmony = juce::jlimit (0, 7, v->getIntAttribute ("editHarmony", 0));
        view.follow = v->getIntAttribute ("follow", 1) != 0;
        view.allHarmonies = v->getIntAttribute ("allHarmonies", 0) != 0;
        view.zoom = juce::jlimit (0, kNumZooms - 1, v->getIntAttribute ("zoom", kDefaultZoom));
        view.microNote = juce::jlimit (0, 11, v->getIntAttribute ("microNote", 0));
        view.slotTarget = juce::jlimit (-1, vates::kSlots - 1, v->getIntAttribute ("slotTarget", -1));
        xml->removeChildElement (v, true);
    }
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    slotSeen = VtParams::read (apvts).slot;
}

void VatesAudioProcessor::setSlotParam (int i)
{
    // The control first: if the audio thread loads slot i in between, that is the same slot (no harm either way).
    if (auto* p = apvts.getParameter (VtParams::slot))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) (i + 1)));
    slotSeen = i;
}

void VatesAudioProcessor::loadSlot (int i)
{
    i = juce::jlimit (0, vates::kSlots - 1, i);
    editState ([i] (vates::State& s) { vates::edit::loadSlot (s, i); });
    setSlotParam (i);
}

void VatesAudioProcessor::saveSlot (int i)
{
    i = juce::jlimit (0, vates::kSlots - 1, i);
    editState ([i] (vates::State& s) { vates::edit::saveSlot (s, i); });
    setSlotParam (i);
}

juce::AudioProcessorEditor* VatesAudioProcessor::createEditor() { return new VatesAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VatesAudioProcessor(); }
