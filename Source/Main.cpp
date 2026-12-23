#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

using APVTS = juce::AudioProcessorValueTreeState;

static APVTS::ParameterLayout makeLayout()
{
    APVTS::ParameterLayout layout;
    auto add = [&layout](const char* id, const char* name, float lo, float hi, float def)
    {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name, lo, hi, def));
    };
    add("drive", "Drive", 0.0f, 1.0f, 0.15f);
    add("micPos", "Mic Position", 0.0f, 1.0f, 0.3f);
    add("micDist", "Mic Distance", 0.0f, 1.0f, 0.2f);
    add("lowCut", "Low Cut", 40.0f, 300.0f, 80.0f);
    add("highCut", "High Cut", 2000.0f, 10000.0f, 6500.0f);
    add("room", "Room", 0.0f, 1.0f, 0.15f);
    add("level", "Level", -24.0f, 12.0f, 0.0f);
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"input", 1}, "Input",
        juce::StringArray{"Left (mono)", "Stereo", "Right (mono)"}, 0));
    return layout;
}

class Processor : public juce::AudioProcessor
{
public:
    Processor()
        : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::stereo(), true)
                                          .withOutput("Out", juce::AudioChannelSet::stereo(), true)),
          params(*this, nullptr, "STATE", makeLayout()) {}

    void prepareToPlay(double sr, int blockSize) override
    {
        rate = sr;
        juce::dsp::ProcessSpec spec{sr, (juce::uint32) blockSize, 2};
        low.prepare(spec); high.prepare(spec); mic.prepare(spec); body.prepare(spec);
        cab.prepare(spec); reverb.prepare(spec);
    }
    void releaseResources() override {}

    // Output is always stereo; input may be mono or stereo (e.g. a mono Logic track).
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        const auto in = layouts.getMainInputChannelSet();
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2) return;
        auto get = [this](const char* id) { return params.getRawParameterValue(id)->load(); };

        // Input mode: 0 = left only (default), 1 = true stereo, 2 = right only.
        // A mono input bus always behaves like "left".
        const int mode = (int) get("input");
        if (getTotalNumInputChannels() < 2 || mode == 0)
            buffer.copyFrom(1, 0, buffer, 0, 0, buffer.getNumSamples());
        else if (mode == 2)
            buffer.copyFrom(0, 0, buffer, 1, 0, buffer.getNumSamples());

        const float gain = 1.0f + get("drive") * 8.0f;
        const float norm = 1.0f / std::tanh(gain * 0.5f) * 0.5f;
        for (int c = 0; c < 2; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                d[i] = std::tanh(d[i] * gain) * norm;
        }

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        if (hasIR) cab.process(context);

        using C = juce::dsp::IIR::ArrayCoefficients<float>;
        const float pos = get("micPos"), dist = get("micDist");
        *low.state  = C::makeHighPass(rate, get("lowCut"));
        *high.state = C::makeLowPass(rate, get("highCut"));
        *mic.state  = C::makeHighShelf(rate, 2500.0f, 0.7f, juce::Decibels::decibelsToGain(3.0f - pos * 12.0f));
        *body.state = C::makeLowShelf(rate, 200.0f, 0.7f, juce::Decibels::decibelsToGain(5.0f * (1.0f - dist)));
        low.process(context); high.process(context); mic.process(context); body.process(context);

        juce::dsp::Reverb::Parameters r;
        r.roomSize = 0.35f;
        r.wetLevel = juce::jlimit(0.0f, 1.0f, get("room") * 0.25f + dist * 0.08f);
        r.dryLevel = 0.5f;
        reverb.setParameters(r);
        reverb.process(context);

        buffer.applyGain(juce::Decibels::decibelsToGain(get("level")));
    }

    void loadIR(const juce::File& file)
    {
        if (! file.existsAsFile()) return;
        cab.loadImpulseResponse(file, juce::dsp::Convolution::Stereo::yes,
                                juce::dsp::Convolution::Trim::yes, 0);
        params.state.setProperty("ir", file.getFullPathName(), nullptr);
        hasIR = true;
    }
    juce::String irName() const
    {
        const auto path = params.state.getProperty("ir").toString();
        return path.isEmpty() ? juce::String("No IR (built-in filter)") : juce::File(path).getFileName();
    }

    void getStateInformation(juce::MemoryBlock& data) override
    {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary(*xml, data);
    }
    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size))
        {
            params.replaceState(juce::ValueTree::fromXml(*xml));
            loadIR(juce::File(params.state.getProperty("ir").toString()));
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SpeakerSim"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    APVTS params;

private:
    using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    Filter low, high, mic, body;
    juce::dsp::Convolution cab;
    juce::dsp::Reverb reverb;
    std::atomic<bool> hasIR{false};
    double rate = 44100.0;
};

// Speaker picture: drag the mic. Left-right = center to edge, up-down = distance.
class SpeakerView : public juce::Component, private juce::Timer
{
public:
    explicit SpeakerView(APVTS& s) : state(s) { startTimerHz(30); }

    void paint(juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff2b2320));
        g.fillRoundedRectangle(area, 12.0f);
        const auto c = area.getCentre();
        const float radius = juce::jmin(area.getWidth(), area.getHeight()) * 0.45f;
        for (float k : {1.0f, 0.82f, 0.55f, 0.22f})
        {
            g.setColour(juce::Colour(0xff6b6058).darker(k * 0.8f));
            g.fillEllipse(juce::Rectangle<float>(radius * 2 * k, radius * 2 * k).withCentre(c));
        }
        const juce::Point<float> m(c.x + value("micPos") * radius, c.y + value("micDist") * radius);
        g.setColour(juce::Colours::orange);
        g.fillEllipse(juce::Rectangle<float>(22, 22).withCentre(m));
        g.setColour(juce::Colours::white);
        g.drawText("Drag the mic: right = darker, down = farther", getLocalBounds().reduced(10),
                   juce::Justification::topLeft);
    }
    void mouseDown(const juce::MouseEvent& e) override { gesture(true); move(e); }
    void mouseDrag(const juce::MouseEvent& e) override { move(e); }
    void mouseUp(const juce::MouseEvent&) override { gesture(false); }

private:
    float value(const char* id) const { return state.getRawParameterValue(id)->load(); }
    void gesture(bool begin)
    {
        for (auto* id : {"micPos", "micDist"})
            begin ? state.getParameter(id)->beginChangeGesture() : state.getParameter(id)->endChangeGesture();
    }
    void move(const juce::MouseEvent& e)
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float radius = (float) juce::jmin(getWidth(), getHeight()) * 0.45f;
        state.getParameter("micPos")->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, (e.position.x - c.x) / radius));
        state.getParameter("micDist")->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, (e.position.y - c.y) / radius));
    }
    void timerCallback() override { repaint(); }
    APVTS& state;
};

class Editor : public juce::AudioProcessorEditor
{
public:
    explicit Editor(Processor& p) : AudioProcessorEditor(p), proc(p), view(p.params)
    {
        addAndMakeVisible(view);
        const char* ids[]   = {"drive", "lowCut", "highCut", "room", "level"};
        const char* names[] = {"Drive", "Low Cut", "High Cut", "Room", "Level"};
        for (int i = 0; i < 5; ++i)
        {
            auto& s = knobs[i];
            s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 20);
            addAndMakeVisible(s);
            attachments[i] = std::make_unique<APVTS::SliderAttachment>(p.params, ids[i], s);
            labels[i].setText(names[i], juce::dontSendNotification);
            labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(labels[i]);
        }
        addAndMakeVisible(loadButton);
        addAndMakeVisible(irLabel);
        addAndMakeVisible(inputBox);
        inputBox.addItemList(juce::StringArray{"Left (mono)", "Stereo", "Right (mono)"}, 1);
        inputAttachment = std::make_unique<APVTS::ComboBoxAttachment>(p.params, "input", inputBox);
        irLabel.setText(p.irName(), juce::dontSendNotification);
        loadButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser>("Select IR", juce::File(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [this](const juce::FileChooser& fc)
                                 {
                                     proc.loadIR(fc.getResult());
                                     irLabel.setText(proc.irName(), juce::dontSendNotification);
                                 });
        };
        setSize(640, 520);
    }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff1c1c1e)); }
    void resized() override
    {
        auto area = getLocalBounds().reduced(16);
        auto top = area.removeFromTop(28);
        loadButton.setBounds(top.removeFromLeft(100));
        inputBox.setBounds(top.removeFromRight(130));
        irLabel.setBounds(top.withTrimmedLeft(10));
        auto bottom = area.removeFromBottom(130);
        view.setBounds(area.reduced(0, 12));
        const int w = bottom.getWidth() / 5;
        for (int i = 0; i < 5; ++i)
        {
            auto cell = bottom.removeFromLeft(w);
            labels[i].setBounds(cell.removeFromTop(20));
            knobs[i].setBounds(cell);
        }
    }

private:
    Processor& proc;
    SpeakerView view;
    juce::Slider knobs[5];
    juce::Label labels[5], irLabel;
    std::unique_ptr<APVTS::SliderAttachment> attachments[5];
    juce::ComboBox inputBox;
    std::unique_ptr<APVTS::ComboBoxAttachment> inputAttachment;
    juce::TextButton loadButton{"Load IR"};
    std::unique_ptr<juce::FileChooser> chooser;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
