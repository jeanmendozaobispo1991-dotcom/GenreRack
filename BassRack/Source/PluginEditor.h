#pragma once

#include "PluginProcessor.h"
#include "EqEightUi.h"
#include "ReverbUi.h"

class RackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                           juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::Fonts::make (13.0f, 1); }
    juce::Font getPopupMenuFont() override { return ui::Fonts::make (14.0f, 1); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return ui::Fonts::make (juce::jmin (15.0f, (float) h * 0.62f), 2); }
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

//==============================================================================
// Panel de un módulo: encendido + título + inspiración + gráfico + controles.
class ModulePanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModulePanel (juce::AudioProcessorValueTreeState&, const juce::String& title, const juce::String& subtitle,
                 const juce::String& powerId, juce::Colour accent, int columns);

    void addKnob (const juce::String& id, const juce::String& label);
    void addChoice (const juce::String& id, const juce::String& label);
    void addToggle (const juce::String& id, const juce::String& label);
    void setDisplay (std::unique_ptr<ui::Display> d);
    void addExtra (juce::Component& c, int height);
    void enableMultiband (const juce::String& prefix);
    void refreshPower (bool force = false);
    void repaintDisplay (bool paramsChanged)
    {
        if (display != nullptr && (paramsChanged || display->isLive())) display->repaint();
        if (bandBar != nullptr && paramsChanged) bandBar->repaint();
    }

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::String badge; // número de etapa en la cadena
    int choiceColumns = 0; // 0 = igual que las perillas
    bool draggable = false; // se puede arrastrar desde la cabecera para cambiar el orden
    std::function<void (const juce::MouseEvent&, int)> onHeaderDrag; // fase 0 = inicio, 1 = mover, 2 = soltar
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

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
    bool lastOn = true;
    juce::ToggleButton power;
    std::unique_ptr<BA> powerAtt;
    std::atomic<float>* powerParam = nullptr;
    std::unique_ptr<ui::Display> display;
    std::vector<Knob> knobs;
    std::vector<Choice> choices;
    std::vector<Toggle> toggles;
    std::vector<std::pair<juce::Component*, int>> extras;
    juce::TextButton mbButton { "MB" };
    std::unique_ptr<BA> mbAtt;
    std::atomic<float>* mbParam = nullptr;
    std::unique_ptr<ui::BandBar> bandBar;
    bool lastMb = false;
    bool headerDrag = false;
};

//==============================================================================
// Todo el contenido se dibuja a tamaño de diseño y se escala con la ventana.
class RackContent : public juce::Component
{
public:
    std::function<void (juce::Graphics&)> painter;
    void paint (juce::Graphics& g) override { if (painter) painter (g); }
};

class BassRackEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int designW = 1320, designH = 900;

    explicit BassRackEditor (BassRackProcessor&);
    ~BassRackEditor() override;

    void resized() override;

private:
    void timerCallback() override;
    void loadPreset (int index);
    void layoutContent();
    void paintContent (juce::Graphics&);

    BassRackProcessor& proc;
    RackLookAndFeel lnf;
    RackContent content;
    bool sizeReady = false;
    juce::TooltipWindow tooltips { this, 500 }; // muestra las ayudas al pasar el mouse

    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    juce::Label presetInfo;

    std::unique_ptr<ui::SpectrumDisplay> spectrum;
    std::unique_ptr<ui::OutputMeter> meter;
    std::unique_ptr<ui::EqModule> eqModule;
    std::unique_ptr<ui::ReverbModule> reverbModule;
    std::unique_ptr<ModulePanel> globalPanel;
    std::unique_ptr<ModulePanel> splitPanel, lfoPanel;                        // fijos al inicio
    std::array<std::unique_ptr<ModulePanel>, BassRackProcessor::fxCount> fxPanels; // reordenables
    std::array<int, BassRackProcessor::fxCount> fxUnits {};
    std::vector<ModulePanel*> allPanels() const;
    void layoutPanels (bool animate);
    void updateBadges();
    void handleDrag (int fx, const juce::MouseEvent& e, int phase);
    juce::Rectangle<int> rowsArea, dropMarker;
    int draggingFx = -1, dropIndex = -1, lastOrderVersion = -1, lastWidth = 0;
    juce::Point<int> dragOffset;
    std::vector<float> lastParamValues;
    bool paramsChangedSinceLastTick();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassRackEditor)
};
