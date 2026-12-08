// Sample Scout self-test: analysis against synthetic sounds with known answers.
#include "Analysis.h"
#include "PitchMap.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace ss;
static int failures = 0;
static void check (bool ok, const std::string& name, const std::string& got)
{
    std::printf ("%s  %-56s %s\n", ok ? "PASS" : "FAIL", name.c_str(), got.c_str());
    if (! ok) ++failures;
}
constexpr double SR = 44100, PI = 3.14159265358979;
static double hz (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }
static std::vector<float> tone (std::vector<int> notes, double len, double attack, double decayT, int harmonics = 8)
{
    std::vector<float> v ((size_t) (len * SR), 0.0f);
    for (int nt : notes)
        for (int h = 1; h <= harmonics; ++h)
        {
            const double f = hz (nt) * h; if (f > SR / 2.2) break;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = i / SR;
                const double env = std::min (1.0, t / std::max (1e-4, attack)) * std::exp (-t / decayT);
                v[i] += (float) (0.25 / h * env * std::sin (2 * PI * f * t + h));
            }
        }
    return v;
}
static std::string describe (const Result& r)
{
    char b[160];
    std::snprintf (b, sizeof b, "%s/%s key=%s root=%d conf=%.2f %.1fLUFS", typeName (r.type), r.type2 == Chord ? "CHORD" : (r.type2 == Loop ? "LOOP" : "-"),
                   keyLabel (r.keyPc, r.keyQuality).c_str(), r.rootMidi, r.pitchConfidence, r.loudness);
    return b;
}
static Result run (const std::vector<float>& v, const std::string& name)
{
    return analyse (v.data(), (int) v.size(), SR, v.size() / SR, "/Samples/Test/" + name);
}

int main()
{
    std::printf ("Sample Scout self-test\n\n");
    std::mt19937 rng (3); std::normal_distribution<float> nd (0, 0.3f);

    for (int note : { 39, 45, 57, 63, 70, 76 })   // Eb2 A2 A3 Eb4 Bb4 E5
    {
        auto r = run (tone ({ note }, 1.2, 0.002, 0.5), "untitled.wav");
        check (r.rootMidi == note && r.keyQuality == SingleNote, std::string ("Single note ") + noteName (note % 12) + std::to_string (note / 12 - 1) + " detected", describe (r));
    }
    {
        auto r = run (tone ({ 60, 64, 67 }, 2.0, 0.005, 1.0), "untitled2.wav");
        check (r.keyPc == 0 && r.keyQuality == Major, "C major triad -> C (chord)", describe (r));
        r = run (tone ({ 57, 60, 64 }, 2.0, 0.005, 1.0), "untitled3.wav");
        check (r.keyPc == 9 && r.keyQuality == Minor, "A minor triad -> Am (chord)", describe (r));
        r = run (tone ({ 51, 54, 58 }, 2.0, 0.005, 1.0), "untitled4.wav");
        check (r.keyPc == 3 && r.keyQuality == Minor, "Eb minor triad -> Ebm (chord)", describe (r));
        r = run (tone ({ 55, 59, 62 }, 2.0, 0.4, 3.0), "untitled5.wav");
        check (r.keyPc == 7 && r.keyQuality == Major && r.type == Pad, "Slow G major chord -> PAD, G", describe (r));
    }
    {   // a D note in a file named "Gm": plays D, labelled G minor
        auto r = analyse (tone ({ 62 }, 1.0, 0.002, 0.4).data(), (int) (SR * 1.0), SR, 1.0, "/S/Mallet_Gm_1.wav");
        check (r.rootMidi == 62 && r.keyPc == 7 && r.keyQuality == Minor, "Named Gm, audio D: note D kept, key Gm", describe (r));
    }
    {   // kick: fast pitch sweep 150 -> 45 Hz, 300 ms
        std::vector<float> v ((size_t) (0.5 * SR)); double ph = 0;
        for (size_t i = 0; i < v.size(); ++i) { const double t = i / SR; const double f = 45 + 105 * std::exp (-t / 0.03); ph += 2 * PI * f / SR; v[i] = (float) (0.9 * std::sin (ph) * std::exp (-t / 0.12)); }
        auto r = run (v, "untitled_a.wav");
        check (r.type == Kick && r.keyQuality == NoPitch, "Synth kick (no name) -> KICK", describe (r));
    }
    {   // hat: high-passed noise, 80 ms
        std::vector<float> v ((size_t) (0.15 * SR)); float prev = 0, hp = 0;
        for (size_t i = 0; i < v.size(); ++i) { const float n = nd (rng); hp = 0.85f * (hp + n - prev); prev = n; v[i] = (float) (hp * std::exp (-(i / SR) / 0.03)); }
        auto r = run (v, "untitled_b.wav");
        check (r.type == Hat, "High noise burst (no name) -> HAT", describe (r));
    }
    {   // snare: 190 Hz tone + band noise, 200 ms
        std::vector<float> v ((size_t) (0.4 * SR)); float lp = 0;
        for (size_t i = 0; i < v.size(); ++i) { const double t = i / SR; lp += 0.5f * (nd (rng) - lp); v[i] = (float) ((0.3 * std::sin (2 * PI * 190 * t) * std::exp (-t / 0.05)) + 0.7 * lp * std::exp (-t / 0.09)); }
        auto r = run (v, "untitled_c.wav");
        check (r.type == Snare, "Tone + noise burst (no name) -> SNARE", describe (r));
    }
    {   // 808: G1 sine with a short pitch drop, 1.5 s
        std::vector<float> v ((size_t) (1.6 * SR)); double ph = 0;
        for (size_t i = 0; i < v.size(); ++i) { const double t = i / SR; const double f = hz (31) * (1 + 0.5 * std::exp (-t / 0.02)); ph += 2 * PI * f / SR; v[i] = (float) (0.8 * std::tanh (1.5 * std::sin (ph)) * std::exp (-t / 0.8)); }
        auto r = run (v, "untitled_d.wav");
        check (r.type == Bass808 && r.rootPc == 7, "Long G1 sub (no name) -> 808 in G", describe (r));
    }
    {   // filenames
        int t2 = 0;
        struct N { const char* path; int type; };
        const N cases[] = { { "/S/Kicks/Kick_Hard_01.wav", Kick }, { "/S/Sample Agency - Rage Hybrid Trap/808 - Diablo.wav", Bass808 },
                            { "/S/Pack/Drums/Hats/OH_02.wav", Hat }, { "/S/Pack/Vox/Chop 5.wav", Vocal }, { "/S/x/Snare Tight.aif", Snare },
                            { "/S/x/Clap_03.wav", Clap }, { "/S/x/Riser 8 bar.wav", FX }, { "/S/x/Top Loop 140.wav", DLoop },
                            { "/S/x/Piano Chord Am.wav", Keys }, { "/S/x/Melody Loop Cm 140bpm.wav", MLoop }, { "/S/x/Shaker 1.wav", Perc },
                            { "/S/TR-808_/808 LT 1.wav", Perc }, { "/S/808kit2/808 mid conga.wav", Perc }, { "/S/x/808 Clap 2.wav", Clap },
                            { "/S/Abletunes - 808/Abletunes - 808 20 E.wav", Bass808 }, { "/S/x/BD 808 Long.wav", Kick }, { "/S/Recordings/17-Audio 0008 [2025-05-19 130808].wav", -1 }, { "/S/x/808s Hard.wav", Bass808 }, { "/S/Cure Audio/Synth Oneshots/CA_MT_SY_SHOT_VIOINRUN_Fmaj.wav", Synth } };
        for (auto& c : cases)
        {
            const int t = typeFromName (c.path, t2);
            check (t == c.type, std::string ("Name: ") + c.path, t >= 0 ? typeName (t) : "none");
        }
        int pc = -1, q = 0;
        struct K { const char* name; int pc; int q; bool found; };
        const K keys[] = { { "Piano Chord Am.wav", 9, Minor, true }, { "Bass_C#min_140.wav", 1, Minor, true }, { "Lead F# Major.wav", 6, Major, true },
                           { "Melody Loop Ebm 140bpm.wav", 3, Minor, true }, { "Kick_A_01.wav", 0, 0, false }, { "Big Bass 01.wav", 0, 0, false },
                           { "Pad Gb maj.wav", 6, Major, true }, { "Bells Bbm.wav", 10, Minor, true } };
        for (auto& k : keys)
        {
            const bool f = keyFromName (k.name, pc, q);
            const bool ok = f == k.found && (! f || (pc == k.pc && q == k.q));
            check (ok, std::string ("Key tag: ") + k.name, f ? keyLabel (pc, q) : "none");
        }
    }
    {   // one-shot vs loop
        auto beatLoop = [&] (double len, double bpm)
        {
            std::vector<float> v ((size_t) (len * SR)); const double beat = 60.0 / bpm;
            for (size_t i = 0; i < v.size(); ++i) { const double t = std::fmod (i / SR, beat / 2); v[i] = (float) (0.6 * std::sin (2 * PI * 60 * t) * std::exp (-t / 0.05) + 0.1 * nd (rng) * std::exp (-t / 0.02)); }
            return v;
        };
        auto shape = [&] (const std::vector<float>& v, const std::string& name, double totalLen = -1)
        {
            const double tl = totalLen > 0 ? totalLen : v.size() / SR;
            return analyse (v.data(), (int) std::min<size_t> (v.size(), (size_t) (SR * 4)), SR, tl, "/S/Pack/" + name, -14.0f);
        };
        auto c = [] (bool want, const Result& r, const std::string& n) { char b[64]; std::snprintf (b, sizeof b, "%s (score %.1f, %d hits)", r.isLoop ? "LOOP" : "ONE-SHOT", r.loopScore, r.onsets); check (r.isLoop == want, n, b); };
        c (false, run (tone ({ 36 }, 0.5, 0.001, 0.1), "Kick_01.wav"), "Kick_01 (0.5 s) -> one-shot");
        c (true, shape (beatLoop (6.857, 140), "Drum Loop 140bpm.wav"), "Drum Loop 140bpm (4 bars) -> loop");
        c (true, shape (beatLoop (8.0, 120), "untitled_x.wav"), "Unnamed 8 s, steady hits, ends loud -> loop");
        c (false, run (tone ({ 55, 59, 62 }, 3.0, 0.3, 0.5), "untitled_y.wav"), "Unnamed 3 s chord fading out -> one-shot");
        c (true, shape (beatLoop (7.619, 126), "SHV - C minor - 126 BPM - Percussion 7.wav"), "126 BPM percussion, 4 bars -> loop");
        c (false, shape (beatLoop (2.0, 120), "Snare One Shot 3.wav"), "'One Shot' in the name -> one-shot");
        auto sustain = [&] (double len)
        {   // a distorted G1 sub that is still ringing when the file ends
            std::vector<float> v ((size_t) (len * SR)); double ph = 0;
            for (size_t i = 0; i < v.size(); ++i) { const double t = i / SR; ph += 2 * PI * hz (31) * (1 + 0.5 * std::exp (-t / 0.02)) / SR; v[i] = (float) (0.8 * std::tanh (2.0 * std::sin (ph)) * std::exp (-t / 6.0)); }
            return v;
        };
        // like the plug-in: first 4 s analysed, plus the last 0.4 s and a few readings spread over the rest
        auto full = [&] (const std::vector<float>& v, const std::string& name)
        {
            auto rms = [&] (size_t from, size_t len) { double e = 0; for (size_t i = from; i < from + len && i < v.size(); ++i) e += (double) v[i] * v[i]; return (float) (10 * std::log10 (e / std::max<size_t> (1, len) + 1e-12)); };
            const double L = v.size() / SR;
            float tail = 99, later = 99;
            if (L > 4.05) { const size_t k = (size_t) std::min (SR * 0.4, v.size() / 5.0); tail = rms (v.size() - k, k); }
            std::vector<float> rd;
            if (L > 4.5) { later = -200; for (int p = 0; p < 24; ++p) { const double t0 = 4.0 + (L - 4.4 - 0.1) * p / 23.0; rd.push_back (rms ((size_t) (t0 * SR), (size_t) (0.1 * SR))); later = std::max (later, rd.back()); } }
            return analyse (v.data(), (int) std::min<size_t> (v.size(), (size_t) (SR * 4)), SR, L, "/S/Pack/" + name, tail, later, &rd);
        };
        auto hits808 = [&] (double len, int n)
        {   // n separate 808 hits with silence between them
            std::vector<float> v ((size_t) (len * SR), 0.0f);
            for (int h = 0; h < n; ++h)
            {
                const size_t s0 = (size_t) ((0.5 + h * len / n) * SR); double ph = 0;
                for (size_t i = 0; i < (size_t) (1.4 * SR) && s0 + i < v.size(); ++i)
                { const double t = i / SR; ph += 2 * PI * hz (28) / SR; v[s0 + i] = (float) (0.8 * std::tanh (2 * std::sin (ph)) * std::exp (-t / 0.5)); }
            }
            return v;
        };
        c (true, full (hits808 (8 * 240.0 / 137, 4), "137_Em_Sub_Bass.wav"), "137_Em_Sub_Bass: 4 hits, exactly 8 bars at 137 -> loop");
        c (true, full (hits808 (14.0, 4), "untitled_subs.wav"), "Unnamed: 808 hits that stop and start again -> loop");
        {   // a 14.8 s bounce full of 808 hits, already typed 808 by an older version
            auto v = beatLoop (14.84, 96);
            auto r = full (v, "17-Audio 0008 [2025-05-19 130808].wav");
            c (true, r, "17-Audio 0008 [..130808] (14.8 s of hits) -> loop");
            r.type = Bass808; classifyShape (r, "/S/Pack/17-Audio 0008 [2025-05-19 130808].wav");
            c (true, r, "  ...still a loop even when typed 808");
        }
        {   // 43.5 s of separate bass hits with silence between (e.g. "73 - Electric Dub Bass - ...")
            std::vector<float> v ((size_t) (43.5 * SR), 0.0f);
            for (double st : { 1.0, 3.0, 7.0, 10.0, 14.0, 17.0, 21.0, 24.0, 28.0, 31.0, 35.0, 38.0, 41.0 })
            { double ph = 0; for (size_t i = 0; i < (size_t) (1.2 * SR); ++i) { const double t = i / SR; ph += 2 * PI * hz (30) / SR; const size_t k = (size_t) (st * SR) + i; if (k < v.size()) v[k] = (float) (0.8 * std::sin (ph) * std::exp (-t / 0.3)); } }
            c (true, full (v, "73 - Electric Dub Bass - Electric House Bass - Synth Sub Bass.wav"), "43.5 s of separate bass hits with gaps -> loop");
        }
        {   // a 1.43 s DAW recording with several 808 notes
            std::vector<float> v ((size_t) (1.43 * SR), 0.0f);
            for (double st : { 0.0, 0.25, 0.55, 0.9, 1.1 })
            { double ph = 0; for (size_t i = 0; i < (size_t) (0.22 * SR); ++i) { const double t = i / SR; ph += 2 * PI * hz (30) / SR; const size_t k = (size_t) (st * SR) + i; if (k < v.size()) v[k] = (float) (0.8 * std::tanh (2 * std::sin (ph)) * std::exp (-t / 0.15)); } }
            c (true, full (v, "16-Audio 0004 [2025-11-06 191556].wav"), "16-Audio 0004 [..] 1.43 s, 5 notes -> loop");
        }
        c (false, full (sustain (8.0), "808 - Diablo.wav"), "808 ringing for 8 s (named 808), full file -> one-shot");
        c (false, full (sustain (6.0), "808 Long 140.wav"), "808 'Long 140' ringing 6 s (not whole bars) -> one-shot");
        c (false, shape (sustain (8.0), "808 - Diablo.wav", 8.0), "808 ringing for 8 s (named 808) -> one-shot");
        c (false, shape (sustain (8.0), "untitled_long.wav", 8.0), "Unnamed 8 s sustained sub -> one-shot");
        c (true, shape (sustain (4.0), "Sub Bass 120 BPM D.wav", 4.0), "Sub named 120 BPM, exactly 2 bars long -> loop (tempo-synced)");
        check (bpmFromName ("/S/Melody Loop Cm 140bpm.wav") == 140 && bpmFromName ("/S/SHV - 126 BPM - x.wav") == 126 && bpmFromName ("/S/Kick 808.wav") == 0,
               "BPM read from names (140bpm, 126 BPM, none)", "");
    }
    {   // Ableton-made audio
        struct A { const char* p; bool ableton; };
        const A as[] = {
            { "/Volumes/SAN DISK/Samples/My Beat Project/Samples/Recorded/16-Audio 0004 [2025-11-06 191556].wav", true },
            { "/Volumes/SAN DISK/Samples/Dub Pack 27/Ableton/Dub Project/Samples/Imported/HiHat_Combo_1.wav", true },
            { "/Users/me/Music/Ableton/Song Project/Samples/Processed/Freeze/Freeze 3-Bass.wav", true },
            { "/Users/me/Music/Ableton/Song Project/Samples/Processed/Consolidate/Bass [2025-01-01 101010].wav", true },
            { "/Users/me/Music/Ableton/Live Recordings/2025-02-03 Session/Samples/x.wav", true },
            { "/Volumes/SAN DISK/Samples/Loose/17-Audio 0008 [2025-05-19 130808].wav", true },
            { "/Volumes/SAN DISK/Samples/Kercha - FRAGMENTS/KR_FS_Synth One Shots/KR_FS_Synth_Keys_Fm.wav", false },
            { "/Volumes/SAN DISK/Samples/Audio Samples/Kick 1-Audio Hard.wav", false },
            { "/Volumes/SAN DISK/Samples/Sample Agency - Rage Hybrid Trap/808 - Diablo.wav", false } };
        for (auto& a : as)
        {
            const bool got = isAbletonCreated (a.p);
            check (got == a.ableton, std::string ("Ableton-made: ") + std::string (a.p).substr (std::string (a.p).find_last_of ('/') + 1), got ? "Ableton" : "3rd party");
        }
    }
    {   // bare note letters at the end of names
        struct B { const char* n; int pc; };
        const B bs[] = { { "Abletunes - 808 20 E.wav", 4 }, { "[Dr. Ushuu] - Avant - Sub Shot 10 - D.wav", 2 }, { "Bass_F#.wav", 6 },
                         { "808L_D2.wav", -1 }, { "Snare.wav", -1 }, { "E.wav", -1 }, { "Lead Eb.wav", 3 } };
        for (auto& b : bs) { const int pc = bareNoteFromName (b.n); check (pc == b.pc, std::string ("Bare note: ") + b.n, pc >= 0 ? noteName (pc) : "none"); }
    }
    {   // loudness: 997 Hz sine 0 dBFS in one channel = -3.01 LUFS
        std::vector<float> s ((size_t) (3 * 48000)), z (s.size(), 0.0f);
        for (size_t i = 0; i < s.size(); ++i) s[i] = (float) std::sin (2 * PI * 997 * i / 48000.0);
        const float* ch[2] { s.data(), z.data() };
        const float l = integratedLoudness (ch, 2, (int) s.size(), 48000);
        char b[32]; std::snprintf (b, sizeof b, "%.2f LUFS", l);
        check (std::fabs (l + 3.01f) < 0.05f, "Loudness of reference tone (-3.01 LUFS)", b);
    }
    {   // pitch mapping
        auto sh = [] (PitchMode m, int root, int kpc, int kq, int note, int song, bool minor) { return semitoneShift (m, root, kpc, kq, note, song, minor, 0, true); };
        auto c = [] (double v, double want, const char* name) { check (std::fabs (v - want) < 1e-9, name, std::to_string ((int) v)); };
        c (sh (PitchMode::Keyboard, 63, 3, SingleNote, 63, 0, false), 0, "Keyboard: Eb sample, Eb key = original pitch");
        c (sh (PitchMode::Keyboard, 63, 3, SingleNote, 70, 0, false), 7, "Keyboard: Eb sample, Bb key = +7 st");
        c (sh (PitchMode::Keyboard, 62, 7, Minor, 62, 0, false), 0, "Keyboard: D note labelled Gm plays D on the D key");
        c (sh (PitchMode::SongKey, -1, 2, Minor, 60, 3, true), 1, "Song key Ebm: Dm sample, C3 = +1 st");
        c (sh (PitchMode::SongKey, -1, 10, Minor, 62, 3, true), 7, "Song key Ebm: Bbm sample (+5), D3 = +7 st");
        c (sh (PitchMode::SongKey, -1, 9, Minor, 60, 0, false), 0, "Song key C major: Am sample stays (relative minor)");
        c (sh (PitchMode::SongKey, -1, 6, Major, 60, 3, true), 0, "Song key Ebm: F# major sample stays (relative major)");
        c (sh (PitchMode::Keyboard, -1, -1, NoPitch, 72, 0, false), 0, "Drum (no pitch): any key plays original");
    }

    std::printf ("\n%s (%d failure%s)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
