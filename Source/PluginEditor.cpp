#include "PluginEditor.h"

using namespace juce;

namespace
{
const Colour kBg (0xff141519), kPanel (0xff1c1e24), kRowA (0xff1a1c21), kRowB (0xff1e2026), kSel (0xff3a2a1a),
             kText (0xffd4d7de), kDim (0xff7f8696), kAccent (0xffffa040), kLine (0xff2a2d35);
const StringArray kKeys { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

Colour typeColour (int t)
{
    switch (t)
    {
        case ss::Kick: case ss::Snare: case ss::Clap: case ss::Hat: case ss::Cymbal: case ss::Perc: case ss::DLoop: return Colour (0xff6fb6ff);
        case ss::Bass808: case ss::Bass: return Colour (0xffff6f6f);
        case ss::Keys: case ss::Pad: case ss::Lead: case ss::Pluck: case ss::Synth: case ss::MLoop: return Colour (0xff8ee07a);
        case ss::Vocal: return Colour (0xffe58bff);
        case ss::FX: return Colour (0xffffd36b);
        default: return kDim;
    }
}
String lenText (float s) { return s < 1.0f ? String ((int) std::round (s * 1000)) + " ms" : String (s, s < 10 ? 2 : 1) + " s"; }
}

namespace ui
{
Look::Look()
{
    setColour (ComboBox::backgroundColourId, Colour (0xff24272e));
    setColour (ComboBox::textColourId, kText);
    setColour (ComboBox::outlineColourId, Colour (0xff33373f));
    setColour (PopupMenu::backgroundColourId, Colour (0xff202228));
    setColour (PopupMenu::textColourId, kText);
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff3a3d46));
    setColour (TextEditor::backgroundColourId, Colour (0xff24272e));
    setColour (TextEditor::textColourId, kText);
    setColour (TextEditor::outlineColourId, Colour (0xff33373f));
    setColour (TextEditor::focusedOutlineColourId, kAccent);
    setColour (TextButton::buttonColourId, Colour (0xff2a2d35));
    setColour (TextButton::textColourOffId, kText);
    setColour (Label::textColourId, kText);
    setColour (ToggleButton::textColourId, kText);
    setColour (ToggleButton::tickColourId, kAccent);
    setColour (ListBox::backgroundColourId, kPanel);
    setColour (TableHeaderComponent::backgroundColourId, Colour (0xff22252c));
    setColour (TableHeaderComponent::textColourId, kDim);
    setColour (TableHeaderComponent::outlineColourId, kLine);
    setColour (ScrollBar::thumbColourId, Colour (0xff3a3d46));
    setColour (Slider::textBoxTextColourId, kText);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&)
{
    const auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3);
    const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    Path track; track.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true);
    g.setColour (Colour (0xff2c2f37)); g.strokePath (track, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));
    Path val; val.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, a0 + pos * (a1 - a0), true);
    g.setColour (kAccent); g.strokePath (val, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));
    const float ang = a0 + pos * (a1 - a0);
    g.setColour (kText);
    g.drawLine (c.x + std::sin (ang) * (rad * 0.25f), c.y - std::cos (ang) * (rad * 0.25f),
                c.x + std::sin (ang) * (rad - 6), c.y - std::cos (ang) * (rad - 6), 2.0f);
}

Knob::Knob (const String& name)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 15);
    slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    slider.setColour (Slider::textBoxTextColourId, kText);
    label.setText (name, dontSendNotification);
    label.setJustificationType (Justification::centred);
    label.setFont (FontOptions (10.5f, Font::bold));
    label.setColour (Label::textColourId, kDim);
    addAndMakeVisible (slider); addAndMakeVisible (label);
}
void Knob::resized() { auto r = getLocalBounds(); label.setBounds (r.removeFromTop (13)); slider.setBounds (r); }

//==============================================================================
Waveform::Waveform (SampleScoutProcessor& p) : proc (p) {}

void Waveform::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff111216)); g.fillRoundedRectangle (b, 5);
    auto s = proc.getSample();
    if (s == nullptr)
    {
        g.setColour (kDim); g.setFont (FontOptions (13.0f));
        g.drawText ("Click a sample to load it", getLocalBounds(), Justification::centred);
        return;
    }
    const auto P = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const float st = P ("start"), en = P ("end"), lp = P ("loopStart");
    const bool loop = P ("loop") > 0.5f;
    const float mid = b.getCentreY(), half = b.getHeight() * 0.45f;
    const int cols = (int) s->peaks.size();
    float mx = 0.001f; for (float v : s->peaks) mx = jmax (mx, v);
    Path wf;
    for (int x = 0; x < getWidth() - 8; ++x)
    {
        const int c = jmin (cols - 1, x * cols / jmax (1, getWidth() - 8));
        const float v = s->peaks[(size_t) c] / mx * half;
        wf.addRectangle (4.0f + x, mid - v, 1.0f, jmax (1.0f, 2 * v));
    }
    g.setColour (typeColour (s->type).withAlpha (0.85f)); g.fillPath (wf);
    // shaded trimmed regions
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRect (Rectangle<float> (b.getX(), b.getY(), xOf (st) - b.getX(), b.getHeight()));
    g.fillRect (Rectangle<float> (xOf (en), b.getY(), b.getRight() - xOf (en), b.getHeight()));
    auto marker = [&] (float f, Colour col, const String& txt)
    {
        g.setColour (col); g.drawVerticalLine ((int) xOf (f), b.getY(), b.getBottom());
        g.setFont (FontOptions (10.0f, Font::bold));
        const bool right = xOf (f) > b.getRight() - 90;
        g.drawText (txt, Rectangle<float> (right ? xOf (f) - 93 : xOf (f) + 3, txt.startsWith ("LOOP") ? b.getBottom() - 14 : b.getY() + 2, 90, 12),
                    right ? Justification::right : Justification::left);
    };
    const float lenMs = s->buf.getNumSamples() / (float) s->sr * 1000.0f;
    marker (st, kAccent, ("START " + String ((int) (st * lenMs)) + " ms"));
    marker (en, kAccent, ("END " + String ((int) (en * lenMs)) + " ms"));
    if (loop) marker (lp, Colour (0xff6fdc6f), ("LOOP " + String ((int) (lp * lenMs)) + " ms"));
    g.setColour (Colours::white.withAlpha (0.8f));
    for (auto& ph : proc.playhead)
    {
        const float f = ph.load();
        if (f >= 0) g.drawVerticalLine ((int) xOf (f), b.getY(), b.getBottom());
    }
}

void Waveform::mouseDown (const MouseEvent& e)
{
    const auto P = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const float x = (float) e.x;
    struct C { const char* id; float d; } cands[] = { { "start", std::abs (x - xOf (P ("start"))) }, { "end", std::abs (x - xOf (P ("end"))) },
                                                      { "loopStart", P ("loop") > 0.5f ? std::abs (x - xOf (P ("loopStart"))) : 1e9f } };
    const C* best = &cands[0];
    for (auto& c : cands) if (c.d < best->d) best = &c;
    dragging = best->id;
    if (auto* p = proc.apvts.getParameter (dragging)) p->beginChangeGesture();
    mouseDrag (e);
}
void Waveform::mouseDrag (const MouseEvent& e)
{
    if (dragging == nullptr) return;
    if (auto* p = proc.apvts.getParameter (dragging)) p->setValueNotifyingHost (fracOf ((float) e.x));
    repaint();
}
void Waveform::mouseUp (const MouseEvent& e)
{
    if (dragging != nullptr) if (auto* p = proc.apvts.getParameter (dragging)) p->endChangeGesture();
    dragging = nullptr;
    if (e.mouseWasClicked() && e.getNumberOfClicks() == 1) proc.preview();
}
void DragHandle::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    const bool has = proc.getSample() != nullptr;
    g.setColour (has ? kAccent.withAlpha (isMouseOver() ? 0.35f : 0.2f) : Colour (0xff24272e));
    g.fillRoundedRectangle (b, 4);
    g.setColour (has ? kAccent : kDim);
    g.drawRoundedRectangle (b, 4, 1);
    g.setFont (FontOptions (11.5f, Font::bold));
    g.drawText (String::fromUTF8 ("\xe2\x87\xb1  DRAG TO ABLETON"), getLocalBounds(), Justification::centred);
}

void DragHandle::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 4) return;
    auto s = proc.getSample();
    if (s == nullptr || ! File (s->path).existsAsFile()) return;
    dragging = true;
    DragAndDropContainer::performExternalDragDropOfFiles ({ s->path }, false, this, [this] { dragging = false; });
}
} // namespace ui

//==============================================================================
struct SampleScoutEditor::FolderModel : public ListBoxModel
{
    SampleScoutEditor& ed;
    explicit FolderModel (SampleScoutEditor& e) : ed (e) {}
    int getNumRows() override { return ed.folderRows(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        if (selected) g.fillAll (kSel);
        g.setColour (row < 2 ? kAccent : kText);
        g.setFont (FontOptions (13.0f, row < 2 ? Font::bold : Font::plain));
        String t = row == 0 ? "All samples" : row == 1 ? String::fromUTF8 ("\xe2\x98\x85 Favourites") : File (ed.folders[row - 2]).getFileName();
        if (row >= 2 && ! File (ed.folders[row - 2]).isDirectory()) t << "  (offline)";
        g.drawText (t, 10, 0, w - 14, h, Justification::centredLeft, true);
    }
    void listBoxItemClicked (int row, const MouseEvent&) override { ed.folderSelected (row); }
};

SampleScoutEditor::SampleScoutEditor (SampleScoutProcessor& p)
    : AudioProcessorEditor (p), proc (p), wave (p), keyboard (p.keyboardState, MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&look);
    folderModel = std::make_unique<FolderModel> (*this);
    folders = proc.library->getFolders();
    folderList.setModel (folderModel.get());
    folderList.setRowHeight (24);
    addAndMakeVisible (folderList);
    for (auto* b : { &addFolder, &rescan, &removeFolder }) addAndMakeVisible (*b);
    addFolder.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Add a sample folder", File ("/Volumes"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.isDirectory()) { proc.library->addFolder (f); folders = proc.library->getFolders(); folderList.updateContent(); }
        });
    };
    rescan.onClick = [this] { proc.library->rescan(); };
    removeFolder.onClick = [this]
    {
        if (folderRow < 2) return;
        proc.library->removeFolder (folders[folderRow - 2]);
        folders = proc.library->getFolders(); folderList.updateContent(); folderSelected (0);
    };

    search.setTextToShowWhenEmpty ("Search names and folders (e.g. kercha bass)...", kDim);
    search.onTextChange = [this] { refilter (false); };
    addAndMakeVisible (search);

    typeBox.addItem ("Any type", 1);
    for (int t = 1; t < ss::NumTypes; ++t) typeBox.addItem (ss::typeName (t), t + 1);
    keyBox.addItem ("Any key", 1); keyBox.addItem ("In song key", 2);
    for (int k = 0; k < 12; ++k) keyBox.addItem (kKeys[k], k + 3);
    qualityBox.addItemList ({ "Major / minor / note", "Single note", "Major", "Minor" }, 1);
    lengthBox.addItemList ({ "Any length", "Under 1 s", "Under 4 s", "Over 4 s" }, 1);
    shapeBox.addItemList ({ "One-shots & loops", "One-shots", "Loops" }, 1);
    for (auto* c : { &typeBox, &keyBox, &qualityBox, &lengthBox, &shapeBox })
    {
        c->setSelectedId (1, dontSendNotification);
        c->onChange = [this] { refilter (false); };
        addAndMakeVisible (*c);
    }
    chordsOnly.onClick = [this] { refilter (false); };
    hideAbleton.setTooltip ("Hide recordings, freezes, consolidated / processed and imported audio from Ableton projects");
    hideAbleton.setToggleState ((bool) proc.apvts.state.getProperty ("hideAbleton", false), dontSendNotification);
    hideAbleton.onClick = [this]
    {
        proc.apvts.state.setProperty ("hideAbleton", hideAbleton.getToggleState(), nullptr);
        refilter (false);
    };
    addAndMakeVisible (hideAbleton);
    addAndMakeVisible (chordsOnly);
    clearBtn.onClick = [this]
    {
        search.clear();
        for (auto* c : { &typeBox, &keyBox, &qualityBox, &lengthBox, &shapeBox }) c->setSelectedId (1, dontSendNotification);
        chordsOnly.setToggleState (false, dontSendNotification);
        refilter (false);
    };
    addAndMakeVisible (clearBtn);
    for (auto* l : { &countLabel, &statusLabel, &infoLabel }) { l->setFont (FontOptions (12.0f)); addAndMakeVisible (*l); }
    countLabel.setColour (Label::textColourId, kDim);
    resultLabel.setFont (FontOptions (15.0f, Font::bold));
    resultLabel.setColour (Label::textColourId, kAccent);
    addAndMakeVisible (resultLabel);
    statusLabel.setColour (Label::textColourId, kDim);
    infoLabel.setFont (FontOptions (14.0f, Font::bold));

    auto& h = table.getHeader();
    h.addColumn (String::fromUTF8 ("\xe2\x98\x85"), 7, 26, 26, 26, TableHeaderComponent::notResizable | TableHeaderComponent::sortable);
    h.addColumn ("Name", 1, 330, 120, 900);
    h.addColumn ("Type", 2, 70);
    h.addColumn ("Type 2", 3, 62);
    h.addColumn ("Key", 4, 52);
    h.addColumn ("Length", 5, 64);
    h.addColumn ("Folder", 6, 200, 80, 600);
    h.setSortColumnId (1, true);
    table.setModel (this);
    table.setRowHeight (22);
    table.setColour (ListBox::backgroundColourId, kPanel);
    table.setMultipleSelectionEnabled (false);
    addAndMakeVisible (table);

    addAndMakeVisible (wave);
    addAndMakeVisible (dragHandle);
    keyboard.setAvailableRange (24, 96);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyWidth (14.0f);
    addAndMakeVisible (keyboard);

    songKey.addItemList (kKeys, 1); songScale.addItemList ({ "Major", "Minor" }, 1);
    mode.addItemList ({ "Keyboard", "Song key" }, 1); autoGain.addItemList ({ "Match", "Off" }, 1);
    auto& st = proc.apvts;
    cAtt.push_back (std::make_unique<CA> (st, "songKey", songKey));
    cAtt.push_back (std::make_unique<CA> (st, "songScale", songScale));
    cAtt.push_back (std::make_unique<CA> (st, "mode", mode));
    cAtt.push_back (std::make_unique<CA> (st, "autoGain", autoGain));
    for (auto* c : { &songKey, &songScale, &mode, &autoGain }) addAndMakeVisible (*c);
    songKey.onChange = songScale.onChange = [this] { if (keyBox.getSelectedId() == 2) refilter (true); };
    for (auto [l, t] : { std::pair<Label*, const char*> { &songKeyL, "SONG KEY" }, { &modeL, "KEY MODE" }, { &autoGainL, "AUTO GAIN" } })
    {
        l->setText (t, dontSendNotification); l->setFont (FontOptions (10.5f, Font::bold)); l->setColour (Label::textColourId, kDim);
        addAndMakeVisible (*l);
    }
    const std::pair<ui::Knob*, const char*> knobs[] { { &octave, "octave" }, { &fine, "fine" }, { &attack, "attack" }, { &decay, "decay" },
                                                     { &sustain, "sustain" }, { &release, "release" }, { &gain, "gain" }, { &velSens, "velSens" } };
    for (auto& [k, id] : knobs) { sAtt.push_back (std::make_unique<SA> (st, id, k->slider)); addAndMakeVisible (*k); }
    bAtt.push_back (std::make_unique<BA> (st, "oneShot", oneShot));
    bAtt.push_back (std::make_unique<BA> (st, "loop", loop));
    bAtt.push_back (std::make_unique<BA> (st, "drumsFixed", drumsFixed));
    for (auto* b : { &oneShot, &loop, &drumsFixed }) addAndMakeVisible (*b);
    loop.onClick = [this] { wave.repaint(); };

    setSize (1220, 780);
    setResizable (true, true);
    setResizeLimits (1000, 640, 2400, 1600);
    folderList.selectRow (0);
    refilter (false);
    startTimerHz (20);
}

SampleScoutEditor::~SampleScoutEditor() { table.setModel (nullptr); folderList.setModel (nullptr); setLookAndFeel (nullptr); }

void SampleScoutEditor::folderSelected (int row)
{
    folderRow = row;
    folderList.selectRow (row, true, true);
    refilter (false);
}

void SampleScoutEditor::refilter (bool keepSelection)
{
    Filter f;
    f.search = search.getText();
    if (folderRow == 1) f.favouritesOnly = true;
    else if (folderRow >= 2) f.folderPrefix = folders[folderRow - 2] + "/";
    f.type = typeBox.getSelectedId() <= 1 ? -1 : typeBox.getSelectedId() - 1;   // item ids: 1 = any, t + 1 = type t
    const int kid = keyBox.getSelectedId();
    f.keyPc = kid <= 1 ? -1 : (kid == 2 ? -2 : kid - 3);
    f.quality = qualityBox.getSelectedId() - 1;
    f.length = lengthBox.getSelectedId() - 1;
    f.chordsOnly = chordsOnly.getToggleState();
    f.shape = shapeBox.getSelectedId() - 1;
    f.hideAbleton = hideAbleton.getToggleState();
    f.songPc = (int) proc.apvts.getRawParameterValue ("songKey")->load();
    f.songMinor = proc.apvts.getRawParameterValue ("songScale")->load() > 0.5f;

    const auto sel = table.getSelectedRow();
    const int selIndex = isPositiveAndBelow (sel, (int) rows.size()) ? rows[(size_t) sel] : -1;
    int hidden = 0;
    rows = proc.library->filter (f, &hidden);
    proc.library->sort (rows, sortColumn, sortForward);
    suppressSelection = true;
    table.updateContent();
    if (keepSelection && selIndex >= 0)
    {
        auto it = std::find (rows.begin(), rows.end(), selIndex);
        if (it != rows.end()) table.selectRow ((int) (it - rows.begin()), true, true);
        else table.deselectAllRows();
    }
    else table.deselectAllRows();
    suppressSelection = false;
    table.repaint();
    countLabel.setText (String (rows.size()) + " of " + String (proc.library->size()) + " samples"
                        + (f.hideAbleton ? "   (" + String (hidden) + " Ableton-made files hidden)" : String()), dontSendNotification);
    {   // "34 samples · BASS · key D · one-shots"
        StringArray parts;
        const int n = (int) rows.size();
        parts.add (String (n) + (n == 1 ? " sample" : " samples"));
        if (f.type >= 0) parts.add (ss::typeName (f.type));
        if (f.chordsOnly) parts.add ("chords");
        if (f.keyPc >= 0) parts.add ("key " + kKeys[f.keyPc]);
        if (f.keyPc == -2) parts.add ("in " + kKeys[f.songPc] + (f.songMinor ? " minor" : " major"));
        if (f.quality == 1) parts.add ("single notes"); else if (f.quality == 2) parts.add ("major"); else if (f.quality == 3) parts.add ("minor");
        if (f.length > 0) parts.add (lengthBox.getText().toLowerCase());
        if (f.shape == 1) parts.add ("one-shots"); else if (f.shape == 2) parts.add ("loops");
        if (f.favouritesOnly) parts.add ("favourites");
        else if (f.folderPrefix.isNotEmpty()) parts.add ("in " + File (folders[folderRow - 2]).getFileName());
        if (f.search.trim().isNotEmpty()) parts.add (String::fromUTF8 ("\xe2\x80\x9c") + f.search.trim() + String::fromUTF8 ("\xe2\x80\x9d"));
        resultLabel.setText (parts.joinIntoString (String::fromUTF8 ("  \xc2\xb7  ")), dontSendNotification);
    }
    lastRefilter = Time::getMillisecondCounterHiRes();
}

void SampleScoutEditor::timerCallback()
{
    auto& lib = *proc.library;
    const int v = lib.version.load();
    if (v != lastVersion && Time::getMillisecondCounterHiRes() - lastRefilter > (lib.scanning ? 6000.0 : 300.0))
    {
        lastVersion = v;
        if (folders != lib.getFolders()) { folders = lib.getFolders(); folderList.updateContent(); }
        refilter (true);
    }
    String s;
    if (lib.scanning)
    {
        if (lib.tailPassRunning)
            s << "Checking one-shot / loop endings " << String (lib.analysedCount.load()) << " / " << String (lib.toAnalyse.load());
        else if (lib.toAnalyse > 0)
            s << "Analysing " << String (jmin (lib.analysedCount.load(), lib.total.load())) << " / " << String (lib.total.load())
              << " samples - you can browse while this runs";
        else s << "Scanning folders... " << String (lib.total.load()) << " samples found";
    }
    else s << String (lib.total.load()) << " samples in library";
    statusLabel.setText (s, dontSendNotification);
    wave.repaint();
    dragHandle.repaint();
    updateInfo();
}

void SampleScoutEditor::updateInfo()
{
    auto s = proc.getSample();
    if (s == nullptr) { infoLabel.setText ("No sample loaded", dontSendNotification); return; }
    String t = s->name + "   ";
    t << ss::typeName (s->type);
    if (s->type2 == ss::Chord) t << " + CHORD";
    if (s->res.keyPc >= 0) t << "   key " << ss::keyLabel (s->res.keyPc, s->res.keyQuality);
    if (s->res.rootMidi >= 0) t << "   note " << ss::noteName (s->res.rootPc) << String (s->res.rootMidi / 12 - 2);
    t << "   " << lenText (s->buf.getNumSamples() / (float) s->sr);
    const float ag = proc.autoGainDb();
    if (std::abs (ag) > 0.05f) t << "   auto gain " << (ag > 0 ? "+" : "") << String (ag, 1) << " dB";
    if (t != infoLabel.getText()) infoLabel.setText (t, dontSendNotification);
}

//==============================================================================
int SampleScoutEditor::getNumRows() { return (int) rows.size(); }

void SampleScoutEditor::paintRowBackground (Graphics& g, int row, int, int, bool selected)
{
    g.fillAll (selected ? kSel : (row % 2 ? kRowB : kRowA));
}

void SampleScoutEditor::paintCell (Graphics& g, int row, int col, int w, int h, bool)
{
    if (! isPositiveAndBelow (row, (int) rows.size())) return;
    const auto e = proc.library->get (rows[(size_t) row]);
    g.setFont (FontOptions (12.5f));
    String t; Colour c = e.missing ? kDim.darker (0.4f) : kText;
    switch (col)
    {
        case 7: t = e.favourite ? String::fromUTF8 ("\xe2\x98\x85") : String(); c = kAccent; break;
        case 1: t = e.name; break;
        case 2: t = e.analysed ? ss::typeName (e.type()) : "..."; c = typeColour (e.type()); break;
        case 3: t = e.type2() == ss::Chord ? "CHORD" : (e.type2() == ss::Loop ? "LOOP" : ""); c = kDim; break;
        case 4: t = ss::keyLabel (e.res.keyPc, e.res.keyQuality); break;
        case 5: t = e.analysed ? lenText (e.res.lengthSec) : ""; c = kDim; break;
        case 6: t = e.folder; c = kDim; break;
        default: break;
    }
    g.setColour (c);
    g.drawText (t, 6, 0, w - 8, h, col == 7 ? Justification::centred : Justification::centredLeft, true);
}

void SampleScoutEditor::selectedRowsChanged (int last)
{
    if (suppressSelection || ! isPositiveAndBelow (last, (int) rows.size())) return;
    const auto e = proc.library->get (rows[(size_t) last]);
    if (e.path.isNotEmpty() && e.path != lastSamplePath)
    {
        if (proc.loadSample (e.path, true)) lastSamplePath = e.path;
    }
}

void SampleScoutEditor::cellClicked (int row, int col, const MouseEvent& m)
{
    if (! isPositiveAndBelow (row, (int) rows.size())) return;
    const int idx = rows[(size_t) row];
    const auto e = proc.library->get (idx);
    if (m.mods.isPopupMenu())
    {
        PopupMenu menu, types, types2;
        for (int t = 0; t < ss::NumTypes; ++t) types.addItem (100 + t, ss::typeName (t), true, e.type() == t);
        types2.addItem (200, "None", true, e.type2() == ss::NoType2);
        types2.addItem (201, "CHORD", true, e.type2() == ss::Chord);
        types2.addItem (202, "LOOP", true, e.type2() == ss::Loop);
        menu.addItem (1, e.favourite ? "Remove from favourites" : "Add to favourites");
        menu.addSubMenu ("Set TYPE", types);
        menu.addSubMenu ("Set TYPE 2", types2);
        menu.addItem (2, "Reset to detected type", e.typeOverride >= 0 || e.type2Override >= 0);
        menu.addSeparator();
        menu.addItem (3, "Show in Finder");
        menu.showMenuAsync (PopupMenu::Options(), [this, idx, e] (int r)
        {
            auto& lib = *proc.library;
            if (r == 1) lib.setFavourite (idx, ! e.favourite);
            else if (r == 2) lib.setTypeOverride (idx, -1, -1);
            else if (r == 3) File (e.path).revealToUser();
            else if (r >= 100 && r < 100 + ss::NumTypes) lib.setTypeOverride (idx, r - 100, e.type2Override);
            else if (r >= 200 && r <= 202) lib.setTypeOverride (idx, e.typeOverride, r - 200);
            proc.refreshSampleInfo();
            table.repaint();
        });
        return;
    }
    if (col == 7) { proc.library->setFavourite (idx, ! e.favourite); table.repaint(); return; }
    if (e.path == lastSamplePath) proc.preview();      // click again = audition again
}

var SampleScoutEditor::getDragSourceDescription (const SparseSet<int>& selected)
{
    // dragging a row: once the mouse leaves the plug-in window it becomes a file drag Ableton accepts
    if (selected.isEmpty()) return {};
    const int row = selected[0];
    if (! isPositiveAndBelow (row, (int) rows.size())) return {};
    dragPath = proc.library->get (rows[(size_t) row]).path;
    return dragPath.isNotEmpty() ? var ("sample-scout-file") : var();
}

bool SampleScoutEditor::shouldDropFilesWhenDraggedExternally (const DragAndDropTarget::SourceDetails&, StringArray& files, bool& canMove)
{
    if (dragPath.isEmpty() || ! File (dragPath).existsAsFile()) return false;
    files.add (dragPath);
    canMove = false;                      // copy, never move the user's file
    return true;
}

void SampleScoutEditor::sortOrderChanged (int col, bool fwd)
{
    sortColumn = col; sortForward = fwd;
    refilter (true);
}

bool SampleScoutEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey && ! search.hasKeyboardFocus (true)) { proc.preview(); return true; }
    return false;
}

//==============================================================================
void SampleScoutEditor::paint (Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kAccent); g.setFont (FontOptions (20.0f, Font::bold));
    g.drawText ("SAMPLE SCOUT", 14, 8, 220, 26, Justification::left);
    g.setColour (kDim); g.setFont (FontOptions (11.5f));
    g.drawText (String::fromUTF8 ("one-shot sampler that knows every sound and its key  \xc2\xb7  dgussmann"), 190, 14, 420, 16, Justification::left);
    g.setColour (kPanel);
    g.fillRoundedRectangle (Rectangle<float> (10, 44, 220, (float) getHeight() - 44 - 278), 6);
    g.fillRoundedRectangle (Rectangle<float> (10, (float) getHeight() - 266, (float) getWidth() - 20, 196), 6);
}

void SampleScoutEditor::resized()
{
    auto r = getLocalBounds();
    statusLabel.setBounds (getWidth() - 470, 10, 456, 22);
    statusLabel.setJustificationType (Justification::right);

    auto bottom = r.removeFromBottom (276);
    keyboard.setBounds (bottom.removeFromBottom (64).reduced (10, 4));
    keyboard.setKeyWidth (jmax (10.0f, (keyboard.getWidth() - 4) / 42.0f));
    auto panel = bottom.reduced (18, 14);

    auto top = r.withTrimmedTop (44).reduced (10, 0).withTrimmedBottom (4);
    auto left = top.removeFromLeft (220);
    auto lb = left.reduced (6);
    auto btns = lb.removeFromBottom (26);
    addFolder.setBounds (btns.removeFromLeft (84)); btns.removeFromLeft (3);
    rescan.setBounds (btns.removeFromLeft (54)); btns.removeFromLeft (3);
    removeFolder.setBounds (btns);
    lb.removeFromBottom (6);
    hideAbleton.setBounds (lb.removeFromBottom (24));
    lb.removeFromBottom (4);
    folderList.setBounds (lb);

    top.removeFromLeft (10);
    auto bar = top.removeFromTop (28);
    search.setBounds (bar.removeFromLeft (jmax (150, bar.getWidth() - 790))); bar.removeFromLeft (6);
    typeBox.setBounds (bar.removeFromLeft (104)); bar.removeFromLeft (4);
    keyBox.setBounds (bar.removeFromLeft (104)); bar.removeFromLeft (4);
    qualityBox.setBounds (bar.removeFromLeft (150)); bar.removeFromLeft (4);
    lengthBox.setBounds (bar.removeFromLeft (100)); bar.removeFromLeft (4);
    shapeBox.setBounds (bar.removeFromLeft (146)); bar.removeFromLeft (4);
    chordsOnly.setBounds (bar.removeFromLeft (70));
    clearBtn.setBounds (bar.removeFromRight (56));
    top.removeFromTop (4);
    resultLabel.setBounds (top.removeFromTop (24));
    top.removeFromTop (2);
    countLabel.setBounds (top.removeFromBottom (18));
    table.setBounds (top);

    {
        auto infoRow = panel.removeFromTop (22);
        auto waveW = jmax (300, panel.getWidth() - 640);
        dragHandle.setBounds (infoRow.getX() + waveW - 150, infoRow.getY(), 150, 20);
        infoLabel.setBounds (infoRow.withWidth (waveW - 156));
    }
    panel.removeFromTop (4);
    auto waveArea = panel.removeFromLeft (jmax (300, panel.getWidth() - 640));
    wave.setBounds (waveArea.withTrimmedBottom (4));
    panel.removeFromLeft (14);
    auto col1 = panel.removeFromLeft (150);
    auto place = [] (Label& l, ComboBox& c, Rectangle<int>& a) { l.setBounds (a.removeFromTop (14)); c.setBounds (a.removeFromTop (24)); a.removeFromTop (8); };
    songKeyL.setBounds (col1.removeFromTop (14));
    auto keyRow = col1.removeFromTop (24);
    songKey.setBounds (keyRow.removeFromLeft (62)); keyRow.removeFromLeft (4); songScale.setBounds (keyRow);
    col1.removeFromTop (8);
    place (modeL, mode, col1);
    place (autoGainL, autoGain, col1);
    panel.removeFromLeft (12);
    auto knobArea = panel.removeFromLeft (4 * 72);
    auto row1 = knobArea.removeFromTop (knobArea.getHeight() / 2), row2 = knobArea;
    for (auto* k : { &octave, &fine, &gain, &velSens }) k->setBounds (row1.removeFromLeft (72));
    for (auto* k : { &attack, &decay, &sustain, &release }) k->setBounds (row2.removeFromLeft (72));
    panel.removeFromLeft (10);
    oneShot.setBounds (panel.removeFromTop (26));
    loop.setBounds (panel.removeFromTop (26));
    drumsFixed.setBounds (panel.removeFromTop (26));
}
