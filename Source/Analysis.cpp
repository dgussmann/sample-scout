#include "Analysis.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace ss
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

const char* kTypeNames[NumTypes] = { "MISC", "KICK", "SNARE", "CLAP", "HAT", "CYMBAL", "PERC", "808", "BASS",
                                     "KEYS", "PAD", "LEAD", "PLUCK", "SYNTH", "VOCAL", "FX", "M.LOOP", "D.LOOP" };
const char* kNotes[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

void fft (std::vector<std::complex<float>>& a)
{
    const int n = (int) a.size();
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[(size_t) i], a[(size_t) j]);
    }
    for (int len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * kPi / len;
        const std::complex<float> wl ((float) std::cos (ang), (float) std::sin (ang));
        for (int i = 0; i < n; i += len)
        {
            std::complex<float> w (1, 0);
            for (int k = 0; k < len / 2; ++k)
            {
                auto u = a[(size_t) (i + k)], v = a[(size_t) (i + k + len / 2)] * w;
                a[(size_t) (i + k)] = u + v; a[(size_t) (i + k + len / 2)] = u - v;
                w *= wl;
            }
        }
    }
}

std::string lower (std::string s)
{
    for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
    return s;
}

// split into alphanumeric tokens, also splitting letter/digit boundaries ("kick01" -> kick, 01)
std::vector<std::string> tokens (const std::string& s)
{
    std::vector<std::string> out; std::string cur;
    auto flush = [&] { if (! cur.empty()) out.push_back (cur); cur.clear(); };
    for (size_t i = 0; i < s.size(); ++i)
    {
        const unsigned char c = (unsigned char) s[i];
        if (std::isalnum (c))
        {
            if (! cur.empty() && (std::isdigit (c) != 0) != (std::isdigit ((unsigned char) cur.back()) != 0)) flush();
            cur.push_back ((char) std::tolower (c));
        }
        else flush();
    }
    flush();
    return out;
}

struct Biquad
{
    double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
    float tick (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
};
} // namespace

bool isAbletonCreated (const std::string& path)
{
    const std::string p = lower (path);
    // inside an Ableton project's sample folders, or Live's own recordings folder
    for (auto k : { "/samples/recorded/", "/samples/processed/", "/samples/imported/", "/samples/freeze/", "/samples/consolidate",
                    "/live recordings/", "/samples/collected/" })
        if (p.find (k) != std::string::npos) return true;
    // file names Live gives its own audio
    std::string file = path;
    const auto slash = path.find_last_of ("/\\");
    if (slash != std::string::npos) file = path.substr (slash + 1);
    const std::string f = lower (file);
    if (f.rfind ("freeze ", 0) == 0 || f.rfind ("consolidate", 0) == 0 || f.rfind ("crop ", 0) == 0 || f.rfind ("reverse ", 0) == 0) return true;
    // "16-Audio 0004 [2025-11-06 191556].wav", "3-Audio [2024-01-02 101010].aif", "2-1-Audio 0001.wav"
    const auto a = f.find ("-audio");
    if (a != std::string::npos && a > 0 && std::isdigit ((unsigned char) f[a - 1]))
    {
        const auto br = f.find ('[', a);
        if (br != std::string::npos && br + 11 < f.size() && std::isdigit ((unsigned char) f[br + 1]) && f[br + 5] == '-') return true;
        size_t i = a + 6; while (i < f.size() && f[i] == ' ') ++i;
        size_t j = i; while (j < f.size() && std::isdigit ((unsigned char) f[j])) ++j;
        if (j - i == 4) return true;
    }
    return false;
}

bool isDrumType (int t)
{
    return t == Kick || t == Snare || t == Clap || t == Hat || t == Cymbal || t == Perc || t == DLoop;
}

int bareNoteFromName (const std::string& fileName)
{
    // a lone note letter (optionally with # or b) as the LAST word of the name: "Sub Shot 10 - D", "808 20 E", "Bass_F#"
    std::string s = fileName;
    const auto slash = s.find_last_of ("/\\");
    if (slash != std::string::npos) s = s.substr (slash + 1);
    const auto dot = s.find_last_of ('.');
    if (dot != std::string::npos) s = s.substr (0, dot);
    while (! s.empty() && (s.back() == ' ' || s.back() == '_' || s.back() == '-' || s.back() == ')')) s.pop_back();
    if (s.empty()) return -1;
    size_t start = s.size();
    while (start > 0 && std::isalnum ((unsigned char) s[start - 1]) == 0 && s[start - 1] != '#') break;
    while (start > 0 && (std::isalpha ((unsigned char) s[start - 1]) || s[start - 1] == '#')) --start;
    const std::string w = s.substr (start);
    if (start > 0 && std::isdigit ((unsigned char) s[start - 1])) return -1;     // "D2" style sample numbering is not a key
    if (w.empty() || w.size() > 2 || w[0] < 'A' || w[0] > 'G') return -1;
    const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };
    int pc = base[w[0] - 'A'];
    if (w.size() == 2) { if (w[1] == '#') ++pc; else if (w[1] == 'b') --pc; else return -1; }
    if (start == 0) return -1;                                                   // the name must have other words too
    return ((pc % 12) + 12) % 12;
}

int countReattacks (float start, const std::vector<float>& rel)
{
    int n = 0; bool silent = start < -40;
    for (float v : rel)
    {
        if (v < -40) silent = true;
        else if (v > -20 && silent) { ++n; silent = false; }
    }
    return n;
}

std::vector<int> tempoCandidates (const std::string& path)
{
    std::string file = path;
    const auto slash = path.find_last_of ("/\\");
    if (slash != std::string::npos) file = path.substr (slash + 1);
    const auto dot = file.find_last_of ('.');
    if (dot != std::string::npos) file = file.substr (0, dot);
    std::vector<int> out;
    for (auto& t : tokens (file))
        if (! t.empty() && std::isdigit ((unsigned char) t[0]) && t.size() <= 3)
        {
            const int v = std::atoi (t.c_str());
            if (v >= 60 && v <= 200) out.push_back (v);
        }
    return out;
}

int bpmFromName (const std::string& path)
{
    // "140bpm", "140 BPM", "bpm140", "_140_" right next to "bpm" ... in the file name or its folder
    const std::string low = lower (path);
    for (size_t p = low.find ("bpm"); p != std::string::npos; p = low.find ("bpm", p + 3))
    {
        size_t i = p; while (i > 0 && (low[i - 1] == ' ' || low[i - 1] == '_' || low[i - 1] == '-')) --i;
        size_t j = i; while (j > 0 && std::isdigit ((unsigned char) low[j - 1])) --j;
        if (j < i) { const int v = std::atoi (low.substr (j, i - j).c_str()); if (v >= 55 && v <= 210) return v; }
        size_t k = p + 3; while (k < low.size() && (low[k] == ' ' || low[k] == '_' || low[k] == '-')) ++k;
        size_t e = k; while (e < low.size() && std::isdigit ((unsigned char) low[e])) ++e;
        if (e > k) { const int v = std::atoi (low.substr (k, e - k).c_str()); if (v >= 55 && v <= 210) return v; }
    }
    return 0;
}

void classifyShape (Result& r, const std::string& path)
{
    std::string file = path, folder;
    const auto slash = path.find_last_of ("/\\");
    if (slash != std::string::npos) { file = path.substr (slash + 1); folder = path.substr (0, slash); }
    const auto fslash = folder.find_last_of ("/\\");
    const std::string parent = fslash == std::string::npos ? folder : folder.substr (fslash + 1);
    const auto ft = tokens (file), pt = tokens (parent);
    const std::string fl = lower (file), pl = lower (parent);
    auto has = [] (const std::vector<std::string>& t, std::initializer_list<const char*> w) { for (auto& x : t) for (auto k : w) if (x == k) return true; return false; };
    auto contains = [] (const std::string& s, std::initializer_list<const char*> w) { for (auto k : w) if (s.find (k) != std::string::npos) return true; return false; };

    float score = 0;
    // 1. name and folder
    const bool loopWord = has (ft, { "loop", "loops", "lp", "groove", "grooves", "break", "breaks", "beat", "beats", "riff", "phrase", "progression", "prog", "melody", "top" })
                          || contains (fl, { "loop", "groove", "break" });
    const bool shotWord = has (ft, { "shot", "shots", "oneshot", "oneshots", "hit", "hits", "single", "os", "stab", "stabs", "one" })
                          || contains (fl, { "one shot", "one-shot", "oneshot", "one_shot" });
    if (loopWord) score += 3;
    if (shotWord) score -= 3;
    if (contains (pl, { "loop", "groove", "break" })) score += 1.5f;
    if (contains (pl, { "one shot", "one-shot", "oneshot", "one_shot", "shots", "hits", "drum kit", "kit" })) score -= 1.5f;
    const int bpm = bpmFromName (file) > 0 ? bpmFromName (file) : bpmFromName (parent);
    if (bpm > 0 && bpmFromName (file) > 0) score += 1.5f;      // a tempo in the file name: tempo-synced content
    if (r.type == MLoop || r.type == DLoop) score += 2;
    if (r.type == FX && ! loopWord) score -= 2.5f;             // risers / impacts end loud but are one-shots
    // audio recorded or bounced in a DAW ("16-Audio 0004 [2025-11-06 191556]", "Recorded", "Consolidated", "Freeze")
    {
        bool recording = false;
        for (size_t i = 0; i + 1 < ft.size(); ++i)
            if (ft[i] == "audio" && std::isdigit ((unsigned char) ft[i + 1][0])) recording = true;
        if (file.find ('[') != std::string::npos && file.find (']') != std::string::npos && fl.find ("20") != std::string::npos && fl.find ("audio") != std::string::npos) recording = true;
        if (contains (pl, { "recorded", "consolidated", "freeze", "bounce", "bounced", "recording" })) recording = true;
        if (recording && ! shotWord) score += 2;
    }

    // 2. length
    const float L = r.lengthSec;
    if (L > 0)
    {
        if (L < 1.0f) score -= 3;
        else if (L < 2.5f) score -= 1;
        else if (L > 12.0f) score += 2;
        else if (L > 6.0f) score += 1;
    }
    // 3. bar fit: whole bars at the named tempo, at a bare number in the name ("137_Em_Sub_Bass", 14.0 s = 8 bars),
    //    or exactly 1/2/4/8/16 bars at a whole-number tempo
    bool strong = false;
    if (L > 1.2f)
    {
        auto wholeBars = [L] (int t, double tol)
        {
            const double bars = L * t / 240.0;
            for (int b : { 1, 2, 4, 8, 16, 32 }) if (std::fabs (bars - b) < tol * b) return true;
            return false;
        };
        if (bpm > 0)
        {
            if (wholeBars (bpm, 0.03)) { score += 2; strong = true; }
            else score -= 0.5f;
        }
        else
        {
            bool numFit = false;
            for (int t : tempoCandidates (file)) if (wholeBars (t, 0.015)) numFit = true;
            if (numFit) { score += 3; strong = true; }
            else
            {
                bool fit = false;
                for (int b : { 1, 2, 4, 8, 16 })
                {
                    const double t = b * 240.0 / L;
                    if (t >= 70 && t <= 180 && std::fabs (t - std::round (t)) < 0.03) fit = true;
                }
                if (fit) score += 1;
            }
        }
    }
    // 4. the ending: loops are cut while still sounding, one-shots fade to silence
    if (r.tailDb < 50)
    {
        if (r.tailDb > -12) score += 1.5f;
        else if (r.tailDb < -30) score -= 1.5f;
    }
    // 5. a sound that dies away and hits loud again later is a pattern, not one sound
    if ((r.laterDb < 50 && r.windowEndDb < 50 && r.laterDb > -20 && r.laterDb > r.windowEndDb + 15) || r.reattacks >= 1)
    { score += 3; strong = true; }
    // 6. many separate hits is a pattern (not for FX: risers pulse; not for drum one-shots: rolls and flams)
    //    hits closer than ~150 ms apart are wobble / tremolo / a roll inside one sound, not separate notes
    const float hitRate = r.onsets > 0 ? r.onsets / std::max (0.5f, std::min (L, 4.0f)) : 0.0f;
    const bool shotFolder = contains (pl, { "one shot", "one-shot", "oneshot", "one_shot", "shots", "hits" });
    if (r.type != FX && ! shotWord && hitRate <= 6.0f)
    {
        if (r.onsets >= 8 && L > 4.0f) { score += 2; strong = true; }
        else if (r.onsets >= 4 && L > 1.0f && ! isDrumType (r.type) && ! shotFolder) { score += 2.5f; strong = true; }   // several notes: a riff
    }
    // 7. hits in the first 4 s (only meaningful when nothing above already shows a pattern)
    if (! strong)
    {
        if (r.type == Bass808 && ! loopWord) score -= 3.0f;    // long-sustaining 808s are one-shots
        if (r.onsets >= 0 && L > 1.5f)
        {
            if (r.onsets >= 6) score += 1;
            else if (r.onsets <= 2) score -= (L > 4.0f ? 4.0f : 1.5f);
        }
        if (r.keyQuality == SingleNote && r.pitchConfidence > 0.8f && r.onsets >= 0 && r.onsets <= 2 && ! loopWord) score -= 1.5f;
    }
    else if (r.onsets >= 6) score += 1;
    r.loopScore = score;
    r.isLoop = score > 1.0f;
    if (r.isLoop && r.type2 == NoType2) r.type2 = Loop;
    if (! r.isLoop && r.type2 == Loop && r.type != MLoop && r.type != DLoop) r.type2 = NoType2;
}

bool refreshFromName (Result& r, const std::string& path)
{
    int t2 = 0;
    if (r.typeFromName)
    {
        const int t = typeFromName (path, t2);
        if (t >= 0) r.type = t;
        else { r.typeFromName = false; return true; }        // the name no longer decides it: needs the audio again
    }
    if (! r.keyFromName && ! isDrumType (r.type))
    {
        const int pc = bareNoteFromName (path);
        if (pc >= 0)
        {
            r.keyFromName = true; r.keyPc = pc; r.keyQuality = SingleNote;
            if (r.rootMidi >= 0)
            {
                int best = r.rootMidi, bd = 99;
                for (int o = -6; o <= 6; ++o) { const int c = r.rootMidi + o; if (((c % 12) + 12) % 12 == pc && std::abs (o) < bd) { bd = std::abs (o); best = c; } }
                r.rootMidi = best;
            }
            else r.rootMidi = (r.type == Bass808 || r.type == Bass ? 36 : 48) + pc;
            r.rootPc = r.rootMidi % 12;
        }
    }
    if (isDrumType (r.type) && ! r.keyFromName) { r.rootMidi = -1; r.rootPc = -1; r.keyPc = -1; r.keyQuality = NoPitch; }
    return false;
}

const char* typeName (int t) { return kTypeNames[std::clamp (t, 0, NumTypes - 1)]; }
const char* noteName (int pc) { return kNotes[((pc % 12) + 12) % 12]; }
std::string keyLabel (int pc, int q)
{
    if (pc < 0 || q == NoPitch) return "";
    std::string s = noteName (pc);
    if (q == Minor) s += "m";
    return s;
}

//==============================================================================
float integratedLoudness (const float* const* ch, int numCh, int n, double fs)
{
    // ITU-R BS.1770 K-weighting (libebur128 formulation)
    double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
    double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20), Vb = std::pow (Vh, 0.4996667741545416);
    double a0 = 1 + K / Q + K * K;
    const Biquad s1 { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                      2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
    f0 = 38.13547087602444; Q = 0.5003270373238773; K = std::tan (kPi * f0 / fs);
    const double d = 1 + K / Q + K * K;
    const Biquad s2 { 1, -2, 1, 2 * (K * K - 1) / d, (1 - K / Q + K * K) / d };

    const int seg = std::max (1, (int) std::lround (fs * 0.1));
    const int nseg = std::max (1, n / seg);
    std::vector<double> power ((size_t) nseg, 0.0);
    for (int c = 0; c < std::min (numCh, 2); ++c)
    {
        Biquad a = s1, b = s2;
        for (int i = 0; i < std::min (n, nseg * seg); ++i)
        {
            const float z = b.tick (a.tick (ch[c][i]));
            power[(size_t) (i / seg)] += (double) z * z;
        }
    }
    std::vector<double> blocks;
    if (nseg < 4) { double s = 0; for (auto p : power) s += p; blocks.push_back (s / std::max (1, std::min (n, nseg * seg))); }
    else for (int i = 0; i + 4 <= nseg; ++i) blocks.push_back ((power[(size_t) i] + power[(size_t) i + 1] + power[(size_t) i + 2] + power[(size_t) i + 3]) / (4.0 * seg));
    auto L = [] (double ms) { return -0.691 + 10 * std::log10 (ms); };
    std::vector<double> gated;
    for (auto b : blocks) if (b > 0 && L (b) > -70) gated.push_back (b);
    if (gated.empty()) return -70.0f;
    double m = 0; for (auto g : gated) m += g; m /= (double) gated.size();
    const double rel = L (m) - 10; double sum = 0; int cnt = 0;
    for (auto g : gated) if (L (g) > rel) { sum += g; ++cnt; }
    return cnt ? (float) L (sum / cnt) : -70.0f;
}

//==============================================================================
// YIN pitch estimate on a 4x-downsampled signal (fundamentals 30 Hz .. 1.2 kHz)
float yinPitchHz (const float* x, int n, double sr, float& confidence)
{
    confidence = 0;
    const int dec = sr > 60000 ? 8 : 4;
    const double fs = sr / dec;
    std::vector<float> y; y.reserve ((size_t) (n / dec + 1));
    for (int i = 0; i + dec <= n; i += dec)
    {
        float s = 0; for (int k = 0; k < dec; ++k) s += x[i + k];
        y.push_back (s / (float) dec);
    }
    const int W = (int) (fs * 0.05);                          // 50 ms integration window
    const int tauMin = (int) (fs / 1200.0), tauMax = (int) (fs / 30.0);
    const int hop = W / 2;
    if ((int) y.size() < W + tauMax + 1) return 0;
    std::vector<float> d ((size_t) tauMax + 1);
    std::vector<float> f0s; int frames = 0;
    float peak = 0; for (auto v : y) peak = std::max (peak, std::fabs (v));
    for (int start = 0; start + W + tauMax < (int) y.size(); start += hop)
    {
        float e = 0; for (int i = 0; i < W; ++i) e += y[(size_t) (start + i)] * y[(size_t) (start + i)];
        if (e / W < peak * peak * 1e-4f) continue;            // too quiet (> 40 dB below peak)
        ++frames;
        d[0] = 1; double run = 0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0;
            const float* a = &y[(size_t) start]; const float* b = &y[(size_t) (start + tau)];
            for (int i = 0; i < W; ++i) { const float df = a[i] - b[i]; s += df * df; }
            run += s;
            d[(size_t) tau] = run > 0 ? (float) (s * tau / run) : 1.0f;
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (d[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0) continue;
        // parabolic interpolation
        double t = best;
        if (best > 1 && best < tauMax)
        {
            const double l = d[(size_t) best - 1], c = d[(size_t) best], r = d[(size_t) best + 1];
            const double den = l - 2 * c + r;
            if (std::fabs (den) > 1e-9) t = best + 0.5 * (l - r) / den;
        }
        f0s.push_back ((float) (fs / t));
    }
    if (frames == 0 || f0s.empty()) return 0;
    confidence = (float) f0s.size() / (float) frames;
    std::sort (f0s.begin(), f0s.end());
    return f0s[f0s.size() / 2];
}

//==============================================================================
int typeFromName (const std::string& path, int& type2)
{
    type2 = NoType2;
    // file name first, then up to three parent folders
    std::vector<std::string> parts; std::string cur;
    for (char c : path) { if (c == '/' || c == '\\') { parts.push_back (cur); cur.clear(); } else cur.push_back (c); }
    std::string file = cur;
    const auto dot = file.find_last_of ('.');
    if (dot != std::string::npos) file = file.substr (0, dot);
    std::vector<std::string> levels { file };
    for (int i = (int) parts.size() - 1; i >= 0 && (int) levels.size() < 4; --i) levels.push_back (parts[(size_t) i]);

    auto has = [] (const std::vector<std::string>& t, std::initializer_list<const char*> words)
    {
        for (auto& w : t) for (auto k : words) if (w == k) return true;
        return false;
    };
    auto contains = [] (const std::string& s, std::initializer_list<const char*> words)
    {
        for (auto k : words) if (s.find (k) != std::string::npos) return true;
        return false;
    };

    for (size_t lv = 0; lv < levels.size(); ++lv)
    {
        const auto low = lower (levels[lv]);
        const auto t = tokens (levels[lv]);
        const bool loop = has (t, { "loop", "loops", "lp" }) || contains (low, { "loop" });
        if (has (t, { "chord", "chords", "chd" }) || contains (low, { "chord" })) type2 = Chord;
        if (loop)
        {
            const bool drum = contains (low, { "drum", "beat", "break", "top", "perc", "hat", "kick", "groove", "fill" });
            if (lv == 0 || loop) return drum ? DLoop : MLoop;
        }
        if (has (t, { "clap", "claps", "clp" }) || contains (low, { "clap" })) return Clap;
        if (has (t, { "snare", "snares", "snr", "sd", "rimshot" }) || contains (low, { "snare" })) return Snare;
        if (has (t, { "hat", "hats", "hh", "hihat", "hihats", "oh", "ch" }) || contains (low, { "hihat", "hi-hat", "hi hat", "hats" })) return Hat;
        if (has (t, { "cymbal", "cymbals", "crash", "ride", "splash", "china" }) || contains (low, { "cymbal", "crash" })) return Cymbal;
        if (has (t, { "perc", "percs", "percussion", "shaker", "tamb", "tambourine", "conga", "congas", "bongo", "bongos", "rim", "tom", "toms",
                       "cowbell", "clave", "claves", "block", "snap", "snaps", "triangle", "agogo",
                       "guiro", "cabasa", "maracas" }) || contains (low, { "perc", "shaker", "conga", "cowbell", "bongo" })) return Perc;
        // drum-machine abbreviations (LT = low tom, CB = cowbell...) only count next to a drum machine or kit name
        if (has (t, { "lt", "mt", "ht", "lc", "mc", "hc", "cb", "rs", "cl", "ma", "cy", "cp" })
            && (has (t, { "808", "909", "707", "606", "727" }) || contains (low, { "tr-", "drum", "kit", "machine" }))) return Perc;
        if (has (t, { "808", "808s" }))                       // its own word: not digits inside "130808" or a date
            return has (t, { "bd", "kick", "kik", "bassdrum" }) && ! has (t, { "bass", "sub" }) ? Kick : Bass808;
        if (has (t, { "kick", "kicks", "kik", "bd", "bassdrum" }) || contains (low, { "kick" })) return Kick;
        if (has (t, { "vox", "vocal", "vocals", "voc", "acapella", "acappella", "chant", "adlib", "adlibs", "voice", "choir", "phrase" })
            || contains (low, { "vocal", "acapella", "vox" })) return Vocal;
        if (has (t, { "fx", "sfx", "riser", "risers", "rise", "downlifter", "uplifter", "impact", "impacts", "sweep", "sweeps",
                       "whoosh", "noise", "transition", "texture", "foley", "glitch", "reverse", "rev" }) || contains (low, { "riser", "impact", "sweep", "fx" })) return FX;
        if (has (t, { "sub", "subs" }) ) return Bass808;
        if (has (t, { "bass", "basses", "reese", "wobble", "growl" }) || contains (low, { "bass" })) return Bass;
        if (has (t, { "piano", "keys", "key", "rhodes", "organ", "epiano", "ep", "wurli", "wurlitzer", "clav", "keyboard" })
            || contains (low, { "piano", "rhodes", "organ" })) return Keys;
        if (has (t, { "pad", "pads", "atmos", "atmosphere", "drone", "ambient", "ambience" }) || contains (low, { "pad", "atmos", "drone" })) return Pad;
        if (has (t, { "lead", "leads", "ld" })) return Lead;
        if (has (t, { "pluck", "plucks", "plk", "bell", "bells", "mallet", "marimba", "kalimba", "harp" }) || contains (low, { "pluck" })) return Pluck;
        if (has (t, { "synth", "synths", "stab", "stabs", "arp", "arps" })) return Synth;
        if (type2 == Chord) return Keys;
    }
    return -1;
}

bool keyFromName (const std::string& fileName, int& rootPc, int& quality)
{
    // Looks for explicit key tags such as "Am", "C#min", "F# Minor", "Ebmaj", "Gb_major", "key of D".
    std::string s = fileName;
    const auto slash = s.find_last_of ("/\\");
    if (slash != std::string::npos) s = s.substr (slash + 1);
    const auto dot = s.find_last_of ('.');
    if (dot != std::string::npos) s = s.substr (0, dot);
    const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A..G
    for (size_t i = 0; i < s.size(); ++i)
    {
        const char c = s[i];
        if (c < 'A' || c > 'G') continue;
        if (i > 0 && std::isalnum ((unsigned char) s[i - 1])) continue;          // must start a token
        size_t j = i + 1; int pc = base[c - 'A']; bool acc = false;
        if (j < s.size() && (s[j] == '#' )) { ++pc; ++j; acc = true; }
        else if (j < s.size() && s[j] == 'b' && ! (j + 1 < s.size() && std::isalpha ((unsigned char) s[j + 1]) && s[j + 1] != 'm' && s[j + 1] != 'M')) { --pc; ++j; acc = true; }
        else if (j + 2 < s.size() && (unsigned char) s[j] == 0xE2 && (unsigned char) s[j + 1] == 0x99) { pc += ((unsigned char) s[j + 2] == 0xAF ? 1 : -1); j += 3; acc = true; }
        while (j < s.size() && (s[j] == ' ' || s[j] == '_' || s[j] == '-')) { if (! acc) break; ++j; }
        std::string rest; size_t k = j;
        while (k < s.size() && std::isalpha ((unsigned char) s[k])) rest.push_back ((char) std::tolower ((unsigned char) s[k++]));
        int q = -1;
        if (rest == "m" || rest == "min" || rest == "minor" || rest == "mi") q = Minor;
        else if (rest == "maj" || rest == "major" || rest == "ma") q = Major;
        else if (rest.empty() && acc) q = Major;                              // "F#" alone: accidental makes it a key tag
        if (q < 0) continue;
        if (k < s.size() && std::isalnum ((unsigned char) s[k])) continue;    // must end the token
        rootPc = ((pc % 12) + 12) % 12; quality = q;
        return true;
    }
    return false;
}

//==============================================================================
Result analyse (const float* x, int n, double sr, double totalLen, const std::string& path, float tailRmsDb, float laterRmsDb,
                const std::vector<float>* laterReadings)
{
    Result r;
    r.lengthSec = (float) totalLen;
    if (n <= 16 || sr <= 0) return r;

    // trim leading silence
    float peak = 0; for (int i = 0; i < n; ++i) peak = std::max (peak, std::fabs (x[i]));
    if (peak < 1e-5f) { r.type = Misc; return r; }
    int s0 = 0; while (s0 < n && std::fabs (x[s0]) < peak * 0.003f) ++s0;
    const float* a = x + s0; const int m = n - s0;

    { const float* ch[1] { a }; r.loudness = integratedLoudness (ch, 1, m, sr) + 3.01f; }   // mono-in-both-channels equivalent
    {   // level of the very end of the file, relative to its loudness
        float tail = tailRmsDb;
        if (tail > 0 && totalLen <= (n / sr) + 0.05)
        {
            const int k = std::max (1, std::min ((int) (sr * 0.4), m / 5));
            double e = 0; for (int i = m - k; i < m; ++i) e += (double) a[i] * a[i];
            tail = (float) (10 * std::log10 (e / std::max (1, k) + 1e-12));
        }
        if (tail < 50) r.tailDb = tail - r.loudness;
        if (totalLen > (n / sr) + 0.5)
        {   // level at the end of the analysed window, to spot sounds that die away and hit again later
            const int k2 = std::min (m, (int) (sr * 0.25));
            double e2 = 0; for (int i = m - k2; i < m; ++i) e2 += (double) a[i] * a[i];
            r.windowEndDb = (float) (10 * std::log10 (e2 / std::max (1, k2) + 1e-12)) - r.loudness;
            if (laterRmsDb < 50) r.laterDb = laterRmsDb - r.loudness;
            if (laterReadings != nullptr && ! laterReadings->empty())
            {
                std::vector<float> rel; for (float v : *laterReadings) rel.push_back (v - r.loudness);
                r.reattacks = countReattacks (r.windowEndDb, rel);
            }
        }
    }

    // 10 ms RMS envelope
    const int hopE = std::max (1, (int) (sr * 0.01));
    std::vector<float> env;
    for (int i = 0; i + hopE <= m; i += hopE)
    {
        double e = 0; for (int k = 0; k < hopE; ++k) e += a[i + k] * a[i + k];
        env.push_back ((float) std::sqrt (e / hopE));
    }
    if (env.empty()) env.push_back (peak);
    const auto pk = std::max_element (env.begin(), env.end());
    const float envPeak = *pk; const int pkIdx = (int) (pk - env.begin());
    int a90 = 0; while (a90 < pkIdx && env[(size_t) a90] < envPeak * 0.7f) ++a90;
    const float attack = a90 * 0.01f;      // time to reach 70 % of the peak level
    int d20 = pkIdx; while (d20 < (int) env.size() && env[(size_t) d20] > envPeak * 0.1f) ++d20;
    const float decay20 = (d20 - pkIdx) * 0.01f;
    int last = (int) env.size() - 1; while (last > 0 && env[(size_t) last] < envPeak * 0.001f) --last;
    const float effLen = std::min ((float) totalLen, (last + 1) * 0.01f + s0 / (float) sr);
    const bool truncated = totalLen > (n / sr) + 0.05;

    // hits: the 10 ms envelope jumps > 2x above its recent minimum, above -30 dB of the peak, at least 90 ms apart
    {
        int hits = 0, lastHit = -100;
        for (int i = 1; i < (int) env.size(); ++i)
        {
            float lo = env[(size_t) i - 1];
            for (int k = std::max (0, i - 5); k < i; ++k) lo = std::min (lo, env[(size_t) k]);
            if (env[(size_t) i] > envPeak * 0.0316f && env[(size_t) i] > 2.0f * lo + 1e-6f && i - lastHit >= 9) { ++hits; lastHit = i; }
        }
        r.onsets = std::max (1, hits);
    }

    // spectrum features over the first 0.75 s
    const int N = 4096;
    std::vector<double> mag (N / 2 + 1, 0.0);
    std::vector<std::complex<float>> buf (N);
    int frames = 0;
    for (int st = 0; st + N <= std::min (m, (int) (sr * 0.75) + N); st += N / 2)
    {
        for (int i = 0; i < N; ++i) buf[(size_t) i] = a[st + i] * (float) (0.5 - 0.5 * std::cos (2 * kPi * i / (N - 1)));
        fft (buf);
        for (int k = 0; k <= N / 2; ++k) mag[(size_t) k] += std::abs (buf[(size_t) k]);
        ++frames;
    }
    if (frames == 0)
    {
        std::fill (buf.begin(), buf.end(), std::complex<float> {});
        for (int i = 0; i < std::min (m, N); ++i) buf[(size_t) i] = a[i];
        fft (buf); for (int k = 0; k <= N / 2; ++k) mag[(size_t) k] = std::abs (buf[(size_t) k]); frames = 1;
    }
    double tot = 0, cen = 0, low = 0, sub = 0, high = 0, logSum = 0, linSum = 0; int cnt = 0;
    for (int k = 1; k <= N / 2; ++k)
    {
        const double f = k * sr / N, p = mag[(size_t) k] * mag[(size_t) k];
        tot += p; cen += f * p;
        if (f < 150) low += p;
        if (f < 70) sub += p;
        if (f > 6000) high += p;
        if (f > 100 && f < 10000) { logSum += std::log (mag[(size_t) k] + 1e-12); linSum += mag[(size_t) k]; ++cnt; }
    }
    const double centroid = tot > 0 ? cen / tot : 0;
    const double lowR = tot > 0 ? low / tot : 0, subR = tot > 0 ? sub / tot : 0, highR = tot > 0 ? high / tot : 0;
    const double flatness = cnt > 0 && linSum > 0 ? std::exp (logSum / cnt) / (linSum / cnt) : 0;

    // pitch (skip the attack transient)
    const int ps = std::min (m - 1, (int) (sr * 0.03) + pkIdx * hopE);
    const int pn = std::min (m - ps, (int) (sr * 1.5));
    float conf = 0;
    const float f0 = pn > 0 ? yinPitchHz (a + ps, pn, sr, conf) : 0;
    r.pitchConfidence = conf;

    // chroma (55 Hz .. 4 kHz) over up to 1.5 s after the attack
    double chroma[12] = {};
    double noteE[128] = {};
    {
        const int CN = 8192;
        std::vector<std::complex<float>> cb (CN);
        int cf = 0;
        for (int st = ps; st + CN <= ps + std::max (CN, pn) && st + CN <= m; st += CN / 2)
        {
            for (int i = 0; i < CN; ++i) cb[(size_t) i] = a[st + i] * (float) (0.5 - 0.5 * std::cos (2 * kPi * i / (CN - 1)));
            fft (cb);
            for (int k = 1; k < CN / 2; ++k)
            {
                const double f = k * sr / CN;
                if (f < 55 || f > 4000) continue;
                const double midi = 69 + 12 * std::log2 (f / 440.0);
                const int mi = (int) std::lround (midi);
                const int pc = (mi % 12 + 12) % 12;
                const double v = std::abs (cb[(size_t) k]);
                chroma[pc] += v * v;
                if (mi >= 0 && mi < 128) noteE[mi] += v * v;
            }
            ++cf;
        }
    }
    double cmax = 0; for (double c : chroma) cmax = std::max (cmax, c);

    // ---------------- tonal decision
    int rootMidi = -1, quality = NoPitch;
    bool chordDetected = false;
    if (f0 > 0 && conf >= 0.45f) rootMidi = (int) std::lround (69 + 12 * std::log2 (f0 / 440.0));
    if (cmax > 0)
    {
        // Harmonic-aware template matching: each note contributes harmonics 1..6 to the chroma,
        // so a single note's overtones are not mistaken for a chord (and fifths are not mistaken for roots).
        double note[12] = {};
        const int hpc[6] = { 0, 0, 7, 0, 4, 7 };
        for (int h = 0; h < 6; ++h) note[hpc[h]] += std::pow (0.6, h);
        auto tpl = [&] (std::initializer_list<int> iv, int root, double* out)
        {
            for (int i = 0; i < 12; ++i) out[i] = 0;
            for (int v : iv) for (int i = 0; i < 12; ++i) out[(root + v + i) % 12] += note[i];
        };
        double cn = 0; for (double c : chroma) cn += c * c; cn = std::sqrt (cn) + 1e-12;
        auto score = [&] (const double* t)
        {
            double dot = 0, tn = 0;
            for (int i = 0; i < 12; ++i) { dot += t[i] * chroma[i]; tn += t[i] * t[i]; }
            return dot / (cn * std::sqrt (tn) + 1e-12);
        };
        struct Shape { std::initializer_list<int> iv; int q; };
        const Shape shapes[] = { { { 0 }, SingleNote }, { { 0, 4, 7 }, Major }, { { 0, 3, 7 }, Minor },
                                 { { 0, 4, 7, 11 }, Major }, { { 0, 4, 7, 10 }, Major }, { { 0, 3, 7, 10 }, Minor } };
        double best = -1, bestNote = -1; int bestRoot = 0, bestQ = SingleNote, noteRoot = 0;
        double t[12];
        for (int rt = 0; rt < 12; ++rt)
            for (auto& sh : shapes)
            {
                tpl (sh.iv, rt, t);
                const double sc = score (t) - (sh.q == SingleNote ? 0.0 : 0.03);   // small preference for the simpler answer
                if (sc > best) { best = sc; bestRoot = rt; bestQ = sh.q; }
                if (sh.q == SingleNote && sc > bestNote) { bestNote = sc; noteRoot = rt; }
            }
        const bool tonalEnough = best > 0.75 && flatness < 0.35;
        if (bestQ != SingleNote && tonalEnough)
        {
            quality = bestQ; chordDetected = true;
            double emax = 0; for (double e : noteE) emax = std::max (emax, e);
            int lowRoot = -1;
            for (int mi = 24; mi < 108; ++mi) if (mi % 12 == bestRoot && noteE[mi] > emax * 0.08) { lowRoot = mi; break; }
            rootMidi = lowRoot >= 0 ? lowRoot : 48 + bestRoot;
        }
        else if (rootMidi >= 0)
        {
            quality = SingleNote;
            if (rootMidi % 12 != noteRoot && bestNote > 0.85 && conf < 0.8f)
            {   // YIN and chroma disagree: keep chroma's note, in the octave nearest YIN's estimate
                int bestM = rootMidi, bd = 99;
                for (int o = -6; o <= 6; ++o) { const int c = rootMidi + o; if (((c % 12) + 12) % 12 == noteRoot && std::abs (o) < bd) { bd = std::abs (o); bestM = c; } }
                rootMidi = bestM;
            }
        }
        else if (tonalEnough && bestNote > 0.85 && conf > 0.2f)
        {
            quality = SingleNote; rootMidi = 48 + noteRoot;
        }
    }

    // Key label: an explicit key tag in the file name wins (sample packs label keys reliably);
    // otherwise the audio's own chord or note.
    if (rootMidi >= 0) { r.rootMidi = rootMidi; r.rootPc = ((rootMidi % 12) + 12) % 12; }
    int nPc = -1, nQ = NoPitch;
    if (keyFromName (path, nPc, nQ)) { r.keyFromName = true; r.keyPc = nPc; r.keyQuality = nQ; }
    else if (rootMidi >= 0) { r.keyPc = r.rootPc; r.keyQuality = quality == NoPitch ? SingleNote : quality; }

    // ---------------- type
    int t2 = NoType2;
    const int byName = typeFromName (path, t2);
    if (chordDetected) t2 = std::max (t2, (int) Chord);
    r.type2 = t2;
    if (byName >= 0) { r.type = byName; r.typeFromName = true; }
    else
    {
        const bool pitched = r.rootMidi >= 0 && (conf >= 0.45f || chordDetected);
        const bool noisy = flatness > 0.25 || conf < 0.2f;
        if (totalLen > 6.0)
            r.type = noisy && ! pitched ? DLoop : MLoop;
        else if (lowR > 0.5 && attack < 0.02f && effLen < 2.0 && centroid < 900 && decay20 < 0.35f && (r.rootMidi < 0 || r.rootMidi < 50))
            r.type = Kick;
        else if (! pitched && noisy)
        {
            if (lowR > 0.35 && effLen < 0.8 && centroid < 1500) r.type = Kick;
            else if (centroid > 6000 && effLen < 0.6) r.type = Hat;
            else if (centroid > 4500) r.type = (effLen > 1.0 ? Cymbal : Hat);
            else if (centroid > 1200 && effLen < 1.0 && attack < 0.02f) r.type = Snare;
            else if (effLen < 0.6) r.type = Perc;
            else r.type = FX;
        }
        else if (pitched)
        {
            const bool lowNote = r.rootMidi < 48;
            if (chordDetected) r.type = (attack > 0.08f && effLen > 1.0) ? Pad : Keys;
            else if (lowNote && lowR > 0.4 && effLen < 0.7 && decay20 < 0.35f) r.type = Kick;
            else if (lowNote && subR > 0.3 && effLen >= 0.5) r.type = Bass808;
            else if (lowNote) r.type = Bass;
            else if (attack > 0.08f && effLen > 1.0) r.type = Pad;
            else if (r.type2 == Chord) r.type = Keys;
            else if (decay20 < 0.6f && effLen < 1.5) r.type = Pluck;
            else r.type = (highR > 0.08 ? Lead : Synth);
        }
        else
        {
            if (lowR > 0.35 && effLen < 0.8) r.type = Kick;
            else if (effLen < 0.5) r.type = Perc;
            else r.type = FX;
        }
    }
    // drums carry no musical key
    if (r.type == Kick || r.type == Snare || r.type == Clap || r.type == Hat || r.type == Cymbal || r.type == DLoop)
        if (! r.keyFromName) { r.rootMidi = -1; r.rootPc = -1; r.keyPc = -1; r.keyQuality = NoPitch; if (r.type2 == Chord) r.type2 = NoType2; }
    if ((r.type == MLoop || r.type == DLoop) && r.type2 == NoType2) r.type2 = Loop;
    refreshFromName (r, path);
    classifyShape (r, path);
    (void) truncated;
    return r;
}
} // namespace ss
