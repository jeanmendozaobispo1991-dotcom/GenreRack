#pragma once

#include "PluginProcessor.h"

class RackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                           juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (13.0f)); }
};

//==============================================================================
// Panel de un módulo: encendido + título + inspiración + perillas / menús.
class ModulePanel : public juce::Component
{
public:
    ModulePanel (juce::AudioProcessorValueTreeState&, const juce::String& title, const juce::String& subtitle,
                 const juce::String& powerId, juce::Colour accent, int columns);

    void addKnob (const juce::String& id, const juce::String& label);
    void addChoice (const juce::String& id, const juce::String& label);
    void addToggle (const juce::String& id, const juce::String& label);
    void refreshPower();

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::String extraText; // texto de medidor opcional (abajo a la derecha)

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob { std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::Label> l; std::unique_ptr<SA> a; };
    struct Choice { std::unique_ptr<juce::ComboBox> c; std::unique_ptr<juce::Label> l; std::unique_ptr<CA> a; };
    struct Toggle { std::unique_ptr<juce::ToggleButton> b; std::unique_ptr<BA> a; };

    juce::AudioProcessorValueTreeState& state;
    juce::String title, subtitle;
    juce::Colour accent;
    int cols;
    juce::ToggleButton power;
    std::unique_ptr<BA> powerAtt;
    std::atomic<float>* powerParam = nullptr;
    std::vector<Knob> knobs;
    std::vector<Choice> choices;
    std::vector<Toggle> toggles;
};

//==============================================================================
class BassRackEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BassRackEditor (BassRackProcessor&);
    ~BassRackEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void loadPreset (int index);

    BassRackProcessor& proc;
    RackLookAndFeel lnf;

    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    juce::Label presetInfo;

    std::unique_ptr<ModulePanel> globalPanel;
    std::vector<std::unique_ptr<ModulePanel>> row1, row2;
    ModulePanel* ottPanel = nullptr;
    ModulePanel* limPanel = nullptr;
    ModulePanel* lfoPanel = nullptr;
    float meter = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassRackEditor)
};
