#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "AutoTune.h"

using APVTS = juce::AudioProcessorValueTreeState;

static const juce::StringArray keyNames { "Do (C)", "Do# (C#)", "Re (D)", "Re# (D#)", "Mi (E)", "Fa (F)",
                                          "Fa# (F#)", "Sol (G)", "Sol# (G#)", "La (A)", "La# (A#)", "Si (B)" };
static const juce::StringArray scaleNames { "Minor", "Major", "Harmonik Minor", "Hicaz", "Kromatik" };
static const int scaleMasks[] = { 0x5AD, 0xAB5, 0x9AD, 0x5B3, 0xFFF };

struct Knob { const char* id; const char* name; float min, max, def; const char* unit; };
static const Knob knobs[] = {
    { "speed",  "Tune Hızı",  0, 200,   0, " ms" }, { "tune",   "Autotune",  0, 100, 100, " %" },
    { "drive",  "Sertlik",    0, 100,  45, " %" },  { "comp",   "Sıkıştırma", 0, 100, 60, " %" },
    { "air",    "Parlaklık",  0, 12,    4, " dB" }, { "deess",  "De-Ess",    0, 100,  40, " %" },
    { "echo",   "Eko",        0, 100,  18, " %" },  { "reverb", "Reverb",    0, 100,  15, " %" },
    { "out",    "Çıkış",    -24, 12,    0, " dB" }
};

// Sira: speed, tune, drive, comp, air, deess, echo, reverb, out
struct Preset { const char* name; float v[9]; };
static const Preset presets[] = {
    { "Uzay Trap",   { 0, 100, 40, 65, 5, 45, 40, 35, 0 } },
    { "Kırık Sert",  { 0, 100, 85, 80, 3, 50, 12, 10, -2 } },
    { "Ham Sokak",   { 25, 90, 65, 75, 4, 40, 8, 6, -1 } },
    { "Temiz Tune",  { 60, 100, 8, 40, 3, 35, 8, 12, 0 } }
};

class SertVokal : public juce::AudioProcessor
{
public:
    SertVokal() : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                                  .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
                  state (*this, nullptr, "SertVokal", layout()) {}

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "key", 1 }, "Ton", keyNames, 0));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scale", 1 }, "Gam", scaleNames, 0));
        for (auto& k : knobs)
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { k.id, 1 }, juce::String::fromUTF8 (k.name),
                   juce::NormalisableRange<float> (k.min, k.max, 0.1f), k.def));
        return l;
    }

    float get (const char* id) const { return state.getRawParameterValue (id)->load(); }

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
        if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
        return in == out || in == juce::AudioChannelSet::mono();
    }

    void prepareToPlay (double rate, int block) override
    {
        sr = rate;
        tuner.prepare (rate);
        juce::dsp::ProcessSpec spec { rate, (juce::uint32) block, 1 };
        hp.prepare (spec); air.prepare (spec); sib.prepare (spec);
        hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (rate, 90.0f);
        sib.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (rate, 5500.0f);
        air.coefficients = new juce::dsp::IIR::Coefficients<float> (1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
        updateAir();
        hp.reset(); air.reset(); sib.reset();
        reverb.setSampleRate (rate);
        echo.assign ((size_t) (rate * 2.0) + 1, 0.0f);
        echoPos = 0; env = sibEnv = echoLp = 0;
    }

    void releaseResources() override {}
    void reset() override
    {
        tuner.reset(); hp.reset(); air.reset(); sib.reset(); reverb.reset();
        std::fill (echo.begin(), echo.end(), 0.0f);
        env = sibEnv = echoLp = 0;
    }

    void updateAir()
    {
        *air.coefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf (
            sr, 7000.0f, 0.7f, juce::Decibels::decibelsToGain (get ("air")));
    }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buf.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
        if (n == 0 || outs == 0) return;

        tuner.setParams ((int) get ("key"), scaleMasks[(int) get ("scale")], get ("speed"), get ("tune") * 0.01f);
        updateAir();

        const float drive = get ("drive") * 0.01f, comp = get ("comp") * 0.01f, deess = get ("deess") * 0.01f;
        const float echoMix = get ("echo") * 0.01f, rev = get ("reverb") * 0.01f;
        const float outGain = juce::Decibels::decibelsToGain (get ("out"));
        const float pre = 1.0f + 24.0f * drive * drive;
        const float norm = 0.7f / std::tanh (0.35f * pre);
        const float threshold = -12.0f - 22.0f * comp;
        const float makeup = juce::Decibels::decibelsToGain (14.0f * comp);
        const float attack = coef (0.003f), release = coef (0.09f);

        double bpm = 140.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) bpm = *b;
        const int size = (int) echo.size();
        const int echoLen = juce::jlimit (1, size - 1, (int) (sr * 60.0 / juce::jmax (30.0, bpm) * 0.75)); // noktali sekizlik

        auto* l = buf.getWritePointer (0);
        for (int i = 0; i < n; ++i)
        {
            float x = ins > 1 ? 0.5f * (buf.getSample (0, i) + buf.getSample (1, i)) : buf.getSample (0, i);
            x = tuner.process (hp.processSample (x));

            // Kompresor
            const float level = std::abs (x);
            env += (level > env ? attack : release) * (level - env);
            const float over = juce::Decibels::gainToDecibels (env, -100.0f) - threshold;
            if (over > 0 && comp > 0) x *= juce::Decibels::decibelsToGain (-over * 0.8f * comp);
            x *= makeup;

            // Distortion, sonra parlaklik
            x += std::min (1.0f, drive * 5.0f) * (std::tanh (pre * x) * norm - x);
            x = air.processSample (x);

            // De-esser: s, ş, ç, z seslerini yumusatir
            const float high = sib.processSample (x);
            sibEnv += (std::abs (high) > sibEnv ? attack : release) * (std::abs (high) - sibEnv);
            if (sibEnv > 0.08f) x -= high * deess * (1.0f - 0.08f / sibEnv);

            const float tap = echo[(size_t) ((echoPos - echoLen + size) % size)];
            echoLp += 0.35f * (tap - echoLp);
            echo[(size_t) echoPos] = x + echoLp * 0.4f;
            echoPos = (echoPos + 1) % size;
            l[i] = x + tap * echoMix;
        }

        if (outs > 1) buf.copyFrom (1, 0, buf, 0, 0, n);

        juce::Reverb::Parameters p;
        p.roomSize = 0.7f; p.damping = 0.5f; p.width = 1.0f;
        p.dryLevel = 0.5f;             // juce::Reverb dry olcegi 2x
        p.wetLevel = rev * 0.33f;
        reverb.setParameters (p);
        if (outs > 1) reverb.processStereo (l, buf.getWritePointer (1), n);
        else reverb.processMono (l, n);

        for (int c = 0; c < outs; ++c) // yumusak limiter: -0.3 dBFS'i asmaz
        {
            auto* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const float v = d[i] * outGain, a = std::abs (v);
                d[i] = a <= 0.8f ? v : std::copysign (0.8f + 0.166f * std::tanh ((a - 0.8f) / 0.166f), v);
            }
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SertVokal"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* d, int size) override
    {
        if (auto xml = getXmlFromBinary (d, size))
            if (xml->hasTagName (state.state.getType())) state.replaceState (juce::ValueTree::fromXml (*xml));
    }

    APVTS state;

private:
    float coef (float seconds) const { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); }

    AutoTune tuner;
    juce::dsp::IIR::Filter<float> hp, air, sib;
    juce::Reverb reverb;
    std::vector<float> echo;
    int echoPos = 0;
    float env = 0, sibEnv = 0, echoLp = 0;
    double sr = 44100;
};

class Editor : public juce::AudioProcessorEditor
{
public:
    explicit Editor (SertVokal& p) : AudioProcessorEditor (p), proc (p)
    {
        auto& lf = getLookAndFeel();
        const juce::Colour red (0xffff2d20);
        lf.setColour (juce::Slider::rotarySliderFillColourId, red);
        lf.setColour (juce::Slider::thumbColourId, juce::Colours::white);
        lf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        lf.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1c1c1c));
        lf.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1c1c1c));

        key.addItemList (keyNames, 1); scale.addItemList (scaleNames, 1);
        addAndMakeVisible (key); addAndMakeVisible (scale);
        keyAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.state, "key", key);
        scaleAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.state, "scale", scale);

        for (int i = 0; i < 9; ++i)
        {
            auto& s = sliders[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
            addAndMakeVisible (s);
            atts[i] = std::make_unique<APVTS::SliderAttachment> (p.state, knobs[i].id, s);
            s.setTextValueSuffix (knobs[i].unit);
            labels[i].setText (juce::String::fromUTF8 (knobs[i].name), juce::dontSendNotification);
            labels[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (labels[i]);
        }
        for (int i = 0; i < 4; ++i)
        {
            buttons[i].setButtonText (juce::String::fromUTF8 (presets[i].name));
            buttons[i].onClick = [this, i]
            {
                for (int k = 0; k < 9; ++k)
                    if (auto* param = proc.state.getParameter (knobs[k].id))
                    {
                        param->beginChangeGesture();
                        param->setValueNotifyingHost (param->convertTo0to1 (presets[i].v[k]));
                        param->endChangeGesture();
                    }
            };
            addAndMakeVisible (buttons[i]);
        }
        setSize (560, 380);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0b0b0b));
        g.setColour (juce::Colour (0xffff2d20));
        g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
        g.drawText ("SERT VOKAL", 16, 8, 250, 40, juce::Justification::centredLeft);
    }

    void resized() override
    {
        key.setBounds (280, 14, 110, 28);
        scale.setBounds (398, 14, 146, 28);
        for (int i = 0; i < 4; ++i) buttons[i].setBounds (16 + i * 133, 58, 129, 30);
        for (int i = 0; i < 9; ++i)
        {
            const int row = i / 5, col = i % 5;
            const int x = 10 + col * 108 + row * 54, y = 100 + row * 138;
            labels[i].setBounds (x, y, 108, 20);
            sliders[i].setBounds (x + 4, y + 20, 100, 108);
        }
    }

private:
    SertVokal& proc;
    juce::ComboBox key, scale;
    juce::Slider sliders[9];
    juce::Label labels[9];
    juce::TextButton buttons[4];
    std::unique_ptr<APVTS::ComboBoxAttachment> keyAtt, scaleAtt;
    std::unique_ptr<APVTS::SliderAttachment> atts[9];
};

juce::AudioProcessorEditor* SertVokal::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SertVokal(); }
