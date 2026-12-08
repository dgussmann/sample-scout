// Sample Scout - how a played MIDI note maps to a playback transposition (in semitones).
#pragma once

namespace ss
{
enum class PitchMode { Keyboard = 0, SongKey = 1 };

// rootMidi: the note the sample actually plays (-1 = unknown); keyPc/keyQuality: the sample's key
// (keyQuality: 1 single note, 2 major, 3 minor). songPc 0..11, songMinor: song scale.
//
// Keyboard: the key you press is the pitch you hear (a Bb key plays the sample on Bb).
// SongKey:  C3 (MIDI 60) plays the sample moved into the song's key by the smallest shift
//           (a minor sample in a major song goes to the relative minor, and vice versa); other keys
//           play relative to that, so swapping samples keeps your MIDI part in key.
// Unpitched samples (drums) play at their own pitch when drumsFixed, else follow the keyboard from C3.
inline double semitoneShift (PitchMode mode, int rootMidi, int keyPc, int keyQuality, int note,
                             int songPc, bool songMinor, int octave, bool drumsFixed)
{
    const double oct = 12.0 * octave;
    if (rootMidi < 0 && keyPc < 0)
        return drumsFixed ? oct : (note - 60) + oct;
    if (mode == PitchMode::Keyboard)
    {
        const int root = rootMidi >= 0 ? rootMidi : 60 + keyPc;
        return (note - root) + oct;
    }
    const int kpc = keyPc >= 0 ? keyPc : ((rootMidi % 12) + 12) % 12;
    int target = songPc;
    if (keyQuality == 3 && ! songMinor) target = songPc + 9;    // relative minor of a major song
    if (keyQuality == 2 && songMinor)   target = songPc + 3;    // relative major of a minor song
    int d = ((target - kpc) % 12 + 12) % 12;
    if (d > 6) d -= 12;                                          // smallest move: -5 .. +6
    return d + (note - 60) + oct;
}
}
