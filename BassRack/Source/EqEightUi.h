#pragma once

#include "Visuals.h"

// Módulo EQ de 8 bandas dentro del rack, con el mismo estilo visual que los demás módulos.
// Funciones tomadas del EQ Eight de Ableton: 8 bandas con 8 tipos de filtro, Freq / Gain / Q
// de la banda seleccionada, modos Stereo / L-R / M-S con Edit, Adaptive Q, Scale, Gain,
// oversampling, analizador y puntos arrastrables en el gráfico.
namespace ui
{
inline void setParamValue (AudioProcessorValueTreeState& s, const String& pid, float value)
{
    if (auto* p = s.getParameter (pid))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

//==============================================================================
class EqGraph : public Component
{
public:
    EqGraph (BassRackProcessor& p, Analyser& a, Colour acc) : proc (p), analyser (a), refs (p.apvts), accent (acc) {}

    bool analyze = true;
    int editSet = 0, selected = 0;
    std::function<void (int)> onSelect;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::screen);
        g.fillRoundedRectangle (r, 6.0f);
        const auto plot = plotArea();
        const double sr = jmax (44100.0, proc.getSampleRateForDisplay());
        const auto prm = refs.read();

        g.setColour (col::grid);
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
            g.drawVerticalLine ((int) xOf (f, plot), plot.getY(), plot.getBottom());
        for (int db : { -12, -6, 6, 12 })
            g.drawHorizontalLine ((int) yOf ((float) db, plot), plot.getX(), plot.getRight());
        g.setColour (col::muted.withAlpha (0.45f));
        g.drawHorizontalLine ((int) yOf (0.0f, plot), plot.getX(), plot.getRight());

        if (analyze)
            analyser.draw (g, plot, sr, accent, Colour (0xffa78bfa), 0.0f, -90.0f, 0.12f, 0.16f);

        if (prm.mode != eq8::stereo)
            stroke (g, curve (prm, 1 - editSet, plot, sr), col::muted.withAlpha (0.6f), 1.3f);

        const auto p = curve (prm, editSet, plot, sr);
        Path fill (p);
        fill.lineTo (plot.getRight(), yOf (0.0f, plot));
        fill.lineTo (plot.getX(), yOf (0.0f, plot));
        fill.closeSubPath();
        g.setColour (accent.withAlpha (0.14f));
        g.fillPath (fill);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (p, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
        stroke (g, p, accent, 1.8f);

        for (int b = 0; b < eq8::numBands; ++b)
        {
            if (! prm.sets[(size_t) editSet][(size_t) b].on) continue;
            const auto pos = dotPos (b, prm, plot);
            const bool sel = b == selected;
            const float rad = sel ? 8.0f : 6.5f;
            const auto c = eqBandColour (b);
            if (sel)
            {
                g.setColour (c.withAlpha (0.3f));
                g.fillEllipse (pos.x - rad - 3, pos.y - rad - 3, (rad + 3) * 2, (rad + 3) * 2);
            }
            g.setColour (c);
            g.fillEllipse (pos.x - rad, pos.y - rad, rad * 2, rad * 2);
            g.setColour (col::bg);
            g.setFont (Fonts::make (sel ? 11.0f : 9.5f, 2));
            g.drawText (String (b + 1), Rectangle<float> (pos.x - rad, pos.y - rad, rad * 2, rad * 2), Justification::centred);
        }
        g.setColour (col::muted);
        g.setFont (Fonts::make (10.0f, 1));
        g.drawText (eq8::modeNames()[jlimit (0, 2, prm.mode)], plot.reduced (4.0f, 2.0f), Justification::topRight);
    }

    void mouseDown (const MouseEvent& e) override
    {
        dragging = false;
        const int h = hit (e.position);
        if (h < 0) return;
        selected = h;
        if (onSelect) onSelect (h);
        startQ = refs.read().sets[(size_t) editSet][(size_t) h].q;
        startY = e.position.y;
        for (auto* w : { "Freq", "Gain", "Q" })
            if (auto* prm = proc.apvts.getParameter (eq8::id (editSet, h, w)))
                prm->beginChangeGesture();
        dragging = true;
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (! dragging) return;
        const auto plot = plotArea();
        const auto prm = refs.read();
        if (e.mods.isAltDown())
        {
            setParamValue (proc.apvts, eq8::id (editSet, selected, "Q"),
                           jlimit (0.1f, 18.0f, startQ * std::pow (2.0f, (startY - e.position.y) / 60.0f)));
            return;
        }
        startY = e.position.y;
        startQ = prm.sets[(size_t) editSet][(size_t) selected].q;
        const float n = jlimit (0.0f, 1.0f, (e.position.x - plot.getX()) / plot.getWidth());
        setParamValue (proc.apvts, eq8::id (editSet, selected, "Freq"), jlimit (10.0f, 22000.0f, 20.0f * std::pow (1000.0f, n)));
        if (eq8::hasGain (prm.sets[(size_t) editSet][(size_t) selected].type) && std::abs (prm.scale) > 0.01f)
            setParamValue (proc.apvts, eq8::id (editSet, selected, "Gain"),
                           jlimit (-15.0f, 15.0f, jmap (e.position.y, plot.getY(), plot.getBottom(), 15.0f, -15.0f) / prm.scale));
    }

    void mouseUp (const MouseEvent&) override
    {
        if (dragging)
            for (auto* w : { "Freq", "Gain", "Q" })
                if (auto* prm = proc.apvts.getParameter (eq8::id (editSet, selected, w)))
                    prm->endChangeGesture();
        dragging = false;
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int h = hit (e.position);
        if (h < 0) return;
        const float q = proc.apvts.getRawParameterValue (eq8::id (editSet, h, "Q"))->load();
        setParamValue (proc.apvts, eq8::id (editSet, h, "Q"), jlimit (0.1f, 18.0f, q * std::pow (2.0f, w.deltaY * 2.0f)));
    }

private:
    Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (6.0f, 5.0f); }
    static float xOf (float f, Rectangle<float> plot) { return plot.getX() + plot.getWidth() * freqToNorm (f); }
    static float yOf (float db, Rectangle<float> plot) { return jmap (jlimit (-15.0f, 15.0f, db), 15.0f, -15.0f, plot.getY(), plot.getBottom()); }

    Point<float> dotPos (int b, const eq8::Params& prm, Rectangle<float> plot) const
    {
        const auto& band = prm.sets[(size_t) editSet][(size_t) b];
        const float y = eq8::hasGain (band.type) ? yOf (prm.bandGainDb (editSet, b), plot) : yOf (0.0f, plot);
        return { jlimit (plot.getX() + 7.0f, plot.getRight() - 7.0f, xOf (band.freq, plot)),
                 jlimit (plot.getY() + 7.0f, plot.getBottom() - 7.0f, y) };
    }

    int hit (Point<float> pt) const
    {
        const auto prm = refs.read();
        const auto plot = plotArea();
        int best = -1;
        float bestD = 12.0f;
        for (int b = 0; b < eq8::numBands; ++b)
        {
            if (! prm.sets[(size_t) editSet][(size_t) b].on) continue;
            const float d = dotPos (b, prm, plot).getDistanceFrom (pt);
            if (d < bestD) { bestD = d; best = b; }
        }
        return best;
    }

    static Path curve (const eq8::Params& prm, int set, Rectangle<float> plot, double sr)
    {
        Path p;
        for (int i = 0; i <= 220; ++i)
        {
            const float n = (float) i / 220.0f;
            const float y = yOf (bassdsp::gainToDb (eq8::curveMagnitude (prm, set, 20.0 * std::pow (1000.0, (double) n), sr)), plot);
            if (i == 0) p.startNewSubPath (plot.getX(), y); else p.lineTo (plot.getX() + n * plot.getWidth(), y);
        }
        return p;
    }
    static void stroke (Graphics& g, const Path& p, Colour c, float w)
    {
        g.setColour (c);
        g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    }

    BassRackProcessor& proc;
    Analyser& analyser;
    eq8::ParamRefs refs;
    Colour accent;
    bool dragging = false;
    float startQ = 0.71f, startY = 0.0f;
};

//==============================================================================
// Botones 1-8: clic = seleccionar banda, doble clic = encender/apagar
class BandChips : public Component
{
public:
    explicit BandChips (AudioProcessorValueTreeState& s) : state (s) {}

    int editSet = 0, selected = 0;
    std::function<void (int)> onSelect;

    void paint (Graphics& g) override
    {
        const float w = (float) getWidth() / (float) eq8::numBands;
        for (int b = 0; b < eq8::numBands; ++b)
        {
            auto cell = Rectangle<float> (w * (float) b, 0.0f, w, (float) getHeight()).reduced (2.0f, 0.0f);
            const bool on = state.getRawParameterValue (eq8::id (editSet, b, "On"))->load() > 0.5f;
            const bool sel = b == selected;
            const auto c = eqBandColour (b);
            g.setColour (on ? c.withAlpha (sel ? 0.35f : 0.18f) : col::track);
            g.fillRoundedRectangle (cell, 4.0f);
            if (sel)
            {
                g.setColour (on ? c : col::muted);
                g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.5f);
            }
            g.setColour (on ? (sel ? col::text : c) : col::muted.withAlpha (0.7f));
            g.setFont (Fonts::make (12.5f, 2));
            g.drawText (String (b + 1), cell, Justification::centred);
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        const int b = jlimit (0, eq8::numBands - 1, (int) (e.position.x / ((float) getWidth() / (float) eq8::numBands)));
        if (onSelect) onSelect (b);
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int b = jlimit (0, eq8::numBands - 1, (int) (e.position.x / ((float) getWidth() / (float) eq8::numBands)));
        const auto pid = eq8::id (editSet, b, "On");
        setParamValue (state, pid, state.getRawParameterValue (pid)->load() > 0.5f ? 0.0f : 1.0f);
    }

private:
    AudioProcessorValueTreeState& state;
};

//==============================================================================
class EqModule : public Component
{
public:
    EqModule (BassRackProcessor& p, Colour acc) : proc (p), accent (acc), graph (p, analyser, acc), chips (p.apvts)
    {
        auto& s = proc.apvts;
        addAndMakeVisible (graph);
        addAndMakeVisible (chips);
        graph.onSelect = [this] (int b) { select (b); };
        chips.onSelect = [this] (int b) { select (b); };

        // Menús (mismo estilo que los demás módulos)
        type.addItemList (eq8::typeNames(), 1);
        modeBox.addItemList (eq8::modeNames(), 1);
        aMode = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, "eqMode", modeBox);
        setupLabel (typeL, "TIPO", false);
        setupLabel (modeL, "MODO", false);
        setupLabel (editL, "EDIT", false);
        for (auto* c : std::initializer_list<Component*> { &type, &modeBox })
            addAndMakeVisible (c);
        for (int i = 0; i < 2; ++i)
        {
            editBtn[i].onClick = [this, i] { setParamValue (proc.apvts, "eqEdit", (float) i); };
            addAndMakeVisible (editBtn[i]);
        }

        // Interruptores
        bandOn.setButtonText ("Banda");
        adapt.setButtonText ("Adapt. Q");
        hq.setButtonText ("HQ x2");
        analyze.setButtonText ("Analyze");
        analyze.setToggleState (true, dontSendNotification);
        analyze.onClick = [this] { graph.analyze = analyze.getToggleState(); };
        for (auto* t : { &bandOn, &adapt, &hq, &analyze })
        {
            t->setColour (ToggleButton::tickColourId, accent);
            addAndMakeVisible (*t);
        }
        aAdapt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqAdaptQ", adapt);
        aHq = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqOversample", hq);
        bandOn.setTooltip ("Encender / apagar la banda seleccionada (o doble clic en su numero)");
        hq.setTooltip ("Oversampling x2");

        // Perillas
        setupKnob (freq, freqL, "Freq");
        setupKnob (gain, gainL, "Gain");
        setupKnob (q, qL, "Q");
        setupKnob (scale, scaleL, "Scale");
        setupKnob (outGain, outL, "Salida");
        aScale = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqScale", scale);
        aOut = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqGain", outGain);
        scale.setDoubleClickReturnValue (true, 100.0);
        outGain.setDoubleClickReturnValue (true, 0.0);

        select (0);
    }

    void tick()
    {
        if (! graph.analyze)
            Analyser::drain (proc.eqScopeFifo);
        else
            analyser.pull (proc.eqScopeFifo, proc.eqScopeData.data());

        const int mode = (int) proc.apvts.getRawParameterValue ("eqMode")->load();
        const int set = mode == eq8::stereo ? 0 : (int) proc.apvts.getRawParameterValue ("eqEdit")->load();
        if (set != editSet)
        {
            editSet = set;
            bind();
        }
        static const char* names[3][2] { { "A", "B" }, { "L", "R" }, { "M", "S" } };
        for (int i = 0; i < 2; ++i)
        {
            const bool lit = mode != eq8::stereo && i == set;
            editBtn[i].setButtonText (names[jlimit (0, 2, mode)][i]);
            editBtn[i].setEnabled (mode != eq8::stereo || i == 0);
            editBtn[i].setColour (TextButton::buttonColourId, lit ? accent : col::track);
            editBtn[i].setColour (TextButton::textColourOffId, lit ? col::bg : col::text);
            editBtn[i].setAlpha (mode != eq8::stereo ? 1.0f : 0.4f);
        }
        graph.editSet = chips.editSet = set;
        const bool g = eq8::hasGain ((int) proc.apvts.getRawParameterValue (eq8::id (editSet, selected, "Type"))->load());
        gain.setEnabled (g);
        gain.setAlpha (g ? 1.0f : 0.35f);
        gainL.setAlpha (g ? 1.0f : 0.35f);
        graph.repaint();
        chips.repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        graph.setBounds (r.removeFromTop (94));
        r.removeFromTop (6);
        chips.setBounds (r.removeFromTop (22));
        r.removeFromTop (6);

        // Fila de menús: Tipo (banda) | Modo | Edit
        auto menus = r.removeFromTop (40);
        auto cell = [&menus] (int w) { auto c = menus.removeFromLeft (w).reduced (3, 0); menus.removeFromLeft (4); return c; };
        auto t = cell (menus.getWidth() * 40 / 100);
        typeL.setBounds (t.removeFromTop (15));
        type.setBounds (t.removeFromTop (24));
        auto m = cell (menus.getWidth() * 55 / 100);
        modeL.setBounds (m.removeFromTop (15));
        modeBox.setBounds (m.removeFromTop (24));
        auto e = menus.reduced (3, 0);
        editL.setBounds (e.removeFromTop (15));
        e = e.removeFromTop (24);
        editBtn[0].setBounds (e.removeFromLeft (e.getWidth() / 2 - 2));
        e.removeFromLeft (4);
        editBtn[1].setBounds (e);
        r.removeFromTop (4);

        // Interruptores
        auto tg = r.removeFromTop (24);
        const int tw = tg.getWidth() / 4;
        for (auto* b : { &bandOn, &adapt, &hq, &analyze })
            b->setBounds (tg.removeFromLeft (tw).reduced (2, 0));
        r.removeFromTop (2);

        // Perillas: Freq / Gain / Q de la banda + Scale / Salida
        const int kw = r.getWidth() / 5;
        for (auto [k, l] : { std::pair<Slider*, Label*> { &freq, &freqL }, { &gain, &gainL }, { &q, &qL },
                             { &scale, &scaleL }, { &outGain, &outL } })
        {
            auto c = r.removeFromLeft (kw);
            l->setBounds (c.removeFromTop (14));
            k->setBounds (c.reduced (2, 0).withTrimmedBottom (2));
        }
    }

private:
    void setupLabel (Label& l, const String& text, bool centred)
    {
        l.setText (text, dontSendNotification);
        l.setFont (Fonts::make (centred ? 11.0f : 10.5f, 1));
        l.setColour (Label::textColourId, col::muted);
        l.setJustificationType (centred ? Justification::centred : Justification::centredLeft);
        l.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (l);
    }

    void setupKnob (Slider& k, Label& l, const String& text)
    {
        k.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
        k.setColour (Slider::rotarySliderFillColourId, accent);
        k.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        k.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        k.setMouseDragSensitivity (220);
        addAndMakeVisible (k);
        setupLabel (l, text.toUpperCase(), true);
    }

    void select (int b)
    {
        selected = b;
        graph.selected = chips.selected = b;
        bind();
        chips.repaint();
        graph.repaint();
    }

    void bind()
    {
        auto& s = proc.apvts;
        aType.reset(); aOn.reset(); aF.reset(); aG.reset(); aQ.reset();
        aType = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, eq8::id (editSet, selected, "Type"), type);
        aOn = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, eq8::id (editSet, selected, "On"), bandOn);
        aF = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Freq"), freq);
        aG = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Gain"), gain);
        aQ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Q"), q);
        freq.setDoubleClickReturnValue (true, eq8::bandDefault (selected).freq);
        gain.setDoubleClickReturnValue (true, 0.0);
        q.setDoubleClickReturnValue (true, 0.71);
        typeL.setText ("TIPO BANDA " + String (selected + 1), dontSendNotification);
        const auto c = eqBandColour (selected);
        for (auto* k : { &freq, &gain, &q })
            k->setColour (Slider::rotarySliderFillColourId, c);
        bandOn.setColour (ToggleButton::tickColourId, c);
        for (auto* k : { &freq, &gain, &q })
            k->repaint();
    }

    BassRackProcessor& proc;
    Colour accent;
    Analyser analyser;
    EqGraph graph;
    BandChips chips;
    int selected = 0, editSet = 0;
    ComboBox type, modeBox;
    TextButton editBtn[2];
    ToggleButton bandOn, adapt, hq, analyze;
    Slider freq, gain, q, scale, outGain;
    Label typeL, modeL, editL, freqL, gainL, qL, scaleL, outL;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> aMode, aType;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aAdapt, aHq, aOn;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> aScale, aOut, aF, aG, aQ;
};

} // namespace ui
