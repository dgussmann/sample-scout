#include "Library.h"

using namespace juce;

namespace
{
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
    load();
    if (folders.isEmpty())
    {
        const File san ("/Volumes/SAN DISK/Samples");
        if (san.isDirectory()) folders.add (san.getFullPathName());
    }
    rescanRequested = true;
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

std::vector<int> Library::filter (const Filter& f) const
{
    StringArray words; words.addTokens (f.search.toLowerCase(), " ", "");
    words.removeEmptyStrings();
    std::vector<int> out;
    const ScopedLock sl (lock);
    out.reserve (entries.size());
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (f.folderPrefix.isNotEmpty() && ! e.path.startsWith (f.folderPrefix)) continue;
        if (f.favouritesOnly && ! e.favourite) continue;
        if (f.type >= 0 && e.type() != f.type) continue;
        if (f.chordsOnly && e.type2() != ss::Chord) continue;
        if (f.quality > 0 && e.res.keyQuality != f.quality) continue;
        if (f.keyPc >= 0 && e.res.keyPc != f.keyPc) continue;
        if (f.keyPc == -2 && ! fitsSongKey (e, f.songPc, f.songMinor)) continue;
        if (f.length == 1 && e.res.lengthSec >= 1.0f) continue;
        if (f.length == 2 && e.res.lengthSec >= 4.0f) continue;
        if (f.length == 3 && e.res.lengthSec < 4.0f) continue;
        bool ok = true;
        for (auto& w : words)
            if (! e.name.containsIgnoreCase (w) && ! e.folder.containsIgnoreCase (w)
                && ! String (ss::typeName (e.type())).equalsIgnoreCase (w)) { ok = false; break; }
        if (ok) out.push_back (i);
    }
    return out;
}

void Library::sort (std::vector<int>& idx, int column, bool forward) const
{
    const ScopedLock sl (lock);
    auto key = [&] (int i) -> const Entry& { return entries[(size_t) i]; };
    auto cmp = [&] (int a, int b)
    {
        const Entry& x = key (a); const Entry& y = key (b);
        int r = 0;
        switch (column)
        {
            case 2: r = x.type() - y.type(); break;
            case 3: r = x.type2() - y.type2(); break;
            case 4: r = (x.res.keyPc * 4 + x.res.keyQuality) - (y.res.keyPc * 4 + y.res.keyQuality); break;
            case 5: r = x.res.lengthSec < y.res.lengthSec ? -1 : (x.res.lengthSec > y.res.lengthSec ? 1 : 0); break;
            case 6: r = x.folder.compareNatural (y.folder); break;
            case 7: r = (int) y.favourite - (int) x.favourite; break;
            default: break;
        }
        if (r == 0) r = x.name.compareNatural (y.name);
        return forward ? r < 0 : r > 0;
    };
    std::stable_sort (idx.begin(), idx.end(), cmp);
}

//==============================================================================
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
    return ss::analyse (mono.data(), n, sr, (double) total / sr, file.getFullPathName().toStdString());
}

void Library::run()
{
    double lastSave = Time::getMillisecondCounterHiRes();
    while (! threadShouldExit())
    {
        if (rescanRequested.exchange (false))
        {
            scanning = true;
            walkFolders();
            analyseAll();
            scanning = false;
            save();
            lastSave = Time::getMillisecondCounterHiRes();
        }
        if (dirty && Time::getMillisecondCounterHiRes() - lastSave > 5000) { save(); lastSave = Time::getMillisecondCounterHiRes(); }
        wake.wait (1000);
    }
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
            byPath[key] = (int) entries.size();
            entries.push_back (std::move (e));
            total = (int) entries.size();
            if (++added % 500 == 0) ++version;
        }
    }
    // files deleted from folders that are online
    {
        const ScopedLock sl (lock);
        for (auto& e : entries)
        {
            bool online = false;
            for (auto& d : dirs) if (e.path.startsWith (d + "/") && File (d).isDirectory()) online = true;
            if (online && seen.find (e.path.toStdString()) == seen.end()) e.missing = true;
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

    const int nThreads = jlimit (1, 8, SystemStats::getNumCpus() - 1);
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
    String out;
    {
        const ScopedLock sl (lock);
        out.preallocateBytes ((size_t) entries.size() * 200 + 1024);
        out << "SSLIB1\n";
        for (auto& f : folders) out << "F\t" << f << "\n";
        for (auto& e : entries)
        {
            const auto& r = e.res;
            out << "E\t" << e.path << "\t" << e.size << "\t" << e.mtime << "\t" << (int) e.analysed << "\t" << (int) e.favourite
                << "\t" << e.typeOverride << "\t" << e.type2Override << "\t" << r.type << "\t" << r.type2 << "\t" << r.rootMidi
                << "\t" << r.keyPc << "\t" << r.keyQuality << "\t" << String (r.pitchConfidence, 2) << "\t" << String (r.lengthSec, 3)
                << "\t" << String (r.loudness, 1) << "\t" << (int) r.keyFromName << (int) r.typeFromName << "\n";
        }
        dirty = false;
    }
    const auto f = storageFile();
    f.getParentDirectory().createDirectory();
    const auto tmp = f.getSiblingFile ("library.tmp");
    if (tmp.replaceWithText (out, false, false, "\n")) tmp.moveFileTo (f);
}

void Library::load()
{
    const auto f = storageFile();
    if (! f.existsAsFile()) return;
    StringArray lines; f.readLines (lines);
    if (lines.isEmpty() || lines[0] != "SSLIB1") return;
    const ScopedLock sl (lock);
    for (int li = 1; li < lines.size(); ++li)
    {
        StringArray t; t.addTokens (lines[li], "\t", "");
        if (t.size() >= 2 && t[0] == "F") { folders.addIfNotAlreadyThere (t[1]); continue; }
        if (t.size() < 17 || t[0] != "E") continue;
        Entry e;
        e.path = t[1]; e.name = File (e.path).getFileNameWithoutExtension(); e.folder = File (e.path).getParentDirectory().getFileName();
        e.size = t[2].getLargeIntValue(); e.mtime = t[3].getLargeIntValue(); e.analysed = t[4].getIntValue() != 0;
        e.favourite = t[5].getIntValue() != 0; e.typeOverride = t[6].getIntValue(); e.type2Override = t[7].getIntValue();
        auto& r = e.res;
        r.type = t[8].getIntValue(); r.type2 = t[9].getIntValue(); r.rootMidi = t[10].getIntValue();
        r.rootPc = r.rootMidi >= 0 ? r.rootMidi % 12 : -1; r.keyPc = t[11].getIntValue(); r.keyQuality = t[12].getIntValue();
        r.pitchConfidence = t[13].getFloatValue(); r.lengthSec = t[14].getFloatValue(); r.loudness = t[15].getFloatValue();
        r.keyFromName = t[16].substring (0, 1) == "1"; r.typeFromName = t[16].substring (1, 2) == "1";
        byPath[e.path.toStdString()] = (int) entries.size();
        entries.push_back (std::move (e));
    }
    total = (int) entries.size();
}
