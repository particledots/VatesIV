// Loads the built Audio Unit the way a host does (macOS only, run by the build) and checks that pitch bend comes out of
// its MIDI output. Slot 9 "Bank: microtuned" tunes E -14 cents at harmony 1; at Bend Range 48 that is 8168.
// Build: clang++ -std=c++17 au_bend.cpp -framework AudioToolbox -framework CoreMIDI -framework CoreFoundation
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>
#include <cstdio>
#include <cstring>
#include <vector>

static std::vector<unsigned char> got;
static OSStatus midiOut (void*, const AudioTimeStamp*, UInt32, const MIDIPacketList* list)
{
    const MIDIPacket* p = &list->packet[0];
    for (UInt32 i = 0; i < list->numPackets; ++i) { got.insert (got.end(), p->data, p->data + p->length); p = MIDIPacketNext (p); }
    return noErr;
}
#define MUST(x) do { const OSStatus s = (x); if (s != noErr) { std::printf ("FAIL: %s returned %d\n", #x, (int) s); return 1; } } while (0)

int main()
{
    AudioComponentDescription d { 'aumi', 'Vat4', 'Pdot', 0, 0 };
    AudioComponent comp = AudioComponentFindNext (nullptr, &d);
    if (comp == nullptr) { std::printf ("FAIL: Audio Unit not found\n"); return 1; }
    AudioUnit au = nullptr;
    MUST (AudioComponentInstanceNew (comp, &au));
    AUMIDIOutputCallbackStruct cb { midiOut, nullptr };
    MUST (AudioUnitSetProperty (au, kAudioUnitProperty_MIDIOutputCallback, kAudioUnitScope_Global, 0, &cb, sizeof (cb)));
    MUST (AudioUnitInitialize (au));

    AudioStreamBasicDescription f {};
    UInt32 size = sizeof (f);
    MUST (AudioUnitGetProperty (au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, &size));
    std::vector<unsigned char> store (sizeof (AudioBufferList) + 16 * sizeof (AudioBuffer));
    auto* abl = reinterpret_cast<AudioBufferList*> (store.data());
    double sampleTime = 0.0;
    auto render = [&] () -> OSStatus
    {
        abl->mNumberBuffers = f.mChannelsPerFrame;
        for (UInt32 i = 0; i < abl->mNumberBuffers; ++i) abl->mBuffers[i] = { 1, (UInt32) (512 * sizeof (float)), nullptr };
        AudioTimeStamp ts {};
        ts.mSampleTime = sampleTime; ts.mFlags = kAudioTimeStampSampleTimeValid;
        sampleTime += 512.0;
        AudioUnitRenderActionFlags flags = 0;
        return AudioUnitRender (au, &flags, &ts, 0, 512, abl);
    };
    MUST (render());

    // Choose slot 9 with the plugin's "Slot" control.
    AudioUnitParameterID ids[64];
    size = sizeof (ids);
    MUST (AudioUnitGetProperty (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids, &size));
    bool found = false;
    for (UInt32 i = 0; i < size / sizeof (AudioUnitParameterID); ++i)
    {
        AudioUnitParameterInfo info {};
        UInt32 n = sizeof (info);
        MUST (AudioUnitGetProperty (au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, ids[i], &info, &n));
        char name[128] {};
        if (info.cfNameString != nullptr) CFStringGetCString (info.cfNameString, name, sizeof (name), kCFStringEncodingUTF8);
        if (std::strcmp (name, "Slot") != 0) continue;
        MUST (AudioUnitSetParameter (au, ids[i], kAudioUnitScope_Global, 0,
                                     info.minValue + (info.maxValue - info.minValue) * 8.0f / 9.0f, 0));
        found = true;
    }
    if (! found) { std::printf ("FAIL: no Slot control\n"); return 1; }
    MUST (render());

    got.clear();
    MUST (MusicDeviceMIDIEvent (au, 0x90, 64, 100, 0));
    MUST (render());
    std::printf ("MIDI out of the Audio Unit:");
    for (auto b : got) std::printf (" %02X", b);
    std::printf ("\n");

    // Walk the messages (all three bytes here): a bend of 8168 (low 7 bits 0x68, high 0x3F) before a note-on, same channel.
    bool bent[16] {};
    int tunedNotes = 0;
    for (size_t i = 0; i + 2 < got.size(); i += 3)
    {
        const int type = got[i] & 0xF0, ch = got[i] & 0x0F;
        if (type == 0xE0 && got[i + 1] == (8168 & 127) && got[i + 2] == (8168 >> 7)) bent[ch] = true;
        if (type == 0x90 && got[i + 2] > 0 && bent[ch]) ++tunedNotes;
    }
    MUST (MusicDeviceMIDIEvent (au, 0x80, 64, 0, 0));
    MUST (render());
    AudioUnitUninitialize (au);
    AudioComponentInstanceDispose (au);
    if (tunedNotes < 1) { std::printf ("FAIL: no pitch bend before a note\n"); return 1; }
    std::printf ("OK: %d notes left the Audio Unit with their pitch bend sent first\n", tunedNotes);
    return 0;
}
