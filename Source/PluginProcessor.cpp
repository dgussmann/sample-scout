#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static const StringArray kKeys { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

SampleScoutProcessor::SampleScoutProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    formats.registerBasicFormats();
    startTimerHz (2);
}

SampleScoutProcessor::~SampleScoutProcessor() { stopTimer(); }

AudioProcessorValueTreeState::ParameterLayout SampleScoutProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto ms = [] (float v, int) { return v < 1000 ? String ((int) v) + " ms" : String (v / 1000.0f, 2) + " s"; };
    auto pct = [] (float v, int) { return String ((int) std::round (v * 100)) + "%"; };
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "songKey", 1 }, "Song Key", kKeys, 3));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "songScale", 1 }, "Song Scale", StringArray { "Major", "Minor" }, 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Key Mode", StringArray { "Keyboard", "Song key" }, 1));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "octave", 1 }, "Octave", -3, 3, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fine", 1 }, "Fine Tune", NormalisableRange<float> (-100, 100, 1), 0,
                                                  AudioParameterFloatAttributes().withLabel ("ct")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", NormalisableRange<float> (0, 2000, 0, 0.35f), 0,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay", NormalisableRange<float> (10, 5000, 0, 0.35f), 300,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sustain", 1 }, "Sustain", NormalisableRange<float> (0, 1), 1,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (5, 5000, 0, 0.35f), 120,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain", NormalisableRange<float> (-24, 12, 0.1f), 0,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "autoGain", 1 }, "Auto Gain", StringArray { "Match", "Off" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "oneShot", 1 }, "One Shot", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "loop", 1 }, "Loop", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "drumsFixed", 1 }, "Drums Fixed Pitch", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "start", 1 }, "Start", NormalisableRange<float> (0, 1), 0,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "end", 1 }, "End", NormalisableRange<float> (0, 1), 1,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "loopStart", 1 }, "Loop Start", NormalisableRange<float> (0, 1), 0,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "velSens", 1 }, "Velocity", NormalisableRange<float> (0, 1), 0.7f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    return l;
}

bool SampleScoutProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == AudioChannelSet::stereo() || o == AudioChannelSet::mono();
}

void SampleScoutProcessor::prepareToPlay (double sampleRate, int)
{
    hostRate = sampleRate;
    for (auto& v : voices) { v.active = false; v.adsr.setSampleRate (sampleRate); }
    gainSmooth.reset (sampleRate, 0.03);
}

float SampleScoutProcessor::autoGainDb() const
{
    auto s = getSample();
    if (s == nullptr || apvts.getRawParameterValue ("autoGain")->load() > 0.5f) return 0.0f;
    if (s->res.loudness <= -69.0f) return 0.0f;
    return jlimit (-12.0f, 18.0f, -16.0f - s->res.loudness);      // match every sample to -16 LUFS
}

//==============================================================================
bool SampleScoutProcessor::loadSample (const String& path, bool doPreview)
{
    const File f (path);
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) return false;
    SampleData::Ptr s = new SampleData();
    const int n = (int) jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * 90.0));   // up to 90 s
    s->buf.setSize ((int) jmin<unsigned int> (2, r->numChannels), jmax (1, n));
    r->read (&s->buf, 0, n, 0, true, s->buf.getNumChannels() > 1);
    s->sr = r->sampleRate; s->path = path; s->name = f.getFileNameWithoutExtension();

    const int idx = library->findPath (path);
    if (idx >= 0 && library->get (idx).analysed)
    {
        const auto e = library->get (idx);
        s->res = e.res; s->type = e.type(); s->type2 = e.type2();
    }
    else
    {
        bool ok = false;
        s->res = Library::analyseFile (formats, f, ok);
        s->type = s->res.type; s->type2 = s->res.type2;
    }
    // waveform overview
    const int cols = 800;
    s->peaks.assign (cols, 0.0f);
    for (int c = 0; c < s->buf.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i)
        {
            auto& p = s->peaks[(size_t) jmin (cols - 1, (int) ((int64) i * cols / jmax (1, n)))];
            p = jmax (p, std::abs (s->buf.getSample (c, i)));
        }

    {
        const SpinLock::ScopedLockType l (sampleLock);
        if (current != nullptr) graveyard.add (current);
        current = s;
    }
    apvts.state.setProperty ("samplePath", path, nullptr);
    if (doPreview) previewRequest = 1;
    return true;
}

void SampleScoutProcessor::preview() { previewRequest = 1; }

void SampleScoutProcessor::refreshSampleInfo()
{
    auto s = getSample();
    if (s == nullptr) return;
    const int idx = library->findPath (s->path);
    if (idx < 0) return;
    const auto e = library->get (idx);
    s->type = e.type(); s->type2 = e.type2();
}

void SampleScoutProcessor::timerCallback()
{
    // free old samples once no voice can still be reading them (voices only hold raw pointers)
    for (int i = graveyard.size(); --i >= 0;)
    {
        auto* s = graveyard.getUnchecked (i).get();
        bool used = false;
        for (auto& v : voices) if (v.active && v.s == s) used = true;
        if (! used && s->getReferenceCount() == 1) graveyard.remove (i);
    }
}

//==============================================================================
void SampleScoutProcessor::startVoice (int note, float velocity, bool isPreview)
{
    auto s = getSample();
    if (s == nullptr || s->buf.getNumSamples() < 2) return;
    Voice* v = nullptr;
    for (auto& c : voices) if (! c.active) { v = &c; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& c : voices) if (c.age < v->age) v = &c; }

    const auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    double sem = 0;
    if (! isPreview)
    {
        const auto mode = P ("mode") > 0.5f ? ss::PitchMode::SongKey : ss::PitchMode::Keyboard;
        const bool drum = s->type == ss::Kick || s->type == ss::Snare || s->type == ss::Clap || s->type == ss::Hat
                          || s->type == ss::Cymbal || s->type == ss::Perc || s->type == ss::DLoop;
        const int root = drum ? -1 : s->res.rootMidi, kpc = drum ? -1 : s->res.keyPc;
        sem = ss::semitoneShift (mode, root, kpc, s->res.keyQuality, note, (int) P ("songKey"), P ("songScale") > 0.5f,
                                 (int) P ("octave"), P ("drumsFixed") > 0.5f) + P ("fine") / 100.0;
    }
    const int n = s->buf.getNumSamples();
    v->s = s.get();
    v->note = note; v->preview = isPreview; v->released = false;
    v->inc = std::pow (2.0, sem / 12.0) * s->sr / hostRate;
    v->pos = jlimit (0.0, (double) n - 1, (double) P ("start") * n);
    const float vs = P ("velSens");
    v->vel = isPreview ? 0.8f : (1.0f - vs) + vs * velocity;
    ADSR::Parameters ap;
    ap.attack = isPreview ? 0.001f : P ("attack") / 1000.0f; ap.decay = P ("decay") / 1000.0f;
    ap.sustain = isPreview ? 1.0f : P ("sustain"); ap.release = P ("release") / 1000.0f;
    v->adsr.setParameters (ap); v->adsr.reset(); v->adsr.noteOn();
    v->age = ++ageCounter; v->active = true;
}

void SampleScoutProcessor::stopVoices (int note)
{
    const bool oneShot = apvts.getRawParameterValue ("oneShot")->load() > 0.5f;
    const bool loop = apvts.getRawParameterValue ("loop")->load() > 0.5f;
    for (auto& v : voices)
        if (v.active && ! v.preview && v.note == note && (! oneShot || loop)) { v.adsr.noteOff(); v.released = true; }
}

void SampleScoutProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    buffer.clear();
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    if (previewRequest.exchange (-1) == 1)
    {
        for (auto& v : voices) if (v.preview) v.active = false;
        startVoice (60, 0.8f, true);
    }

    const auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    gainSmooth.setTargetValue (Decibels::decibelsToGain (P ("gain") + autoGainDb()));
    const bool loop = P ("loop") > 0.5f;
    const float fStart = P ("start"), fEnd = jmax (fStart + 0.001f, P ("end")), fLoop = jlimit (fStart, fEnd - 0.001f, P ("loopStart"));

    const int numOut = buffer.getNumChannels(), N = buffer.getNumSamples();
    auto render = [&] (int from, int to)
    {
        for (auto& v : voices)
        {
            if (! v.active || v.s == nullptr) continue;
            const auto& b = v.s->buf;
            const int n = b.getNumSamples(), nch = b.getNumChannels();
            const double endPos = (double) fEnd * (n - 1), loopPos = (double) fLoop * (n - 1);
            const float* c0 = b.getReadPointer (0); const float* c1 = b.getReadPointer (nch > 1 ? 1 : 0);
            for (int i = from; i < to; ++i)
            {
                if (v.pos >= endPos)
                {
                    if (loop && ! v.preview && endPos - loopPos > 16) v.pos = loopPos + std::fmod (v.pos - endPos, endPos - loopPos);
                    else { v.active = false; break; }
                }
                const int p0 = (int) v.pos; const float fr = (float) (v.pos - p0);
                auto at = [&] (const float* c, int k) { return c[jlimit (0, n - 1, k)]; };
                // 4-point Hermite interpolation
                auto herm = [&] (const float* c)
                {
                    const float xm = at (c, p0 - 1), x0 = at (c, p0), x1 = at (c, p0 + 1), x2 = at (c, p0 + 2);
                    const float c1h = 0.5f * (x1 - xm), c2h = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3h = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
                    return ((c3h * fr + c2h) * fr + c1h) * fr + x0;
                };
                const float env = v.adsr.getNextSample() * v.vel;
                if (! v.adsr.isActive()) { v.active = false; break; }
                const float l = herm (c0) * env, r = herm (c1) * env;
                buffer.addSample (0, i, l);
                if (numOut > 1) buffer.addSample (1, i, r);
                v.pos += v.inc;
            }
        }
    };

    // sample-accurate MIDI
    int pos = 0;
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        const int t = jlimit (0, N, m.samplePosition);
        render (pos, t); pos = t;
        if (msg.isNoteOn()) startVoice (msg.getNoteNumber(), msg.getFloatVelocity(), false);
        else if (msg.isNoteOff()) stopVoices (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) for (auto& v : voices) v.active = false;
    }
    render (pos, N);

    for (int i = 0; i < N; ++i)
    {
        const float g = gainSmooth.getNextValue();
        for (int c = 0; c < numOut; ++c) buffer.setSample (c, i, buffer.getSample (c, i) * g);
    }

    // playheads for the display
    int k = 0;
    for (auto& v : voices)
        if (v.active && v.s != nullptr && k < 4) playhead[k++] = (float) (v.pos / jmax (1, v.s->buf.getNumSamples()));
    for (; k < 4; ++k) playhead[k] = -1;
}

//==============================================================================
void SampleScoutProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void SampleScoutProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (ValueTree::fromXml (*xml));
            const String path = apvts.state.getProperty ("samplePath").toString();
            if (path.isNotEmpty()) loadSample (path, false);
        }
}

AudioProcessorEditor* SampleScoutProcessor::createEditor() { return new SampleScoutEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SampleScoutProcessor(); }
