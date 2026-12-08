#include "Library.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>

using namespace juce;

namespace
{
std::string makeSearchText (const String& path, const StringArray& roots)
{
    String rel = path;
    for (auto& r : roots) if (path.startsWith (r + "/")) { rel = path.substring (r.length() + 1); break; }
    return rel.upToLastOccurrenceOf (".", false, false).replaceCharacter ('_', ' ').toLowerCase().toStdString();
}
const StringArray kExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".m4a" };
bool wanted (const File& f)
{
    const auto n = f.getFileName();
    if (n.startsWith ("._") || n.startsWith (".")) return false;
    return kExts.contains (f.getFileExtension().toLowerCase());
}
}

File Library::storageFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
               .getChildFile ("Application Support").getChildFile ("Sample Scout").getChildFile ("library.tsv");
}

Library::Library() : Thread ("Sample Scout scanner")
{
    startThread (Thread::Priority::low);
}

Library::~Library()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (8000);
    if (dirty) save();
}

StringArray Library::getFolders() const { const ScopedLock sl (lock); return folders; }

void Library::addFolder (const File& f)
{
    {
        const ScopedLock sl (lock);
        if (folders.contains (f.getFullPathName())) return;
        folders.add (f.getFullPathName());
    }
    dirty = true;
    rescan();
}

void Library::removeFolder (const String& path)
{
    {
        const ScopedLock sl (lock);
        folders.removeString (path);
        std::vector<Entry> keep;
        for (auto& e : entries) if (! e.path.startsWith (path + "/")) keep.push_back (std::move (e));
        entries = std::move (keep);
        byPath.clear();
        for (int i = 0; i < (int) entries.size(); ++i) byPath[entries[(size_t) i].path.toStdString()] = i;
        total = (int) entries.size();
    }
    dirty = true; ++version;
}

void Library::rescan() { rescanRequested = true; wake.signal(); }

int Library::size() const { const ScopedLock sl (lock); return (int) entries.size(); }

Entry Library::get (int i) const
{
    const ScopedLock sl (lock);
    return isPositiveAndBelow (i, (int) entries.size()) ? entries[(size_t) i] : Entry();
}

int Library::findPath (const String& p) const
{
    const ScopedLock sl (lock);
    auto it = byPath.find (p.toStdString());
    return it == byPath.end() ? -1 : it->second;
}

void Library::setFavourite (int i, bool f)
{
    { const ScopedLock sl (lock); if (isPositiveAndBelow (i, (int) entries.size())) entries[(size_t) i].favourite = f; }
    dirty = true; ++version;
}

void Library::setTypeOverride (int i, int t, int t2)
{
    { const ScopedLock sl (lock); if (isPositiveAndBelow (i, (int) entries.size())) { entries[(size_t) i].typeOverride = t; entries[(size_t) i].type2Override = t2; } }
    dirty = true; ++version;
}

//==============================================================================
static bool fitsSongKey (const Entry& e, int songPc, bool songMinor)
{
    const int kpc = e.res.keyPc;
    if (kpc < 0) return true;                       // unpitched sounds fit anything
    // notes of the song's scale
    const int major[7] = { 0, 2, 4, 5, 7, 9, 11 }, minor[7] = { 0, 2, 3, 5, 7, 8, 10 };
    const int* sc = songMinor ? minor : major;
    auto inScale = [&] (int pc) { for (int i = 0; i < 7; ++i) if ((songPc + sc[i]) % 12 == pc) return true; return false; };
    if (e.res.keyQuality == ss::SingleNote) return inScale (kpc);
    const int songTonic = songMinor ? songPc : (songPc + 9) % 12;       // relative minor tonic
    const int sampleMinorTonic = e.res.keyQuality == ss::Minor ? kpc : (kpc + 9) % 12;
    return songTonic == sampleMinorTonic;                                 // same key signature
}

std::vector<int> Library::filter (const Filter& f, int* hiddenAbleton) const
{
    int hidden = 0;
    StringArray words; words.addTokens (f.search.toLowerCase().replaceCharacter ('_', ' '), " ", "");
    words.removeEmptyStrings();
    std::vector<std::string> wordsStd;
    for (auto& w : words) wordsStd.push_back (w.toStdString());
    std::vector<int> out;
    const ScopedLock sl (lock);
    out.reserve (entries.size());
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (f.folderPrefix.isNotEmpty() && ! e.path.startsWith (f.folderPrefix)) continue;
        if (f.hideAbleton && e.abletonMade) { ++hidden; continue; }
        if (f.favouritesOnly && ! e.favourite) continue;
        if (f.type >= 0 && e.type() != f.type) continue;
        if (f.chordsOnly && e.type2() != ss::Chord) continue;
        if (f.quality > 0 && e.res.keyQuality != f.quality) continue;
        if (f.keyPc >= 0 && e.res.keyPc != f.keyPc) continue;
        if (f.keyPc == -2 && ! fitsSongKey (e, f.songPc, f.songMinor)) continue;
        if (f.length == 1 && e.res.lengthSec >= 1.0f) continue;
        if (f.length == 2 && e.res.lengthSec >= 4.0f) continue;
        if (f.length == 3 && e.res.lengthSec < 4.0f) continue;
        if (f.shape == 1 && e.res.isLoop) continue;
        if (f.shape == 2 && ! e.res.isLoop) continue;
        bool ok = true;
        for (size_t wi = 0; wi < wordsStd.size(); ++wi)
            if (e.searchText.find (wordsStd[wi]) == std::string::npos
                && ! String (ss::typeName (e.type())).equalsIgnoreCase (words[(int) wi])) { ok = false; break; }
        if (ok) out.push_back (i);
    }
    if (hiddenAbleton != nullptr) *hiddenAbleton = hidden;
    return out;
}

void Library::sort (std::vector<int>& idx, int column, bool forward) const
{
    struct Key { int i; int a; float len; std::string name, folder; };
    std::vector<Key> keys; keys.reserve (idx.size());
    {
        const ScopedLock sl (lock);
        for (int i : idx)
        {
            if (! isPositiveAndBelow (i, (int) entries.size())) continue;
            const auto& e = entries[(size_t) i];
            int a = 0;
            switch (column)
            {
                case 2: a = e.type(); break;
                case 3: a = e.type2(); break;
                case 4: a = e.res.keyPc * 4 + e.res.keyQuality; break;
                case 7: a = e.favourite ? 0 : 1; break;
                default: break;
            }
            keys.push_back ({ i, a, e.res.lengthSec, e.sortName, column == 6 ? e.sortFolder : std::string() });
        }
    }
    auto cmp = [column, forward] (const Key& x, const Key& y)
    {
        int r = 0;
        if (column == 5) r = x.len < y.len ? -1 : (x.len > y.len ? 1 : 0);
        else if (column == 6) r = x.folder.compare (y.folder);
        else if (column != 1) r = x.a - y.a;
        if (r == 0) r = x.name.compare (y.name);
        return forward ? r < 0 : r > 0;
    };
    std::sort (keys.begin(), keys.end(), cmp);
    idx.clear();
    for (auto& k : keys) idx.push_back (k.i);
}

//==============================================================================
float Library::rmsDb (AudioFormatReader& r, int64 start, int len)
{
    if (len <= 0 || start < 0 || start >= r.lengthInSamples) return 99;
    len = (int) jmin<int64> (len, r.lengthInSamples - start);
    AudioBuffer<float> b ((int) jmin<unsigned int> (2, r.numChannels), len);
    r.read (&b, 0, len, start, true, b.getNumChannels() > 1);
    double e = 0;
    for (int i = 0; i < len; ++i)
    {
        float s = 0; for (int ch = 0; ch < b.getNumChannels(); ++ch) s += b.getSample (ch, i);
        s /= (float) b.getNumChannels(); e += (double) s * s;
    }
    return (float) (10 * std::log10 (e / len + 1e-12));
}

std::vector<float> Library::laterReadings (AudioFormatReader& r)
{
    // 24 short readings (0.1 s) spread over everything after the first 4 s, in time order
    std::vector<float> out;
    const double sr = r.sampleRate, L = r.lengthInSamples / sr;
    if (L <= 4.5) return out;
    for (int p = 0; p < 24; ++p)
    {
        const double t0 = 4.0 + (L - 4.4 - 0.1) * p / 23.0;
        out.push_back (rmsDb (r, (int64) (t0 * sr), (int) (0.1 * sr)));
    }
    return out;
}

float Library::tailRmsDb (AudioFormatReader& r)
{
    const int64 total = r.lengthInSamples;
    const int k = (int) jmin<int64> (total / 5, (int64) (r.sampleRate * 0.4));
    if (k <= 0) return 99;
    AudioBuffer<float> b ((int) jmin<unsigned int> (2, r.numChannels), k);
    r.read (&b, 0, k, total - k, true, b.getNumChannels() > 1);
    double e = 0;
    for (int i = 0; i < k; ++i)
    {
        float s = 0; for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i);
        s /= (float) b.getNumChannels(); e += (double) s * s;
    }
    return (float) (10 * std::log10 (e / k + 1e-12));
}

ss::Result Library::analyseFile (AudioFormatManager& fm, const File& file, bool& ok)
{
    ok = false;
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (file));
    if (r == nullptr || r->sampleRate <= 0) return {};
    const double sr = r->sampleRate;
    const auto total = r->lengthInSamples;
    const int n = (int) std::min<int64> (total, (int64) (sr * 4.0));
    if (n <= 0) return {};
    AudioBuffer<float> buf ((int) std::min<unsigned int> (2, r->numChannels), n);
    r->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float s = 0; for (int c = 0; c < buf.getNumChannels(); ++c) s += buf.getSample (c, i);
        mono[(size_t) i] = s / (float) buf.getNumChannels();
    }
    ok = true;
    const float tail = total > n ? tailRmsDb (*r) : 99.0f;
    const auto readings = laterReadings (*r);
    float later = 99; for (float v : readings) later = later > 50 ? v : jmax (later, v);
    return ss::analyse (mono.data(), n, sr, (double) total / sr, file.getFullPathName().toStdString(), tail, later, &readings);
}

void Library::run()
{
    load();
    {
        const ScopedLock sl (lock);
        if (folders.isEmpty())
        {
            const File san ("/Volumes/SAN DISK/Samples");
            if (san.isDirectory()) folders.add (san.getFullPathName());
        }
    }
    ++version;
    rescanRequested = true;
    double lastSave = Time::getMillisecondCounterHiRes();
    while (! threadShouldExit())
    {
        if (rescanRequested.exchange (false))
        {
            scanning = true;
            walkFolders();
            analyseAll();
            tailPass();
            scanning = false;
            save();
            lastSave = Time::getMillisecondCounterHiRes();
        }
        if (dirty && Time::getMillisecondCounterHiRes() - lastSave > 5000) { save(); lastSave = Time::getMillisecondCounterHiRes(); }
        wake.wait (1000);
    }
}

void Library::tailPass()
{
    // entries analysed before one-shot/loop detection existed: read just the end of each longer file
    std::vector<int> todo;
    {
        const ScopedLock sl (lock);
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            const auto& e = entries[(size_t) i];
            if (e.analysed && ! e.missing && ((e.res.tailDb > 50 && e.res.lengthSec > 4.0f) || (e.res.reattacks < 0 && e.res.lengthSec > 4.5f)))
                todo.push_back (i);
        }
    }
    if (todo.empty()) return;
    toAnalyse = (int) todo.size(); analysedCount = 0; tailPassRunning = true;
    AudioFormatManager fm; fm.registerBasicFormats();
    for (size_t k = 0; k < todo.size() && ! threadShouldExit() && ! rescanRequested; ++k)
    {
        String path;
        { const ScopedLock sl (lock); if (todo[k] < (int) entries.size()) path = entries[(size_t) todo[k]].path; }
        float tail = 99, later = 99, winEnd = 99;
        std::vector<float> readings;
        if (std::unique_ptr<AudioFormatReader> r { fm.createReaderFor (File (path)) })
        {
            tail = tailRmsDb (*r);
            readings = laterReadings (*r);
            for (float v : readings) later = later > 50 ? v : jmax (later, v);
            const int64 n = jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * 4.0));
            winEnd = rmsDb (*r, n - (int64) (r->sampleRate * 0.25), (int) (r->sampleRate * 0.25));
        }
        {
            const ScopedLock sl (lock);
            if (todo[k] < (int) entries.size() && entries[(size_t) todo[k]].path == path)
            {
                auto& res = entries[(size_t) todo[k]].res;
                res.tailDb = tail < 50 ? tail - res.loudness : -99.0f;     // -99: unreadable, stop retrying
                if (res.lengthSec > 4.5f)
                {
                    res.laterDb = later < 50 ? later - res.loudness : -99.0f;
                    res.windowEndDb = winEnd < 50 ? winEnd - res.loudness : -99.0f;
                    std::vector<float> rel; for (float v : readings) rel.push_back (v - res.loudness);
                    res.reattacks = rel.empty() ? 0 : ss::countReattacks (res.windowEndDb, rel);
                }
                ss::classifyShape (res, path.toStdString());
            }
        }
        ++analysedCount;
        if (analysedCount % 500 == 0) { ++version; dirty = true; }
    }
    tailPassRunning = false; ++version; dirty = true;
}

void Library::walkFolders()
{
    const auto dirs = getFolders();
    std::unordered_map<std::string, bool> seen;
    for (auto& d : dirs)
    {
        const File dir (d);
        if (! dir.isDirectory())
        {   // drive unplugged: keep its entries, mark missing
            const ScopedLock sl (lock);
            for (auto& e : entries) if (e.path.startsWith (d + "/")) e.missing = true;
            continue;
        }
        int added = 0;
        for (const auto& it : RangedDirectoryIterator (dir, true, "*", File::findFiles))
        {
            if (threadShouldExit() || rescanRequested) return;
            const File f = it.getFile();
            if (! wanted (f)) continue;
            if (f.getFullPathName().contains ("/__MACOSX/")) continue;
            const auto key = f.getFullPathName().toStdString();
            seen[key] = true;
            const ScopedLock sl (lock);
            auto found = byPath.find (key);
            const int64 sz = it.getFileSize(), mt = it.getModificationTime().toMilliseconds();
            if (found != byPath.end())
            {
                auto& e = entries[(size_t) found->second];
                e.missing = false;
                if (e.size != sz || e.mtime != mt) { e.size = sz; e.mtime = mt; e.analysed = false; }
                continue;
            }
            Entry e;
            e.path = f.getFullPathName(); e.name = f.getFileNameWithoutExtension();
            e.folder = f.getParentDirectory().getFileName(); e.size = sz; e.mtime = mt;
            e.sortName = e.name.toLowerCase().toStdString(); e.sortFolder = e.folder.toLowerCase().toStdString();
            e.searchText = makeSearchText (e.path, dirs);
            e.abletonMade = ss::isAbletonCreated (key);
            byPath[key] = (int) entries.size();
            entries.push_back (std::move (e));
            total = (int) entries.size();
            if (++added % 500 == 0) ++version;
        }
    }
    // files deleted from folders that are online
    {
        StringArray online;
        for (auto& d : dirs) if (File (d).isDirectory()) online.add (d + "/");
        const ScopedLock sl (lock);
        for (auto& e : entries)
        {
            bool on = false;
            for (auto& d : online) if (e.path.startsWith (d)) { on = true; break; }
            if (on && seen.find (e.path.toStdString()) == seen.end()) e.missing = true;
        }
    }
    dirty = true; ++version;
}

void Library::analyseAll()
{
    std::vector<int> todo;
    {
        const ScopedLock sl (lock);
        for (int i = 0; i < (int) entries.size(); ++i) if (! entries[(size_t) i].analysed && ! entries[(size_t) i].missing) todo.push_back (i);
        analysedCount = (int) entries.size() - (int) todo.size();
    }
    toAnalyse = (int) todo.size();
    if (todo.empty()) return;

    const int nThreads = jlimit (1, 3, SystemStats::getNumCpus() / 3);
    std::atomic<size_t> next { 0 };
    struct Worker : public Thread
    {
        Library& lib; std::vector<int>& todo; std::atomic<size_t>& next;
        Worker (Library& l, std::vector<int>& t, std::atomic<size_t>& n) : Thread ("Sample Scout analysis"), lib (l), todo (t), next (n) {}
        void run() override
        {
            AudioFormatManager fm; fm.registerBasicFormats();
            while (! threadShouldExit() && ! lib.threadShouldExit())
            {
                const size_t k = next++;
                if (k >= todo.size()) break;
                String path;
                { const ScopedLock sl (lib.lock); if (todo[k] < (int) lib.entries.size()) path = lib.entries[(size_t) todo[k]].path; }
                if (path.isEmpty()) continue;
                bool ok = false;
                auto res = Library::analyseFile (fm, File (path), ok);
                {
                    const ScopedLock sl (lib.lock);
                    if (todo[k] < (int) lib.entries.size() && lib.entries[(size_t) todo[k]].path == path)
                    {
                        auto& e = lib.entries[(size_t) todo[k]];
                        if (ok) e.res = res; else e.missing = true;
                        e.analysed = true;
                    }
                }
                ++lib.analysedCount;
                if (lib.analysedCount % 200 == 0) { ++lib.version; lib.dirty = true; }
            }
        }
    };
    OwnedArray<Worker> workers;
    for (int i = 0; i < nThreads; ++i) { workers.add (new Worker (*this, todo, next)); workers.getLast()->startThread (Thread::Priority::low); }
    double lastSave = Time::getMillisecondCounterHiRes();
    while (! threadShouldExit())
    {
        bool running = false;
        for (auto* w : workers) running |= w->isThreadRunning();
        if (! running) break;
        if (Time::getMillisecondCounterHiRes() - lastSave > 30000) { save(); lastSave = Time::getMillisecondCounterHiRes(); }
        wait (200);
    }
    for (auto* w : workers) w->stopThread (4000);
    ++version; dirty = true;
}

//==============================================================================
void Library::save()
{
    // std::string appends are amortised O(1); juce::String appends rescan the whole string (O(n^2) over 20 MB).
    std::string out;
    int n = 0;
    {
        const ScopedLock sl (lock);
        out.reserve (entries.size() * 220 + 1024);
        out += "SSLIB4\n";
        for (auto& f : folders) { out += "F\t"; out += f.toStdString(); out += "\n"; }
        n = (int) entries.size();
        dirty = false;
    }
    char num[256];
    for (int start = 0; start < n; start += 2000)
    {
        const ScopedLock sl (lock);                    // short holds only
        for (int i = start; i < jmin (n, start + 2000, (int) entries.size()); ++i)
        {
            const auto& e = entries[(size_t) i];
            const auto& r = e.res;
            out += "E\t"; out += e.path.toStdString();
            std::snprintf (num, sizeof num, "\t%lld\t%lld\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%.2f\t%.3f\t%.1f\t%d%d\t%d\t%.1f\t%d\t%.1f\t%.1f\t%.1f\t%d\n",
                           (long long) e.size, (long long) e.mtime, (int) e.analysed, (int) e.favourite, e.typeOverride, e.type2Override,
                           r.type, r.type2, r.rootMidi, r.keyPc, r.keyQuality, r.pitchConfidence, r.lengthSec, r.loudness,
                           (int) r.keyFromName, (int) r.typeFromName, r.onsets, r.tailDb, (int) r.isLoop, r.loopScore, r.windowEndDb, r.laterDb, r.reattacks);
            out += num;
        }
    }
    const auto f = storageFile();
    f.getParentDirectory().createDirectory();
    const auto tmp = f.getSiblingFile ("library.tmp");
    {
        FileOutputStream os (tmp);
        if (! os.openedOk()) return;
        os.setPosition (0); os.truncate();
        os.write (out.data(), out.size());
        os.flush();
        if (os.getStatus().failed()) return;
    }
    tmp.moveFileTo (f);
}

void Library::load()
{
    const auto f = storageFile();
    if (! f.existsAsFile()) return;
    MemoryBlock mb;
    if (! f.loadFileAsData (mb)) return;
    const char* p = (const char*) mb.getData();
    const char* end = p + mb.getSize();
    auto nextLine = [&] (std::string& line) { if (p >= end) return false; const char* q = (const char*) std::memchr (p, '\n', (size_t) (end - p)); if (! q) q = end; line.assign (p, q); p = q + 1; return true; };
    std::string line;
    if (! nextLine (line) || (line != "SSLIB1" && line != "SSLIB2" && line != "SSLIB3" && line != "SSLIB4")) return;
    std::vector<Entry> loaded; StringArray dirs;
    std::vector<std::string> t; t.reserve (20);
    while (nextLine (line))
    {
        t.clear(); size_t s = 0;
        for (;;) { const size_t k = line.find ('\t', s); t.push_back (line.substr (s, k == std::string::npos ? std::string::npos : k - s)); if (k == std::string::npos) break; s = k + 1; }
        if (t.size() >= 2 && t[0] == "F") { dirs.addIfNotAlreadyThere (String::fromUTF8 (t[1].c_str())); continue; }
        if (t.size() < 17 || t[0] != "E") continue;
        Entry e;
        e.path = String::fromUTF8 (t[1].c_str());
        const auto slash = t[1].find_last_of ('/');
        const std::string file = slash == std::string::npos ? t[1] : t[1].substr (slash + 1);
        const auto dot = file.find_last_of ('.');
        e.name = String::fromUTF8 ((dot == std::string::npos ? file : file.substr (0, dot)).c_str());
        if (slash != std::string::npos) { const auto parent = t[1].substr (0, slash); const auto s2 = parent.find_last_of ('/'); e.folder = String::fromUTF8 ((s2 == std::string::npos ? parent : parent.substr (s2 + 1)).c_str()); }
        e.sortName = e.name.toLowerCase().toStdString(); e.sortFolder = e.folder.toLowerCase().toStdString();
        e.size = std::atoll (t[2].c_str()); e.mtime = std::atoll (t[3].c_str()); e.analysed = std::atoi (t[4].c_str()) != 0;
        e.favourite = std::atoi (t[5].c_str()) != 0; e.typeOverride = std::atoi (t[6].c_str()); e.type2Override = std::atoi (t[7].c_str());
        auto& r = e.res;
        r.type = std::atoi (t[8].c_str()); r.type2 = std::atoi (t[9].c_str()); r.rootMidi = std::atoi (t[10].c_str());
        r.rootPc = r.rootMidi >= 0 ? r.rootMidi % 12 : -1; r.keyPc = std::atoi (t[11].c_str()); r.keyQuality = std::atoi (t[12].c_str());
        r.pitchConfidence = (float) std::atof (t[13].c_str()); r.lengthSec = (float) std::atof (t[14].c_str()); r.loudness = (float) std::atof (t[15].c_str());
        r.keyFromName = t[16].size() > 0 && t[16][0] == '1'; r.typeFromName = t[16].size() > 1 && t[16][1] == '1';
        if (t.size() >= 21) { r.onsets = std::atoi (t[17].c_str()); r.tailDb = (float) std::atof (t[18].c_str()); r.isLoop = t[19] == "1"; r.loopScore = (float) std::atof (t[20].c_str()); }
        if (t.size() >= 23) { r.windowEndDb = (float) std::atof (t[21].c_str()); r.laterDb = (float) std::atof (t[22].c_str()); }
        if (t.size() >= 24) r.reattacks = std::atoi (t[23].c_str());
        if (e.analysed) { if (ss::refreshFromName (r, t[1])) e.analysed = false; else ss::classifyShape (r, t[1]); }   // newer rules apply to the saved library too
        loaded.push_back (std::move (e));
    }
    for (auto& e : loaded) { e.searchText = makeSearchText (e.path, dirs); e.abletonMade = ss::isAbletonCreated (e.path.toStdString()); }
    const ScopedLock sl (lock);
    folders = dirs;
    entries = std::move (loaded);
    byPath.clear();
    for (int i = 0; i < (int) entries.size(); ++i) byPath[entries[(size_t) i].path.toStdString()] = i;
    total = (int) entries.size();
}
