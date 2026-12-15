#include "PluginEditor.h"

using namespace juce;

namespace
{
const Colour kBg (0xff0c0c10), kPanel (0xff15151b), kPanelHi (0xff1c1c24), kText (0xffe8e4da),
    kMuted (0xff8c8c98), kTrack (0xff2a2a33);
const Colour kAcc[] { Colour (0xff38bdf8), Colour (0xffff5a2a), Colour (0xffe879f9), Colour (0xfffacc15),
                      Colour (0xff34d399), Colour (0xffa78bfa), Colour (0xff60a5fa), Colour (0xfff87171),
                      Colour (0xfff97316), Colour (0xffe8e4da) };
}

//==============================================================================
RackLookAndFeel::RackLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, kText);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colour (0xff101015));
    setColour (Slider::textBoxHighlightColourId, kAcc[1].withAlpha (0.4f));
    setColour (Label::outlineColourId, Colours::transparentBlack);
    setColour (Label::outlineWhenEditingColourId, kAcc[1]);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, kAcc[1]);
    setColour (TextEditor::backgroundColourId, Colour (0xff101015));
    setColour (ComboBox::backgroundColourId, kTrack);
    setColour (ComboBox::textColourId, kText);
    setColour (ComboBox::outlineColourId, Colours::transparentBlack);
    setColour (ComboBox::arrowColourId, kMuted);
    setColour (PopupMenu::backgroundColourId, kPanelHi);
    setColour (PopupMenu::textColourId, kText);
    setColour (PopupMenu::highlightedBackgroundColourId, kAcc[1]);
    setColour (Label::textColourId, kText);
    setColour (TextButton::buttonColourId, kTrack);
    setColour (TextButton::textColourOffId, kText);
    setColour (ToggleButton::textColourId, kText);
    setColour (ToggleButton::tickColourId, kAcc[1]);
    setColour (ToggleButton::tickDisabledColourId, kMuted);
}

void RackLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start,
                                        float end, Slider& s)
{
    const auto accent = s.findColour (Slider::rotarySliderFillColourId);
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float ang = start + pos * (end - start);
    const float lw = jmax (2.5f, r * 0.16f);

    Path track;
    track.addCentredArc (c.x, c.y, r - lw, r - lw, 0, start, end, true);
    g.setColour (kTrack);
    g.strokePath (track, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    Path val;
    val.addCentredArc (c.x, c.y, r - lw, r - lw, 0, start, ang, true);
    g.setColour (accent);
    g.strokePath (val, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    const float ir = r - lw * 2.2f;
    g.setColour (kPanelHi.brighter (0.15f));
    g.fillEllipse (c.x - ir, c.y - ir, ir * 2, ir * 2);
    g.setColour (kText);
    const Point<float> tip (c.x + (ir - 3) * std::sin (ang), c.y - (ir - 3) * std::cos (ang));
    g.drawLine (c.x + ir * 0.25f * std::sin (ang), c.y - ir * 0.25f * std::cos (ang), tip.x, tip.y, 2.0f);
}

void RackLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool hi, bool down)
{
    if (b.getComponentID() != "power")
    {
        LookAndFeel_V4::drawToggleButton (g, b, hi, down);
        return;
    }
    const auto accent = b.findColour (ToggleButton::tickColourId);
    auto r = b.getLocalBounds().toFloat().reduced (3.0f);
    const float d = jmin (r.getWidth(), r.getHeight());
    auto circ = r.withSizeKeepingCentre (d, d);
    const bool onState = b.getToggleState();
    g.setColour (onState ? accent : kTrack);
    g.fillEllipse (circ);
    if (onState)
    {
        g.setColour (accent.withAlpha (0.35f));
        g.drawEllipse (circ.expanded (2.0f), 2.0f);
    }
    g.setColour (onState ? kBg : kMuted);
    const auto cc = circ.getCentre();
    const float rr = d * 0.26f;
    Path p;
    p.addCentredArc (cc.x, cc.y, rr, rr, 0, 0.7f, MathConstants<float>::twoPi - 0.7f, true);
    g.strokePath (p, PathStrokeType (1.8f));
    g.drawLine (cc.x, cc.y - rr - 1.5f, cc.x, cc.y - rr * 0.2f, 1.8f);
}

//==============================================================================
ModulePanel::ModulePanel (AudioProcessorValueTreeState& s, const String& t, const String& sub,
                          const String& powerId, Colour acc, int columns)
    : state (s), title (t), subtitle (sub), accent (acc), cols (columns)
{
    if (powerId.isNotEmpty())
    {
        power.setComponentID ("power");
        power.setColour (ToggleButton::tickColourId, accent);
        power.setTooltip ("Encender / apagar modulo");
        addAndMakeVisible (power);
        powerAtt = std::make_unique<BA> (state, powerId, power);
        powerParam = state.getRawParameterValue (powerId);
        power.onClick = [this] { refreshPower(); };
    }
}

void ModulePanel::addKnob (const String& id, const String& label)
{
    Knob k;
    k.s = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
    k.s->setTextBoxStyle (Slider::TextBoxBelow, false, 78, 15);
    k.s->setColour (Slider::rotarySliderFillColourId, accent);
    k.s->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k.s->setColour (Slider::textBoxBackgroundColourId, Colour (0xff101015));
    k.l = std::make_unique<Label> ("", label);
    k.l->setJustificationType (Justification::centred);
    k.l->setFont (FontOptions (11.5f));
    k.l->setColour (Label::textColourId, kMuted);
    addAndMakeVisible (*k.s);
    addAndMakeVisible (*k.l);
    k.a = std::make_unique<SA> (state, id, *k.s);
    k.s->setDoubleClickReturnValue (true, state.getParameter (id)->convertFrom0to1 (state.getParameter (id)->getDefaultValue()));
    knobs.push_back (std::move (k));
}

void ModulePanel::addChoice (const String& id, const String& label)
{
    Choice c;
    c.c = std::make_unique<ComboBox>();
    if (auto* prm = dynamic_cast<AudioParameterChoice*> (state.getParameter (id)))
        c.c->addItemList (prm->choices, 1);
    c.l = std::make_unique<Label> ("", label);
    c.l->setFont (FontOptions (11.0f));
    c.l->setColour (Label::textColourId, kMuted);
    addAndMakeVisible (*c.c);
    addAndMakeVisible (*c.l);
    c.a = std::make_unique<CA> (state, id, *c.c);
    choices.push_back (std::move (c));
}

void ModulePanel::addToggle (const String& id, const String& label)
{
    Toggle t;
    t.b = std::make_unique<ToggleButton> (label);
    t.b->setColour (ToggleButton::tickColourId, accent);
    addAndMakeVisible (*t.b);
    t.a = std::make_unique<BA> (state, id, *t.b);
    toggles.push_back (std::move (t));
}

void ModulePanel::refreshPower()
{
    const bool onState = powerParam == nullptr || powerParam->load() > 0.5f;
    for (auto* c : getChildren())
        if (c != &power)
            c->setAlpha (onState ? 1.0f : 0.35f);
    repaint();
}

void ModulePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (kPanel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (accent.withAlpha (0.8f));
    g.fillRoundedRectangle (r.removeFromTop (3.0f).reduced (10.0f, 0), 1.5f);

    const int left = powerParam != nullptr ? 38 : 12;
    g.setColour (kText);
    g.setFont (FontOptions (14.5f, Font::bold));
    g.drawText (title, left, 8, getWidth() - left - 8, 18, Justification::centredLeft);
    g.setColour (kMuted);
    g.setFont (FontOptions (10.5f));
    if (subtitle.isNotEmpty())
        g.drawText (subtitle, left, 25, getWidth() - left - 8, 14, Justification::centredLeft, true);

    if (extraText.isNotEmpty())
    {
        g.setColour (accent);
        g.setFont (FontOptions (11.0f));
        g.drawText (extraText, 10, getHeight() - 20, getWidth() - 20, 16, Justification::centredRight);
    }
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    if (powerParam != nullptr)
        power.setBounds (6, 8, 28, 28);
    r.removeFromTop (subtitle.isNotEmpty() ? 46 : 30);
    r.removeFromBottom (extraText.isNotEmpty() ? 20 : 4);

    // Menús en cuadrícula
    const int choiceCols = jmax (1, jmin (cols, (int) choices.size()));
    const int cw = r.getWidth() / choiceCols;
    for (size_t i = 0; i < choices.size(); i += (size_t) choiceCols)
    {
        auto row = r.removeFromTop (40);
        for (size_t j = i; j < jmin (choices.size(), i + (size_t) choiceCols); ++j)
        {
            auto cell = row.removeFromLeft (cw).reduced (3, 0);
            choices[j].l->setBounds (cell.removeFromTop (14));
            choices[j].c->setBounds (cell.removeFromTop (23));
        }
    }
    for (auto& t : toggles)
        t.b->setBounds (r.removeFromTop (24).reduced (2, 0));

    // Perillas
    if (knobs.empty())
        return;
    const int rows = ((int) knobs.size() + cols - 1) / cols;
    const int cellH = jmin (96, r.getHeight() / rows);
    const int kw = r.getWidth() / cols;
    for (int i = 0; i < (int) knobs.size(); ++i)
    {
        const int rowIdx = i / cols, col = i % cols;
        const int inRow = jmin (cols, (int) knobs.size() - rowIdx * cols);
        const int xOff = (r.getWidth() - inRow * kw) / 2;
        Rectangle<int> cell (r.getX() + xOff + col * kw, r.getY() + rowIdx * cellH, kw, cellH);
        knobs[(size_t) i].l->setBounds (cell.removeFromTop (14));
        knobs[(size_t) i].s->setBounds (cell.reduced (2, 0).withTrimmedBottom (6));
    }
}

//==============================================================================
BassRackEditor::BassRackEditor (BassRackProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    auto& s = proc.apvts;

    auto make = [&s] (const String& t, const String& sub, const String& pw, Colour c, int cols)
    { return std::make_unique<ModulePanel> (s, t, sub, pw, c, cols); };

    // Fila 1: cadena de diseño del bajo
    auto split = make ("1 SPLIT SUB / MIDS", "Sub limpio aparte (Calyx & Teebee)", "splitOn", kAcc[0], 3);
    split->addToggle ("subMono", "Sub en mono");
    split->addKnob ("splitFreq", "Cruce");
    split->addKnob ("subGain", "Sub nivel");
    split->addKnob ("subDrive", "Sub sat.");

    auto drv = make ("2 DRIVE", "Distorsion x4 (Trash, Ohmicide, Saturn)", "drvOn", kAcc[1], 2);
    drv->addChoice ("drvType", "Tipo");
    drv->addKnob ("drvAmount", "Drive");
    drv->addKnob ("drvBias", "Asimetria");
    drv->addKnob ("drvTone", "Tono");
    drv->addKnob ("drvMix", "Mix");

    auto fmt = make ("3 FORMANT", "Bajo que habla (vocales estilo Skrillex)", "fmtOn", kAcc[2], 2);
    fmt->addKnob ("fmtVowel", "Vocal");
    fmt->addKnob ("fmtShift", "Shift");
    fmt->addKnob ("fmtRes", "Resonancia");
    fmt->addKnob ("fmtMix", "Mix");

    auto ott = make ("4 MULTIBANDA OTT", "Comp. arriba/abajo en 3 bandas", "ottOn", kAcc[3], 3);
    ott->addKnob ("ottDepth", "Depth");
    ott->addKnob ("ottTime", "Tiempo");
    ott->addKnob ("ottOut", "Salida");
    ott->addKnob ("ottUp", "Arriba");
    ott->addKnob ("ottDown", "Abajo");
    ott->extraText = " ";

    auto dsp = make ("5 DISPERSOR", "Rotacion de fase all-pass (Disperser)", "dspOn", kAcc[4], 3);
    dsp->addKnob ("dspAmount", "Etapas");
    dsp->addKnob ("dspFreq", "Frecuencia");
    dsp->addKnob ("dspPinch", "Pinch");

    // Fila 2: ritmo, limpieza y volumen del drop
    auto lfo = make ("6 LFO / SIDECHAIN", "Volumen ritmico y ducking (LFO Tool, sidechain al kick)", "lfoOn", kAcc[5], 5);
    lfo->addChoice ("lfoSource", "Fuente");
    lfo->addChoice ("lfoRate", "Ritmo");
    lfo->addChoice ("lfoShape", "Forma");
    lfo->addChoice ("lfoTarget", "Destino");
    lfo->addKnob ("lfoDepth", "Profundidad");
    lfo->addKnob ("lfoPhase", "Fase");
    lfo->addKnob ("lfoFormant", "LFO > vocal");
    lfo->addKnob ("duckSens", "SC umbral");
    lfo->addKnob ("duckRelease", "SC release");
    lfo->extraText = " ";

    auto eq = make ("7 EQ", "Cortes y resonancias (Pro-Q)", "eqOn", kAcc[6], 3);
    eq->addKnob ("eqLowCut", "Low cut");
    eq->addKnob ("eqPeakFreq", "Pico freq");
    eq->addKnob ("eqHighCut", "High cut");
    eq->addKnob ("eqPeakGain", "Pico dB");
    eq->addKnob ("eqPeakQ", "Pico Q");

    auto clip = make ("8 CLIPPER", "Recorte suave/duro x4 (StandardCLIP, KClip)", "clipOn", kAcc[7], 3);
    clip->addKnob ("clipDrive", "Drive");
    clip->addKnob ("clipCeiling", "Techo");
    clip->addKnob ("clipSoft", "Suavidad");

    auto lim = make ("9 LIMITER", "Techo final con lookahead (Pro-L)", "limOn", kAcc[8], 3);
    lim->addKnob ("limDrive", "Ganancia");
    lim->addKnob ("limRelease", "Release");
    lim->addKnob ("limCeiling", "Techo");
    lim->extraText = " ";

    ottPanel = ott.get();
    limPanel = lim.get();
    lfoPanel = lfo.get();

    row1.push_back (std::move (split));
    row1.push_back (std::move (drv));
    row1.push_back (std::move (fmt));
    row1.push_back (std::move (ott));
    row1.push_back (std::move (dsp));
    row2.push_back (std::move (lfo));
    row2.push_back (std::move (eq));
    row2.push_back (std::move (clip));
    row2.push_back (std::move (lim));

    globalPanel = make ("GLOBAL", {}, {}, kAcc[9], 3);
    globalPanel->addKnob ("inGain", "Entrada");
    globalPanel->addKnob ("outGain", "Salida");
    globalPanel->addKnob ("mix", "Mix");
    addAndMakeVisible (*globalPanel);

    for (auto* row : { &row1, &row2 })
        for (auto& panel : *row)
        {
            addAndMakeVisible (*panel);
            panel->refreshPower();
        }

    const auto& presets = proc.getPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
        presetBox.addItem (presets[(size_t) i].name, i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.onChange = [this] { loadPreset (presetBox.getSelectedId() - 1); };
    prevBtn.onClick = [this] { loadPreset (jmax (0, proc.getCurrentProgram() - 1)); };
    nextBtn.onClick = [this] { loadPreset (jmin (proc.getNumPrograms() - 1, proc.getCurrentProgram() + 1)); };
    presetInfo.setFont (FontOptions (12.0f));
    presetInfo.setColour (Label::textColourId, kMuted);
    presetInfo.setJustificationType (Justification::topLeft);
    presetInfo.setText (presets[(size_t) jlimit (0, (int) presets.size() - 1, proc.getCurrentProgram())].description,
                        dontSendNotification);
    for (auto* c : std::initializer_list<Component*> { &presetBox, &prevBtn, &nextBtn, &presetInfo })
        addAndMakeVisible (c);

    setSize (1240, 700);
    startTimerHz (30);
}

BassRackEditor::~BassRackEditor() { setLookAndFeel (nullptr); }

void BassRackEditor::loadPreset (int index)
{
    proc.setCurrentProgram (index);
    presetBox.setSelectedId (index + 1, dontSendNotification);
    presetInfo.setText (proc.getPresets()[(size_t) index].description, dontSendNotification);
    for (auto* row : { &row1, &row2 })
        for (auto& panel : *row)
            panel->refreshPower();
}

void BassRackEditor::timerCallback()
{
    const float pk = proc.outPeak.load();
    meter = jmax (pk, meter * 0.85f);

    String ottTxt = "GR  L " + String (proc.ottGr[0].load(), 1) + "  M " + String (proc.ottGr[1].load(), 1)
                    + "  H " + String (proc.ottGr[2].load(), 1) + " dB";
    ottPanel->extraText = ottTxt;
    limPanel->extraText = "Reduccion " + String (proc.limiterGr.load(), 1) + " dB";
    lfoPanel->extraText = "Volumen LFO " + String (roundToInt (proc.lfoDisplay.load() * 100.0f)) + " %";
    ottPanel->repaint (0, ottPanel->getHeight() - 22, ottPanel->getWidth(), 22);
    limPanel->repaint (0, limPanel->getHeight() - 22, limPanel->getWidth(), 22);
    lfoPanel->repaint (0, lfoPanel->getHeight() - 22, lfoPanel->getWidth(), 22);

    for (auto* row : { &row1, &row2 })
        for (auto& panel : *row)
            panel->refreshPower();

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    repaint (getWidth() - 332, 12, 18, 118);
}

void BassRackEditor::paint (Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kText);
    g.setFont (FontOptions (30.0f, Font::bold));
    g.drawText ("BASSRACK", 20, 12, 260, 34, Justification::centredLeft);
    g.setColour (kAcc[1]);
    g.setFont (FontOptions (12.0f));
    g.drawText ("GenreRack  |  bass music / drops", 22, 44, 300, 16, Justification::centredLeft);

    // Medidor de salida
    const Rectangle<float> m ((float) getWidth() - 330.0f, 16.0f, 12.0f, 110.0f);
    g.setColour (kTrack);
    g.fillRoundedRectangle (m, 3.0f);
    const float db = jlimit (-48.0f, 0.0f, bassdsp::gainToDb (meter));
    const float h = m.getHeight() * (db + 48.0f) / 48.0f;
    g.setColour (meter > 0.99f ? Colour (0xffef4444) : kAcc[4]);
    g.fillRoundedRectangle (m.withTop (m.getBottom() - h), 3.0f);
}

void BassRackEditor::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (124);
    globalPanel->setBounds (top.removeFromRight (300));
    top.removeFromRight (40);
    top.removeFromLeft (300);
    auto presetRow = top.removeFromTop (30);
    prevBtn.setBounds (presetRow.removeFromLeft (30));
    nextBtn.setBounds (presetRow.removeFromRight (30));
    presetBox.setBounds (presetRow.reduced (6, 0));
    presetInfo.setBounds (top.reduced (0, 6));

    r.removeFromTop (8);
    const int gap = 8;
    const int rowH = (r.getHeight() - gap) / 2;
    auto layoutRow = [gap] (Rectangle<int> area, std::vector<std::unique_ptr<ModulePanel>>& panels,
                            std::vector<int> units)
    {
        int totalUnits = 0;
        for (int u : units) totalUnits += u;
        const float unitW = (float) (area.getWidth() - gap * ((int) panels.size() - 1)) / (float) totalUnits;
        for (size_t i = 0; i < panels.size(); ++i)
        {
            const int w = roundToInt (unitW * (float) units[i]);
            panels[i]->setBounds (area.removeFromLeft (i + 1 == panels.size() ? area.getWidth() : w));
            area.removeFromLeft (gap);
        }
    };
    layoutRow (r.removeFromTop (rowH), row1, { 1, 1, 1, 1, 1 });
    r.removeFromTop (gap);
    layoutRow (r, row2, { 2, 1, 1, 1 });
}
