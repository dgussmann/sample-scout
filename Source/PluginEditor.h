#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace ui
{
class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (13.0f); }
};

class Waveform : public juce::Component
{
public:
    explicit Waveform (SampleScoutProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    float xOf (float frac) const { return 4.0f + frac * (getWidth() - 8.0f); }
    float fracOf (float x) const { return juce::jlimit (0.0f, 1.0f, (x - 4.0f) / (getWidth() - 8.0f)); }
    SampleScoutProcessor& proc;
    const char* dragging = nullptr;
};

// "drag to Ableton" handle for the loaded sample
class DragHandle : public juce::Component
{
public:
    explicit DragHandle (SampleScoutProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    SampleScoutProcessor& proc;
    bool dragging = false;
};

struct Knob : public juce::Component
{
    Knob (const juce::String& name);
    void resized() override;
    juce::Slider slider; juce::Label label;
};
}

class SampleScoutEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer,
                          private juce::TableListBoxModel
{
public:
    explicit SampleScoutEditor (SampleScoutProcessor&);
    ~SampleScoutEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void refilter (bool keepSelection);
    void updateInfo();

    // sample table
    int getNumRows() override;
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int col, int w, int h, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void cellClicked (int row, int col, const juce::MouseEvent&) override;
    void sortOrderChanged (int col, bool forwards) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&, juce::StringArray& files, bool& canMove) override;
    juce::String dragPath;

    // folder list
    void folderSelected (int row);
    int folderRows() const { return 2 + folders.size(); }
    struct FolderModel;
    std::unique_ptr<FolderModel> folderModel;
    SampleScoutProcessor& proc;
    ui::Look look;
    juce::StringArray folders;
    int folderRow = 0;

    juce::ListBox folderList;
    juce::TextButton addFolder { "+ Add folder" }, rescan { "Rescan" }, removeFolder { "Remove" };
    juce::TextEditor search;
    juce::ComboBox typeBox, keyBox, qualityBox, lengthBox, shapeBox;
    juce::ToggleButton chordsOnly { "Chords" }, hideAbleton { "Hide Ableton-made audio" };
    juce::TextButton clearBtn { "Clear" };
    juce::Label countLabel, statusLabel, infoLabel, resultLabel;
    juce::TableListBox table;
    ui::Waveform wave;
    ui::DragHandle dragHandle { proc };
    juce::MidiKeyboardComponent keyboard;

    juce::ComboBox songKey, songScale, mode, autoGain;
    juce::Label songKeyL, modeL, autoGainL;
    ui::Knob octave { "OCTAVE" }, fine { "FINE" }, attack { "ATTACK" }, decay { "DECAY" }, sustain { "SUSTAIN" },
             release { "RELEASE" }, gain { "GAIN" }, velSens { "VELOCITY" };
    juce::ToggleButton oneShot { "One shot" }, loop { "Loop" }, drumsFixed { "Drums fixed pitch" };

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SA>> sAtt; std::vector<std::unique_ptr<CA>> cAtt; std::vector<std::unique_ptr<BA>> bAtt;

    std::vector<int> rows;
    int sortColumn = 1; bool sortForward = true;
    int lastVersion = -1; double lastRefilter = 0;
    bool suppressSelection = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String lastSamplePath;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScoutEditor)
};
