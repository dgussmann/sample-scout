// Sample Scout - sample library: folders, background scanning/analysis, saved index, filtering.
// One library is shared by every Sample Scout instance (SharedResourcePointer).
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include "Analysis.h"

struct Entry
{
    juce::String path, name, folder;      // folder = parent folder name (shown in the list)
    std::string sortName, sortFolder;     // lowercase copies for fast sorting
    std::string searchText;               // lowercase: every folder below the library folder + the file name
    juce::int64 size = 0, mtime = 0;
    bool analysed = false, favourite = false, missing = false, abletonMade = false;
    int typeOverride = -1, type2Override = -1;
    ss::Result res;
    int type() const  { return typeOverride >= 0 ? typeOverride : res.type; }
    int type2() const { return type2Override >= 0 ? type2Override : res.type2; }
};

struct Filter
{
    juce::String search, folderPrefix;    // folderPrefix "" = all folders
    int type = -1;                        // -1 any
    int keyPc = -1;                       // -1 any, -2 = fits the song key
    int quality = 0;                      // 0 any, 1 single note, 2 major, 3 minor
    int length = 0;                       // 0 any, 1 < 1 s, 2 < 4 s, 3 > 4 s
    int shape = 0;                        // 0 any, 1 one-shots, 2 loops
    bool favouritesOnly = false, chordsOnly = false, hideAbleton = false;
    int songPc = 0; bool songMinor = true;
};

class Library : private juce::Thread
{
public:
    Library();
    ~Library() override;

    juce::StringArray getFolders() const;
    void addFolder (const juce::File&);
    void removeFolder (const juce::String&);
    void rescan();

    std::vector<int> filter (const Filter&, int* hiddenAbleton = nullptr) const;
    void sort (std::vector<int>& idx, int column, bool forward) const;   // 1 name, 2 type, 3 type2, 4 key, 5 length, 6 folder, 7 favourite
    Entry get (int index) const;                       // copy (thread-safe)
    int findPath (const juce::String& path) const;     // -1 if unknown
    void setFavourite (int index, bool);
    void setTypeOverride (int index, int type, int type2);
    int size() const;

    // progress
    std::atomic<int> total { 0 }, analysedCount { 0 }, toAnalyse { 0 };
    std::atomic<bool> scanning { false }, tailPassRunning { false };
    std::atomic<int> version { 0 };                    // bumps whenever entries change

    static juce::File storageFile();
    static ss::Result analyseFile (juce::AudioFormatManager&, const juce::File&, bool& ok);
    static float tailRmsDb (juce::AudioFormatReader&);
    static float rmsDb (juce::AudioFormatReader&, juce::int64 start, int len);
    static std::vector<float> laterReadings (juce::AudioFormatReader&);   // 24 short readings after the first 4 s

private:
    void run() override;
    void load();
    void save();
    void walkFolders();
    void analyseAll();
    void tailPass();                      // older libraries: measure file endings for one-shot / loop

    mutable juce::CriticalSection lock;
    juce::StringArray folders;
    std::vector<Entry> entries;
    std::unordered_map<std::string, int> byPath;
    std::atomic<bool> rescanRequested { false }, dirty { false };
    juce::WaitableEvent wake;
};
