// Vates IV: the factory tables (the 10 slots of a new plugin), rebuilt from music theory. Plain C++17.
//
// The Bard Quartet manual lists its factory slots by name only. These are my versions (see the README, "Factory
// tables"). Where the manual names a tuning without giving its values, the cents below are a musical guess.
//
// Chord slots: channel 1 plays the melody scale, channel 2 the chord's root (an octave down), channels 3 and 4 its
// third and fifth, so one held note gives a four-voice chord and turning Harmony plays the progression.
// Bank slots: every channel plays the same scale, one scale (or tuning) per harmony.

#include "vates/Types.h"

#include <initializer_list>

namespace vates
{
namespace
{
    uint16_t mask (std::initializer_list<int> pcs)
    {
        unsigned m = 0;
        for (int p : pcs) m |= 1u << mod12 (p);
        return (uint16_t) m;
    }

    // Harmony h of a chord slot: melody scale (heard), chord tones (pitch classes).
    void chord (Slot& s, int h, uint16_t melody, int root, int third, int fifth)
    {
        s.cell[0][h].scale = melody;
        s.cell[1][h].scale = (uint16_t) (1u << mod12 (root));
        s.cell[1][h].octave = -1;
        s.cell[2][h].scale = (uint16_t) (1u << mod12 (third));
        s.cell[3][h].scale = (uint16_t) (1u << mod12 (fifth));
    }

    // The degrees of a 7-note scale: harmonies 1-7 = degrees I-VII, harmony 8 = I again.
    Slot degrees (const int (&sc)[7])
    {
        Slot s;
        uint16_t m = 0;
        for (int p : sc) m |= (uint16_t) (1u << p);
        for (int h = 0; h < kHarmonies; ++h)
        {
            const int d = h % 7;
            chord (s, h, m, sc[d], sc[(d + 2) % 7], sc[(d + 4) % 7]);
        }
        return s;
    }

    // Harmony h of a bank slot: the same scale (and tuning, cents per pitch class C..B) on all four channels.
    void bank (Slot& s, int h, uint16_t m, const int (&cents)[12])
    {
        for (int k = 0; k < kChannels; ++k)
        {
            s.cell[k][h].scale = m;
            for (int i = 0; i < 12; ++i) s.cell[k][h].micro[i] = (int8_t) cents[i];
        }
    }
    void bank (Slot& s, int h, uint16_t m)
    {
        static const int flat[12] {};
        bank (s, h, m, flat);
    }

    // Harmony h of a slot of major (or minor) triads on root r, with the major (minor) scale on r as melody.
    void triad (Slot& s, int h, int r, bool minor)
    {
        const uint16_t melody = minor ? mask ({ r, r + 2, r + 3, r + 5, r + 7, r + 8, r + 10 })
                                      : mask ({ r, r + 2, r + 4, r + 5, r + 7, r + 9, r + 11 });
        chord (s, h, melody, r, r + (minor ? 3 : 4), r + 7);
    }

    const int kMajor[7]         { 0, 2, 4, 5, 7, 9, 11 };
    const int kHarmonicMinor[7] { 0, 2, 3, 5, 7, 8, 11 };
    const int kMelodicMinor[7]  { 0, 2, 3, 5, 7, 9, 11 };
}

Slot defaultSlot() { return degrees (kMajor); }

const char* factoryName (int i)
{
    static const char* names[kSlots] = {
        "Diatonic major degrees", "Harmonic minor degrees", "Melodic minor degrees", "Circle of fifths",
        "Chromatic progression", "Messiaen mode 2", "Bank: modes", "Bank: scales", "Bank: microtuned", "Blank" };
    return (i >= 0 && i < kSlots) ? names[i] : "";
}

Slot factorySlot (int i)
{
    Slot s;
    switch (i)
    {
        case 0: return degrees (kMajor);
        case 1: return degrees (kHarmonicMinor);
        case 2: return degrees (kMelodicMinor);
        case 3: for (int h = 0; h < kHarmonies; ++h) triad (s, h, 7 * h, false); return s;          // C G D A E B F# C#
        case 4: for (int h = 0; h < kHarmonies; ++h) triad (s, h, h, false); return s;              // C C# D ... G
        case 5:                                                                                     // Messiaen mode 2
        {
            // The octatonic scale C Db Eb E F# G A Bb as melody; its four major triads (C Eb F# A), then its four
            // minor triads on the same roots.
            const uint16_t m2 = mask ({ 0, 1, 3, 4, 6, 7, 9, 10 });
            for (int h = 0; h < kHarmonies; ++h)
            {
                const int r = 3 * (h % 4);
                chord (s, h, m2, r, r + (h < 4 ? 4 : 3), r + 7);
            }
            return s;
        }
        case 6:                                                                                     // the modes
            bank (s, 0, mask ({ 0, 2, 4, 5, 7, 9, 11 }));   // Ionian
            bank (s, 1, mask ({ 0, 2, 3, 5, 7, 9, 10 }));   // Dorian
            bank (s, 2, mask ({ 0, 1, 3, 5, 7, 8, 10 }));   // Phrygian
            bank (s, 3, mask ({ 0, 2, 4, 6, 7, 9, 11 }));   // Lydian
            bank (s, 4, mask ({ 0, 2, 4, 5, 7, 9, 10 }));   // Mixolydian
            bank (s, 5, mask ({ 0, 2, 3, 5, 7, 8, 10 }));   // Aeolian
            bank (s, 6, mask ({ 0, 1, 3, 5, 6, 8, 10 }));   // Locrian
            bank (s, 7, mask ({ 0, 1, 3, 4, 6, 8, 10 }));   // Super Locrian (altered)
            return s;
        case 7:                                                                                     // other scales
            bank (s, 0, mask ({ 0, 2, 4, 6, 8, 10 }));          // whole tone
            bank (s, 1, mask ({ 0, 2, 3, 5, 6, 8, 9, 11 }));    // diminished (whole-half)
            bank (s, 2, mask ({ 0, 3, 5, 6, 7, 10 }));          // blues
            bank (s, 3, mask ({ 0, 3, 5, 7, 10 }));             // minor pentatonic
            bank (s, 4, mask ({ 0, 2, 4, 7, 9 }));              // major pentatonic
            bank (s, 5, mask ({ 0, 1, 4, 5, 7, 8, 11 }));       // Arabic (double harmonic)
            bank (s, 6, mask ({ 0, 2, 3, 6, 7, 8, 11 }));       // Hungarian minor
            bank (s, 7, mask ({ 0, 2, 3, 6, 7, 8, 10 }));       // Gypsy
            return s;
        case 8:                                                                                     // microtuned
        {
            //                     C    C#   D    D#   E    F    F#   G    G#   A    A#   B
            const int just[12]   { 0,   12,  4,   16, -14,  -2, -10,  2,   14, -16,  18, -12 };   // 5-limit just
            const int slendro[12]{ 0,   0,   40,  0,   0,  -20,  0,   20,  0,   0,  -40,  0 };     // guess
            const int pelog[12]  { 0,   20,  0,  -30,  0,   40,  0,  -30, -20,  0,  -50,  0 };     // guess
            const int bayati[12] { 0,   0,  -50,  0,   0,   0,   0,   0,   0,   0,   0,   0 };     // D half flat
            const int hijaz[12]  { 0,   20,  0,   0,  -15,  0,   0,   0,   0,   0,   0,   0 };     // guess
            const int nahawand[12]{0,   0,   0,  -10,  0,   0,   0,   0,  -10,  0,   0,   0 };     // guess
            const int bastan[12] { 0,   0,  -50,  0,   0,   0,   0,   0,   0,   0,   0,  -50 };    // guess
            const int broken[12] { 7,  -18,  13,  -9,  22, -14,  17,  -6, -23,  11, -16,  19 };    // "broken piano": guess
            bank (s, 0, 0xFFF, just);
            bank (s, 1, mask ({ 0, 2, 5, 7, 10 }), slendro);
            bank (s, 2, mask ({ 0, 1, 3, 5, 7, 8, 10 }), pelog);
            bank (s, 3, mask ({ 0, 2, 3, 5, 7, 8, 10 }), bayati);
            bank (s, 4, mask ({ 0, 1, 4, 5, 7, 8, 10 }), hijaz);
            bank (s, 5, mask ({ 0, 2, 3, 5, 7, 8, 11 }), nahawand);
            bank (s, 6, mask ({ 0, 2, 3, 5, 6, 9, 10, 11 }), bastan);
            bank (s, 7, 0xFFF, broken);
            return s;
        }
        default: return s;                                                                         // Blank
    }
}
}
