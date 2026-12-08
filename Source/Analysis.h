// Sample Scout - sample analysis (type, root note, chord, loudness). No JUCE dependency so it can be self-tested.
#pragma once
#include <string>
#include <vector>

namespace ss
{
enum Type { Misc = 0, Kick, Snare, Clap, Hat, Cymbal, Perc, Bass808, Bass, Keys, Pad, Lead, Pluck, Synth, Vocal, FX, MLoop, DLoop, NumTypes };
enum Type2 { NoType2 = 0, Chord, Loop };
enum Quality { NoPitch = 0, SingleNote, Major, Minor };

const char* typeName (int t);
const char* noteName (int pitchClass);            // C, C#, D, Eb, ...
std::string keyLabel (int rootPc, int quality);    // "Eb", "Ebm", "Eb (note)" ...

struct Result
{
    int type = Misc, type2 = NoType2;
    int rootMidi = -1;            // the note the audio actually plays (MIDI), -1 if unpitched
    int rootPc = -1;              // its pitch class 0..11
    int keyPc = -1;               // musical key of the sample (from the name when tagged, else from the audio)
    int keyQuality = NoPitch;     // SingleNote (no scale known) / Major / Minor
    float pitchConfidence = 0;
    float lengthSec = 0;          // full file length
    float loudness = -70;         // integrated LUFS of the analysed part
    bool keyFromName = false, typeFromName = false;
    // one-shot vs loop
    int   onsets = -1;            // separate hits in the first ~4 s (-1 = unknown)
    float tailDb = 99;            // level of the file's last 0.4 s relative to its loudness (99 = unknown)
    float windowEndDb = 99;       // level at the end of the analysed first 4 s (relative to loudness)
    float laterDb = 99;           // loudest short reading taken after the first 4 s (relative to loudness)
    int   reattacks = -1;         // times the sound goes silent and then hits loud again after the first 4 s (-1 = unknown)
    bool  isLoop = false;
    float loopScore = 0;          // > 0 means loop; the size says how sure
};

// mono: the start of the file (up to ~4 s), sampleRate, totalLengthSec: whole file length,
// path: full path (file and folder names are used as hints).
// For files longer than the analysed part (all levels RMS dBFS, 99 = unknown):
// tailRmsDb: the last 0.4 s; laterRmsDb: the loudest of a few short readings spread over the rest of the file
Result analyse (const float* mono, int n, double sampleRate, double totalLengthSec, const std::string& path,
                float tailRmsDb = 99, float laterRmsDb = 99, const std::vector<float>* laterReadings = nullptr);
// counts silent -> loud transitions in a sequence of levels (dB relative to loudness), starting from 'start'
int   countReattacks (float start, const std::vector<float>& levelsRel);
// numbers in a name that could be a tempo (60..200), e.g. "137_Em_Sub_Bass" -> 137
std::vector<int> tempoCandidates (const std::string& path);

// One-shot or loop, from the name, folder, length, bar fit, ending and hit count
void  classifyShape (Result&, const std::string& path);
int   bpmFromName (const std::string& path);   // 0 if none

// Individual measurements, exposed for tests
float integratedLoudness (const float* const* ch, int numCh, int n, double sr);
float yinPitchHz (const float* x, int n, double sr, float& confidence);   // median over frames
int   typeFromName (const std::string& path, int& type2);                  // -1 if no keyword
bool  keyFromName (const std::string& fileName, int& rootPc, int& quality);
int   bareNoteFromName (const std::string& fileName);                      // "808 20 E" -> 4, -1 if none
bool  isDrumType (int type);
// audio Ableton Live made itself: recordings, freezes, consolidations, processed and imported copies in project folders
bool  isAbletonCreated (const std::string& path);
// Re-apply the file-name rules to a stored result (used when the rules improve, without re-reading audio)
// returns true when the result can't be refreshed from the name alone and the audio should be analysed again
bool  refreshFromName (Result&, const std::string& path);
}
