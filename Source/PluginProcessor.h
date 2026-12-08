#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Library.h"
#include "PitchMap.h"

struct SampleData : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<SampleData>;
    juce::AudioBuffer<float> buf;      // 1 or 2 channels
    double sr = 44100;
    juce::String path, name;
    ss::Result res;
    int type = 0, type2 = 0;
    std::vector<float> peaks;          // waveform overview (max abs per column)
};

class SampleScoutProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    SampleScoutProcessor();
    ~SampleScoutProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // load a sample (message thread). preview = also audition it once.
    bool loadSample (const juce::String& path, bool preview);
    void preview();
    void stopPreview() { previewRequest = -1; }
    SampleData::Ptr getSample() const { const juce::SpinLock::ScopedLockType l (sampleLock); return current; }
    void refreshSampleInfo();          // pick up type overrides from the library
    float autoGainDb() const;

    juce::SharedResourcePointer<Library> library;
    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    std::atomic<float> playhead[4] { { -1 }, { -1 }, { -1 }, { -1 } };   // for the waveform display (fractions)

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void startVoice (int note, float velocity, bool isPreview);
    void stopVoices (int note);

    struct Voice
    {
        bool active = false, preview = false, released = false;
        int note = -1;
        double pos = 0, inc = 1;
        float vel = 1;
        juce::ADSR adsr;
        SampleData* s = nullptr;
        juce::uint32 age = 0;
    };
    std::array<Voice, 24> voices;
    juce::uint32 ageCounter = 0;

    juce::AudioFormatManager formats;
    mutable juce::SpinLock sampleLock;
    SampleData::Ptr current;
    juce::ReferenceCountedArray<SampleData> graveyard;     // keeps old samples alive until no voice uses them
    std::atomic<int> previewRequest { -1 };
    double hostRate = 44100;
    juce::LinearSmoothedValue<float> gainSmooth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScoutProcessor)
};
