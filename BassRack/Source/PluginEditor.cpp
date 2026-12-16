#include "PluginEditor.h"

using namespace juce;
namespace col = ui::col;

namespace
{
const Colour kAcc[] { Colour (0xff38bdf8), Colour (0xffff5a2a), Colour (0xffe879f9), Colour (0xfffacc15),
                      Colour (0xff34d399), Colour (0xffa78bfa), Colour (0xff60a5fa), Colour (0xfff87171),
                      Colour (0xfff97316), Colour (0xffece8de) };
}

//==============================================================================
RackLookAndFeel::RackLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, col::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, kAcc[1].withAlpha (0.4f));
    setColour (Label::outlineColourId, Colours::transparentBlack);
    setColour (Label::outlineWhenEditingColourId, kAcc[1]);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, kAcc[1]);
    setColour (TextEditor::backgroundColourId, col::screen);
    setColour (ComboBox::backgroundColourId, col::track);
    setColour (ComboBox::textColourId, col::text);
    setColour (ComboBox::outlineColourId, Colours::transparentBlack);
    setColour (ComboBox::arrowColourId, col::muted);
    setColour (PopupMenu::backgroundColourId, col::panelHi);
    setColour (PopupMenu::textColourId, col::text);
    setColour (PopupMenu::highlightedBackgroundColourId, kAcc[1]);
    setColour (PopupMenu::highlightedTextColourId, col::bg);
    setColour (Label::textColourId, col::text);
    setColour (TextButton::buttonColourId, col::track);
    setColour (TextButton::textColourOffId, col::text);
    setColour (ToggleButton::textColourId, col::text);
    setColour (ToggleButton::tickColourId, kAcc[1]);
    setColour (ToggleButton::tickDisabledColourId, col::muted);
}

Typeface::Ptr RackLookAndFeel::getTypefaceForFont (const Font& f)
{
    auto& fonts = ui::Fonts::get();
    return f.isBold() ? fonts.bold : fonts.regular;
}

Label* RackLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (ui::Fonts::make (12.5f, 1));
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (Label::textColourId, col::text);
    if (s.getSliderStyle() == Slider::LinearBar)
        l->setJustificationType (Justification::centred);
    return l;
}

void RackLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start,
                                        float end, Slider& s)
{
    const auto accent = s.findColour (Slider::rotarySliderFillColourId);
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float ang = start + pos * (end - start);
    const float arcR = r - 3.0f;
    const float lw = jmax (2.5f, r * 0.13f);

    // Marcas de escala
    g.setColour (col::muted.withAlpha (0.35f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        const float r0 = arcR + lw * 0.5f + 1.0f, r1 = r0 + 2.5f;
        g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
    }

    Path track;
    track.addCentredArc (c.x, c.y, arcR - lw * 0.5f, arcR - lw * 0.5f, 0, start, end, true);
    g.setColour (col::track);
    g.strokePath (track, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));

    // Arco de valor (bipolar si el rango cruza el cero)
    const double mn = s.getMinimum(), mx = s.getMaximum();
    float from = start;
    if (mn < 0.0 && mx > 0.0)
        from = start + (float) s.valueToProportionOfLength (0.0) * (end - start);
    if (std::abs (ang - from) > 0.01f)
    {
        Path val;
        val.addCentredArc (c.x, c.y, arcR - lw * 0.5f, arcR - lw * 0.5f, 0, jmin (from, ang), jmax (from, ang), true);
        g.setColour (accent.withAlpha (0.22f));
        g.strokePath (val, PathStrokeType (lw * 2.4f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // Cuerpo con degradado
    const float ir = arcR - lw * 1.6f;
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - ir, c.y - ir + 2.0f, ir * 2, ir * 2);
    g.setGradientFill (ColourGradient (Colour (0xff3a3a46), c.x, c.y - ir, Colour (0xff16161c), c.x, c.y + ir, false));
    g.fillEllipse (c.x - ir, c.y - ir, ir * 2, ir * 2);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawEllipse (c.x - ir + 0.5f, c.y - ir + 0.5f, ir * 2 - 1, ir * 2 - 1, 1.0f);

    // Indicador
    const float sx = std::sin (ang), cy = -std::cos (ang);
    g.setColour (col::text);
    g.drawLine (c.x + sx * ir * 0.35f, c.y + cy * ir * 0.35f, c.x + sx * ir * 0.85f, c.y + cy * ir * 0.85f, 2.2f);
    g.setColour (accent);
    g.fillEllipse (c.x + sx * ir * 0.85f - 2.0f, c.y + cy * ir * 0.85f - 2.0f, 4.0f, 4.0f);
}

void RackLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                                        Slider::SliderStyle style, Slider& s)
{
    if (style != Slider::LinearBar)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s);
        return;
    }
    auto r = Rectangle<int> (x, y, w, h).toFloat();
    g.setColour (col::track);
    g.fillRoundedRectangle (r, 4.0f);
    // Relleno desde el cero si el rango es bipolar
    float from = r.getX();
    if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
        from = r.getX() + (float) s.valueToProportionOfLength (0.0) * r.getWidth();
    const float to = jlimit (r.getX(), r.getRight(), pos);
    auto fill = Rectangle<float>::leftTopRightBottom (jmin (from, to), r.getY(), jmax (from, to), r.getBottom());
    g.setColour (s.findColour (Slider::trackColourId));
    g.fillRoundedRectangle (fill, 4.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
}

void RackLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool hi, bool down)
{
    ignoreUnused (down);
    const auto accent = b.findColour (ToggleButton::tickColourId);
    if (b.getComponentID() != "power")
    {
        // Interruptor tipo "pill"
        auto r = b.getLocalBounds().toFloat();
        auto pill = r.removeFromLeft (28.0f).withSizeKeepingCentre (26.0f, 14.0f);
        const bool on = b.getToggleState();
        g.setColour (on ? accent : col::track);
        g.fillRoundedRectangle (pill, 7.0f);
        g.setColour (on ? col::bg : col::muted);
        const float kx = on ? pill.getRight() - 12.0f : pill.getX() + 2.0f;
        g.fillEllipse (kx, pill.getY() + 2.0f, 10.0f, 10.0f);
        g.setColour (col::text.withAlpha (hi ? 1.0f : 0.85f));
        g.setFont (ui::Fonts::make (12.5f, 1));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), Justification::centredLeft);
        return;
    }
    auto r = b.getLocalBounds().toFloat().reduced (3.0f);
    const float d = jmin (r.getWidth(), r.getHeight());
    auto circ = r.withSizeKeepingCentre (d, d);
    const bool onState = b.getToggleState();
    if (onState)
    {
        g.setColour (accent.withAlpha (0.25f));
        g.fillEllipse (circ.expanded (3.0f));
    }
    g.setColour (onState ? accent : col::track);
    g.fillEllipse (circ);
    g.setColour (onState ? col::bg : col::muted);
    const auto cc = circ.getCentre();
    const float rr = d * 0.26f;
    Path p;
    p.addCentredArc (cc.x, cc.y, rr, rr, 0, 0.7f, MathConstants<float>::twoPi - 0.7f, true);
    g.strokePath (p, PathStrokeType (1.8f));
    g.drawLine (cc.x, cc.y - rr - 1.5f, cc.x, cc.y - rr * 0.2f, 1.8f);
}

void RackLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (col::track);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colours::white.withAlpha (box.hasKeyboardFocus (false) ? 0.15f : 0.05f));
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (col::muted);
    g.strokePath (arrow, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

void RackLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& base, bool hi, bool down)
{
    auto r = b.getLocalBounds().toFloat();
    g.setColour (down ? base.brighter (0.35f) : (hi ? base.brighter (0.15f) : base));
    g.fillRoundedRectangle (r, 5.0f);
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
        power.onClick = [this] { refreshPower (true); };
    }
}

void ModulePanel::addKnob (const String& id, const String& label)
{
    Knob k;
    k.s = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
    k.s->setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
    k.s->setColour (Slider::rotarySliderFillColourId, accent);
    k.s->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    k.s->setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    k.s->setMouseDragSensitivity (220);
    k.l = std::make_unique<Label> ("", label.toUpperCase());
    k.l->setJustificationType (Justification::centred);
    k.l->setFont (ui::Fonts::make (11.0f, 1));
    k.l->setColour (Label::textColourId, col::muted);
    k.l->setInterceptsMouseClicks (false, false);
    addAndMakeVisible (*k.s);
    addAndMakeVisible (*k.l);
    k.a = std::make_unique<SA> (state, id, *k.s);
    auto* prm = state.getParameter (id);
    k.s->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    k.s->setTooltip (prm->getName (64) + "  (doble clic = valor por defecto)");
    knobs.push_back (std::move (k));
}

void ModulePanel::addChoice (const String& id, const String& label)
{
    Choice c;
    c.c = std::make_unique<ComboBox>();
    if (auto* prm = dynamic_cast<AudioParameterChoice*> (state.getParameter (id)))
        c.c->addItemList (prm->choices, 1);
    c.l = std::make_unique<Label> ("", label.toUpperCase());
    c.l->setFont (ui::Fonts::make (10.5f, 1));
    c.l->setColour (Label::textColourId, col::muted);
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

void ModulePanel::setDisplay (std::unique_ptr<ui::Display> d)
{
    display = std::move (d);
    addAndMakeVisible (*display);
}

void ModulePanel::addExtra (Component& c, int height)
{
    extras.push_back ({ &c, height });
    addAndMakeVisible (c);
}

void ModulePanel::enableMultiband (const String& prefix)
{
    mbButton.setClickingTogglesState (true);
    mbButton.setColour (TextButton::buttonColourId, col::track);
    mbButton.setColour (TextButton::buttonOnColourId, accent);
    mbButton.setColour (TextButton::textColourOffId, col::muted);
    mbButton.setColour (TextButton::textColourOnId, col::bg);
    mbButton.setTooltip ("Multibanda: el efecto actua solo en las bandas que dejes encendidas");
    addAndMakeVisible (mbButton);
    mbAtt = std::make_unique<BA> (state, prefix + "Mb", mbButton);
    mbParam = state.getRawParameterValue (prefix + "Mb");
    bandBar = std::make_unique<ui::BandBar> (state, prefix, accent);
    addChildComponent (*bandBar);
}

void ModulePanel::refreshPower (bool force)
{
    if (mbParam != nullptr)
    {
        const bool mb = mbParam->load() > 0.5f;
        if (mb != lastMb || force)
        {
            lastMb = mb;
            bandBar->setVisible (mb);
            resized();
        }
    }
    const bool onState = powerParam == nullptr || powerParam->load() > 0.5f;
    if (onState == lastOn && ! force)
        return;
    lastOn = onState;
    for (auto* c : getChildren())
        if (c != &power)
            c->setAlpha (onState ? 1.0f : 0.38f);
    repaint();
}

void ModulePanel::mouseMove (const MouseEvent& e)
{
    setMouseCursor (draggable && e.y < 46 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

void ModulePanel::mouseDown (const MouseEvent& e)
{
    headerDrag = draggable && e.y < 46 && onHeaderDrag != nullptr;
    if (headerDrag) onHeaderDrag (e, 0);
}

void ModulePanel::mouseDrag (const MouseEvent& e)
{
    if (headerDrag) onHeaderDrag (e, 1);
}

void ModulePanel::mouseUp (const MouseEvent& e)
{
    if (headerDrag) onHeaderDrag (e, 2);
    headerDrag = false;
}

void ModulePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient (col::panelHi, 0, 0, col::panel, 0, r.getHeight(), false));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (lastOn ? accent.withAlpha (0.28f) : Colours::white.withAlpha (0.05f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    if (lastOn)
    {
        g.setGradientFill (ColourGradient (accent.withAlpha (0.12f), 0, 0, Colours::transparentBlack, 0, 60.0f, false));
        g.fillRoundedRectangle (r.withHeight (60.0f), 10.0f);
    }

    const int left = powerParam != nullptr ? 42 : 14;
    g.setColour (col::text);
    g.setFont (ui::Fonts::make (16.0f, 2));
    g.drawText (title, left, 9, getWidth() - left - 30, 20, Justification::centredLeft);
    if (draggable)
    {
        // agarradera: 2x3 puntos junto al número
        g.setColour (col::muted.withAlpha (0.6f));
        const float gx = (float) getWidth() - (mbParam != nullptr ? 86.0f : 46.0f), gy = 14.0f;
        for (int row = 0; row < 3; ++row)
            for (int c = 0; c < 2; ++c)
                g.fillEllipse (gx + (float) c * 4.0f, gy + (float) row * 4.0f, 2.2f, 2.2f);
    }
    if (badge.isNotEmpty())
    {
        auto bb = Rectangle<float> ((float) getWidth() - 34.0f, 11.0f, 24.0f, 17.0f);
        g.setColour (accent.withAlpha (lastOn ? 0.2f : 0.08f));
        g.fillRoundedRectangle (bb, 4.0f);
        g.setColour (lastOn ? accent : col::muted);
        g.setFont (ui::Fonts::make (11.0f, 2));
        g.drawText (badge, bb, Justification::centred);
    }
    if (subtitle.isNotEmpty())
    {
        g.setColour (col::muted);
        g.setFont (ui::Fonts::make (11.0f));
        g.drawText (subtitle, left, 27, getWidth() - left - 8, 14, Justification::centredLeft, true);
    }
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (10, 0);
    if (powerParam != nullptr)
        power.setBounds (8, 9, 30, 30);
    r.removeFromTop (subtitle.isNotEmpty() ? 48 : 32);
    r.removeFromBottom (6);

    if (mbParam != nullptr)
        mbButton.setBounds (getWidth() - 74, 11, 34, 17);
    if (display == nullptr && bandBar != nullptr && lastMb)
    {
        bandBar->setBounds (r.removeFromTop (30));
        r.removeFromTop (6);
    }
    if (display != nullptr)
    {
        if (bandBar != nullptr && lastMb)
        {
            display->setBounds (r.removeFromTop (44));
            r.removeFromTop (4);
            bandBar->setBounds (r.removeFromTop (30));
        }
        else
            display->setBounds (r.removeFromTop (78));
        r.removeFromTop (6);
    }

    const int choiceCols = jmax (1, jmin (choiceColumns > 0 ? choiceColumns : cols, (int) choices.size()));
    const int cw = r.getWidth() / choiceCols;
    for (size_t i = 0; i < choices.size(); i += (size_t) choiceCols)
    {
        auto row = r.removeFromTop (42);
        for (size_t j = i; j < jmin (choices.size(), i + (size_t) choiceCols); ++j)
        {
            auto cell = row.removeFromLeft (cw).reduced (3, 0);
            choices[j].l->setBounds (cell.removeFromTop (15));
            choices[j].c->setBounds (cell.removeFromTop (24));
        }
    }
    for (auto& t : toggles)
        t.b->setBounds (r.removeFromTop (26).reduced (2, 2));
    for (auto& [c, h] : extras)
    {
        if (h < 0) { c->setBounds (r); return; } // ocupa todo el espacio restante
        c->setBounds (r.removeFromTop (h).reduced (3, 2));
        r.removeFromTop (4);
    }

    if (knobs.empty())
        return;
    const int rows = ((int) knobs.size() + cols - 1) / cols;
    const int cellH = jmin (110, r.getHeight() / rows);
    const int kw = r.getWidth() / cols;
    const int yOff = (r.getHeight() - rows * cellH) / 2;
    for (int i = 0; i < (int) knobs.size(); ++i)
    {
        const int rowIdx = i / cols, c = i % cols;
        const int inRow = jmin (cols, (int) knobs.size() - rowIdx * cols);
        const int xOff = (r.getWidth() - inRow * kw) / 2;
        Rectangle<int> cell (r.getX() + xOff + c * kw, r.getY() + yOff + rowIdx * cellH, kw, cellH);
        knobs[(size_t) i].l->setBounds (cell.removeFromTop (14));
        knobs[(size_t) i].s->setBounds (cell.reduced (2, 0).withTrimmedBottom (4));
    }
}

//==============================================================================
BassRackEditor::BassRackEditor (BassRackProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.painter = [this] (Graphics& g) { paintContent (g); };
    auto& s = proc.apvts;

    auto make = [&s] (const String& t, const String& sub, const String& pw, Colour c, int cols)
    { return std::make_unique<ModulePanel> (s, t, sub, pw, c, cols); };

    auto split = make ("SPLIT SUB / MIDS", "Sub limpio aparte (Calyx & Teebee)", "splitOn", kAcc[0], 3);
    split->setDisplay (std::make_unique<ui::CrossoverDisplay> (proc, kAcc[0]));
    split->addToggle ("subMono", "Sub en mono");
    split->addKnob ("splitFreq", "Cruce");
    split->addKnob ("subGain", "Sub nivel");
    split->addKnob ("subDrive", "Sub sat.");

    auto drv = make ("DRIVE", "Distorsion x4 (Trash, Ohmicide, Saturn)", "drvOn", kAcc[1], 2);
    drv->setDisplay (std::make_unique<ui::DriveDisplay> (proc, kAcc[1]));
    drv->enableMultiband ("drv");
    drv->addChoice ("drvType", "Tipo");
    drv->addKnob ("drvAmount", "Drive");
    drv->addKnob ("drvBias", "Asimetria");
    drv->addKnob ("drvTone", "Tono");
    drv->addKnob ("drvMix", "Mix");

    auto fmt = make ("FORMANT", "Bajo que habla (estilo Skrillex)", "fmtOn", kAcc[2], 2);
    fmt->setDisplay (std::make_unique<ui::FormantDisplay> (proc, kAcc[2]));
    fmt->enableMultiband ("fmt");
    fmt->addKnob ("fmtVowel", "Vocal");
    fmt->addKnob ("fmtShift", "Shift");
    fmt->addKnob ("fmtRes", "Resonancia");
    fmt->addKnob ("fmtMix", "Mix");

    auto ott = make ("MULTIBANDA OTT", "Comp. arriba/abajo, 3 bandas", "ottOn", kAcc[3], 3);
    ott->setDisplay (std::make_unique<ui::OttDisplay> (proc, kAcc[3]));
    ott->enableMultiband ("ott");
    ott->addKnob ("ottDepth", "Depth");
    ott->addKnob ("ottTime", "Tiempo");
    ott->addKnob ("ottOut", "Salida");
    ott->addKnob ("ottUp", "Arriba");
    ott->addKnob ("ottDown", "Abajo");

    auto dsp = make ("DISPERSOR", "Rotacion de fase all-pass (Disperser)", "dspOn", kAcc[4], 3);
    dsp->setDisplay (std::make_unique<ui::DisperserDisplay> (proc, kAcc[4]));
    dsp->enableMultiband ("dsp");
    dsp->addKnob ("dspAmount", "Etapas");
    dsp->addKnob ("dspFreq", "Frecuencia");
    dsp->addKnob ("dspPinch", "Pinch");

    auto lfo = make ("LFO / SIDECHAIN", "Volumen ritmico y ducking (LFO Tool, kick por sidechain)", "lfoOn", kAcc[5], 5);
    lfo->setDisplay (std::make_unique<ui::LfoDisplay> (proc, kAcc[5]));
    lfo->choiceColumns = 2; // panel más angosto: menús en 2 filas para que se lean completos
    lfo->addChoice ("lfoSource", "Fuente");
    lfo->addChoice ("lfoRate", "Ritmo");
    lfo->addChoice ("lfoShape", "Forma");
    lfo->addChoice ("lfoTarget", "Destino");
    lfo->addKnob ("lfoDepth", "Profundidad");
    lfo->addKnob ("lfoPhase", "Fase");
    lfo->addKnob ("lfoFormant", "LFO > vocal");
    lfo->addKnob ("duckSens", "SC umbral");
    lfo->addKnob ("duckRelease", "SC release");

    auto eq = make ("EQ 8 BANDAS", "Funciones del EQ Eight de Ableton", "eqOn", kAcc[6], 1);
    eqModule = std::make_unique<ui::EqModule> (proc, kAcc[6]);
    eq->addExtra (*eqModule, -1);

    auto rev = make ("REVERB", "Funciones del Reverb de Ableton", "rvbOn", Colour (0xff67e8f9), 1);
    rev->enableMultiband ("rvb");
    reverbModule = std::make_unique<ui::ReverbModule> (proc, Colour (0xff67e8f9), proc.apvts.getRawParameterValue ("rvbMb"));
    rev->addExtra (*reverbModule, -1);

    auto clip = make ("CLIPPER", "Recorte x4 (StandardCLIP, KClip)", "clipOn", kAcc[7], 3);
    clip->setDisplay (std::make_unique<ui::ClipDisplay> (proc, kAcc[7]));
    clip->enableMultiband ("clip");
    clip->addKnob ("clipDrive", "Drive");
    clip->addKnob ("clipCeiling", "Techo");
    clip->addKnob ("clipSoft", "Suavidad");

    auto lim = make ("LIMITER", "Techo final con lookahead (Pro-L)", "limOn", kAcc[8], 3);
    lim->setDisplay (std::make_unique<ui::LimiterDisplay> (proc, kAcc[8]));
    lim->addKnob ("limDrive", "Ganancia");
    lim->addKnob ("limRelease", "Release");
    lim->addKnob ("limCeiling", "Techo");

    splitPanel = std::move (split);
    lfoPanel = std::move (lfo);
    fxPanels[BassRackProcessor::fxDrive] = std::move (drv);
    fxPanels[BassRackProcessor::fxFormant] = std::move (fmt);
    fxPanels[BassRackProcessor::fxOtt] = std::move (ott);
    fxPanels[BassRackProcessor::fxDisperser] = std::move (dsp);
    fxPanels[BassRackProcessor::fxReverb] = std::move (rev);
    fxPanels[BassRackProcessor::fxEq] = std::move (eq);
    fxPanels[BassRackProcessor::fxClip] = std::move (clip);
    fxPanels[BassRackProcessor::fxLimiter] = std::move (lim);
    fxUnits = { 2, 2, 2, 2, 3, 3, 2, 2 }; // ancho relativo de cada panel
    for (int fx = 0; fx < BassRackProcessor::fxCount; ++fx)
    {
        fxPanels[(size_t) fx]->draggable = true;
        fxPanels[(size_t) fx]->setTooltip ("Arrastra desde el titulo para cambiar el orden de la cadena");
        fxPanels[(size_t) fx]->onHeaderDrag = [this, fx] (const MouseEvent& e, int phase) { handleDrag (fx, e, phase); };
    }

    globalPanel = make ("GLOBAL", {}, {}, kAcc[9], 3);
    globalPanel->addKnob ("inGain", "Entrada");
    globalPanel->addKnob ("outGain", "Salida");
    globalPanel->addKnob ("mix", "Mix");
    content.addAndMakeVisible (*globalPanel);

    spectrum = std::make_unique<ui::SpectrumDisplay> (proc, kAcc[0]);
    meter = std::make_unique<ui::OutputMeter> (proc);
    content.addAndMakeVisible (*spectrum);
    content.addAndMakeVisible (*meter);

    for (auto* panel : allPanels())
    {
        content.addAndMakeVisible (*panel);
        panel->refreshPower (true);
    }

    const auto& presets = proc.getPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
        presetBox.addItem (presets[(size_t) i].name, i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.onChange = [this] { loadPreset (presetBox.getSelectedId() - 1); };
    prevBtn.onClick = [this] { loadPreset (jmax (0, proc.getCurrentProgram() - 1)); };
    nextBtn.onClick = [this] { loadPreset (jmin (proc.getNumPrograms() - 1, proc.getCurrentProgram() + 1)); };
    presetInfo.setFont (ui::Fonts::make (13.0f));
    presetInfo.setColour (Label::textColourId, col::muted);
    presetInfo.setJustificationType (Justification::topLeft);
    presetInfo.setText (presets[(size_t) jlimit (0, (int) presets.size() - 1, proc.getCurrentProgram())].description,
                        dontSendNotification);
    for (auto* c : std::initializer_list<Component*> { &presetBox, &prevBtn, &nextBtn, &presetInfo })
        content.addAndMakeVisible (c);

    layoutContent();

    setResizable (true, true);
    setResizeLimits (designW / 2, designH / 2, designW * 16 / 10, designH * 16 / 10);
    getConstrainer()->setFixedAspectRatio ((double) designW / (double) designH);

    // Tamaño inicial: el que eligió el usuario, o automático; nunca más del 70 % de la pantalla
    float scale = proc.uiScale.load() > 0.0f ? proc.uiScale.load() : 0.75f;
    if (auto* display = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = display->userArea;
        scale = jmin (scale, 0.70f * (float) area.getWidth() / (float) designW, 0.70f * (float) area.getHeight() / (float) designH);
    }
    scale = jlimit (0.5f, 1.6f, scale);
    setSize (roundToInt (designW * scale), roundToInt (designH * scale));
    sizeReady = true;
    startTimerHz (30);
}

BassRackEditor::~BassRackEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BassRackEditor::loadPreset (int index)
{
    proc.setCurrentProgram (index);
    presetBox.setSelectedId (index + 1, dontSendNotification);
    presetInfo.setText (proc.getPresets()[(size_t) index].description, dontSendNotification);
    for (auto* panel : allPanels())
        panel->refreshPower (true);
}

bool BassRackEditor::paramsChangedSinceLastTick()
{
    const auto& params = proc.getParameters();
    if (lastParamValues.size() != (size_t) params.size())
        lastParamValues.assign ((size_t) params.size(), -1.0f);
    bool changed = false;
    for (int i = 0; i < params.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (v != lastParamValues[(size_t) i]) { lastParamValues[(size_t) i] = v; changed = true; }
    }
    return changed;
}

void BassRackEditor::timerCallback()
{
    // Solo se redibuja lo que cambió: medidores y gráficos en vivo siempre, curvas fijas solo si se movió un parámetro
    const bool changed = paramsChangedSinceLastTick() || getWidth() != lastWidth;
    lastWidth = getWidth();
    spectrum->pull();
    spectrum->repaint();
    eqModule->tick (changed);
    reverbModule->tick (changed);
    meter->repaint();
    for (auto* panel : allPanels())
    {
        panel->refreshPower();
        panel->repaintDisplay (changed);
    }
    if (proc.orderVersion.load() != lastOrderVersion && draggingFx < 0)
        layoutPanels (true); // el orden cambió (preset o estado guardado)
    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
    {
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
        presetInfo.setText (proc.getPresets()[(size_t) proc.getCurrentProgram()].description, dontSendNotification);
    }
}

void BassRackEditor::paintContent (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff121219), 0, 0, col::bg, 0, (float) designH, false));
    g.fillAll();

    // Logo
    g.setColour (col::text);
    g.setFont (ui::Fonts::make (44.0f, 2));
    g.drawText ("BASS", 18, 10, 120, 50, Justification::centredLeft);
    g.setColour (kAcc[1]);
    g.drawText ("RACK", 126, 10, 140, 50, Justification::centredLeft);
    g.setColour (col::muted);
    g.setFont (ui::Fonts::make (12.0f, 1));
    g.drawText ("GENRERACK  /  BASS MUSIC  /  DROPS", 20, 56, 320, 16, Justification::centredLeft);

    // Marca de dónde caerá el panel que se está arrastrando
    if (draggingFx >= 0 && ! dropMarker.isEmpty())
    {
        g.setColour (kAcc[1].withAlpha (0.3f));
        g.fillRoundedRectangle (dropMarker.toFloat().expanded (3.0f, 0.0f), 3.0f);
        g.setColour (kAcc[1]);
        g.fillRoundedRectangle (dropMarker.toFloat(), 2.0f);
    }
}

void BassRackEditor::layoutContent()
{
    content.setBounds (0, 0, designW, designH);
    auto r = content.getLocalBounds().reduced (14);
    auto top = r.removeFromTop (156);

    globalPanel->setBounds (top.removeFromRight (290));
    top.removeFromRight (10);
    meter->setBounds (top.removeFromRight (64));
    top.removeFromRight (12);

    auto left = top.removeFromLeft (340);
    left.removeFromTop (80);
    auto presetRow = left.removeFromTop (30);
    prevBtn.setBounds (presetRow.removeFromLeft (30));
    nextBtn.setBounds (presetRow.removeFromRight (30));
    presetBox.setBounds (presetRow.reduced (6, 0));
    presetInfo.setBounds (left.withTrimmedTop (6));
    top.removeFromLeft (12);
    spectrum->setBounds (top);

    r.removeFromTop (12);
    rowsArea = r;
    layoutPanels (false);
}

std::vector<ModulePanel*> BassRackEditor::allPanels() const
{
    std::vector<ModulePanel*> v { splitPanel.get(), lfoPanel.get() };
    for (auto& p : fxPanels) v.push_back (p.get());
    return v;
}

void BassRackEditor::updateBadges()
{
    splitPanel->badge = "01";
    lfoPanel->badge = "02";
    const auto order = proc.getOrder();
    for (int slot = 0; slot < BassRackProcessor::fxCount; ++slot)
    {
        auto& panel = fxPanels[(size_t) order[(size_t) slot]];
        panel->badge = String (slot + 3).paddedLeft ('0', 2);
        panel->repaint();
    }
    splitPanel->repaint();
    lfoPanel->repaint();
}

// Distribuye Split + LFO (fijos) y los 8 efectos en el orden actual, en dos filas
void BassRackEditor::layoutPanels (bool animate)
{
    lastOrderVersion = proc.orderVersion.load();
    const auto order = proc.getOrder();
    std::vector<std::pair<ModulePanel*, int>> seq { { splitPanel.get(), 2 }, { lfoPanel.get(), 3 } };
    for (int fx : order)
        seq.push_back ({ fxPanels[(size_t) fx].get(), fxUnits[(size_t) fx] });

    // Primera fila hasta ~12 unidades, el resto en la segunda
    size_t split = 0;
    int acc = 0;
    while (split < seq.size() && acc + seq[split].second <= 12) acc += seq[split++].second;

    const int gap = 10;
    const int rowH = (rowsArea.getHeight() - gap) / 2;
    auto placeRow = [&] (Rectangle<int> area, size_t from, size_t to)
    {
        int total = 0;
        for (size_t i = from; i < to; ++i) total += seq[i].second;
        const float unitW = (float) (area.getWidth() - gap * (int) (to - from - 1)) / (float) jmax (1, total);
        for (size_t i = from; i < to; ++i)
        {
            const int w = i + 1 == to ? area.getWidth() : roundToInt (unitW * (float) seq[i].second);
            const auto b = area.removeFromLeft (w);
            area.removeFromLeft (gap);
            auto* p = seq[i].first;
            if (animate && p->getBounds() != b)
                Desktop::getInstance().getAnimator().animateComponent (p, b, 1.0f, 180, false, 1.0, 0.4);
            else
                p->setBounds (b);
        }
    };
    auto rows = rowsArea;
    placeRow (rows.removeFromTop (rowH), 0, split);
    rows.removeFromTop (gap);
    placeRow (rows, split, seq.size());
    updateBadges();
}

// Arrastrar un panel desde su cabecera para cambiar el orden
void BassRackEditor::handleDrag (int fx, const MouseEvent& e, int phase)
{
    auto* panel = fxPanels[(size_t) fx].get();
    const auto pos = e.getEventRelativeTo (&content).getPosition();
    if (phase == 0)
    {
        draggingFx = fx;
        dragOffset = pos - panel->getPosition();
        panel->toFront (false);
        panel->setAlpha (0.85f);
        return;
    }
    if (draggingFx != fx) return;

    // Lista de los demás efectos en su orden, con sus posiciones actuales
    const auto order = proc.getOrder();
    std::vector<int> others;
    for (int v : order) if (v != fx) others.push_back (v);

    if (phase == 1)
    {
        panel->setTopLeftPosition (pos - dragOffset);
        // Índice de inserción: cuántos paneles quedan "antes" del mouse en orden de lectura
        int idx = 0;
        Rectangle<int> marker;
        for (size_t i = 0; i < others.size(); ++i)
        {
            const auto b = fxPanels[(size_t) others[i]]->getBounds();
            const bool before = pos.y > b.getBottom() || (pos.y >= b.getY() && pos.x > b.getCentreX());
            if (before)
            {
                idx = (int) i + 1;
                marker = Rectangle<int> (b.getRight() + 3, b.getY(), 4, b.getHeight());
            }
        }
        if (idx == 0)
        {
            const auto b = fxPanels[(size_t) others.front()]->getBounds();
            marker = Rectangle<int> (b.getX() - 7, b.getY(), 4, b.getHeight());
        }
        if (idx != dropIndex || marker != dropMarker)
        {
            dropIndex = idx;
            dropMarker = marker;
            content.repaint();
        }
        return;
    }

    // Soltar: aplicar el nuevo orden
    std::array<int, BassRackProcessor::fxCount> next {};
    int k = 0;
    const int at = jlimit (0, (int) others.size(), dropIndex < 0 ? (int) others.size() : dropIndex);
    for (int i = 0; i <= (int) others.size(); ++i)
    {
        if (i == at) next[(size_t) k++] = fx;
        if (i < (int) others.size()) next[(size_t) k++] = others[(size_t) i];
    }
    panel->setAlpha (1.0f);
    draggingFx = -1;
    dropIndex = -1;
    dropMarker = {};
    proc.setOrder (next);
    layoutPanels (true);
    content.repaint();
}

void BassRackEditor::resized()
{
    const float scale = (float) getWidth() / (float) designW;
    content.setTransform (AffineTransform::scale (scale));
    if (sizeReady)
        proc.uiScale.store (scale); // recordar el tamaño elegido
}
