#pragma once

#include "Visuals.h"

// Ventana compacta del EQ de 8 bandas, con la misma distribución que el EQ Eight de Ableton:
// izquierda Freq / Gain / Q de la banda seleccionada, centro el gráfico con los puntos,
// abajo las 8 casillas (tipo de filtro + encendido), derecha Mode / Edit / Adapt. Q / Scale / Gain.
namespace ui
{
const Colour eqAccent (0xffff8a3d), eqDot (0xfffacc15), eqGraphBg (0xff1c2027);

inline void setParamValue (AudioProcessorValueTreeState& s, const String& pid, float value)
{
    if (auto* p = s.getParameter (pid))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

// Icono de la forma del filtro, calculado con la respuesta real
inline Path filterIconPath (int type, Rectangle<float> r)
{
    const auto d = eq8::design (type, 1000.0f, eq8::hasGain (type) ? 14.0f : 0.0f, type == eq8::notch ? 1.5f : 1.0f, false, 48000.0);
    Path p;
    for (int i = 0; i <= 40; ++i)
    {
        const float n = (float) i / 40.0f;
        float db = bassdsp::gainToDb (eq8::magnitude (d, 40.0 * std::pow (500.0, (double) n), 48000.0));
        if (! eq8::hasGain (type)) db += 7.0f; // cortes y notch: línea base arriba, caída hacia abajo
        const float y = jmap (jlimit (-16.0f, 16.0f, db), 16.0f, -16.0f, r.getY(), r.getBottom());
        if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + n * r.getWidth(), y);
    }
    return p;
}

//==============================================================================
class EqGraph : public Component
{
public:
    EqGraph (BassRackProcessor& p, Analyser& a) : proc (p), analyser (a), refs (p.apvts) {}

    bool analyze = false;
    int editSet = 0, selected = 0;
    std::function<void (int)> onSelect;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (eqGraphBg);
        g.fillRoundedRectangle (r, 4.0f);
        const auto plot = plotArea();
        const double sr = jmax (44100.0, proc.getSampleRateForDisplay());
        const auto prm = refs.read();

        g.setColour (Colour (0xff272c35));
        for (float f : { 20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f, 90.0f, 200.0f, 300.0f, 400.0f, 500.0f, 600.0f,
                         700.0f, 800.0f, 900.0f, 2000.0f, 3000.0f, 4000.0f, 5000.0f, 6000.0f, 7000.0f, 8000.0f, 9000.0f })
            g.drawVerticalLine ((int) xOf (f, plot), plot.getY(), plot.getBottom());
        g.setColour (Colour (0xff363c47));
        for (float f : { 100.0f, 1000.0f, 10000.0f })
            g.drawVerticalLine ((int) xOf (f, plot), plot.getY(), plot.getBottom());
        for (int db : { -12, -6, 0, 6, 12 })
            g.drawHorizontalLine ((int) yOf ((float) db, plot), plot.getX(), plot.getRight());

        g.setFont (Fonts::make (12.0f, 1));
        g.setColour (col::muted);
        g.drawText ("12", (int) plot.getX() + 6, (int) yOf (12.0f, plot) + 2, 30, 14, Justification::topLeft);
        for (auto [f, t] : { std::pair<float, const char*> { 100.0f, "100" }, { 1000.0f, "1K" }, { 10000.0f, "10K" } })
            g.drawText (t, (int) xOf (f, plot) + 4, (int) plot.getBottom() - 16, 40, 14, Justification::centredLeft);

        if (analyze)
            analyser.draw (g, plot, sr, Colour (0xff60a5fa), Colour (0xff60a5fa), 0.0f, -90.0f, 0.18f, 0.25f);

        if (prm.mode != eq8::stereo)
            strokeTotal (g, prm, 1 - editSet, plot, sr, col::muted.withAlpha (0.6f), 1.4f);
        strokeTotal (g, prm, editSet, plot, sr, eqAccent, 2.2f);

        // Puntos: solo las bandas encendidas, como en Ableton
        for (int b = 0; b < eq8::numBands; ++b)
        {
            if (! prm.sets[(size_t) editSet][(size_t) b].on) continue;
            const auto pos = dotPos (b, prm, plot);
            const float rad = 10.0f;
            auto circ = Rectangle<float> (pos.x - rad, pos.y - rad, rad * 2, rad * 2);
            const bool sel = b == selected;
            g.setColour (sel ? eqDot : eqGraphBg.withAlpha (0.85f));
            g.fillEllipse (circ);
            g.setColour (eqDot);
            g.drawEllipse (circ.reduced (1.0f), 2.0f);
            g.setColour (sel ? eqGraphBg : eqDot);
            g.setFont (Fonts::make (13.0f, 2));
            g.drawText (String (b + 1), circ, Justification::centred);
        }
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
            if (auto* p = proc.apvts.getParameter (eq8::id (editSet, h, w)))
                p->beginChangeGesture();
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
                if (auto* p = proc.apvts.getParameter (eq8::id (editSet, selected, w)))
                    p->endChangeGesture();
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
    Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (0.0f, 6.0f); }
    static float xOf (float f, Rectangle<float> plot) { return plot.getX() + plot.getWidth() * freqToNorm (f); }
    static float yOf (float db, Rectangle<float> plot) { return jmap (jlimit (-15.0f, 15.0f, db), 15.0f, -15.0f, plot.getY(), plot.getBottom()); }

    Point<float> dotPos (int b, const eq8::Params& prm, Rectangle<float> plot) const
    {
        const auto& band = prm.sets[(size_t) editSet][(size_t) b];
        const float y = eq8::hasGain (band.type) ? yOf (prm.bandGainDb (editSet, b), plot) : yOf (0.0f, plot);
        return { jlimit (plot.getX() + 10.0f, plot.getRight() - 10.0f, xOf (band.freq, plot)),
                 jlimit (plot.getY() + 10.0f, plot.getBottom() - 10.0f, y) };
    }

    int hit (Point<float> p) const
    {
        const auto prm = refs.read();
        const auto plot = plotArea();
        int best = -1;
        float bestD = 14.0f;
        for (int b = 0; b < eq8::numBands; ++b)
        {
            if (! prm.sets[(size_t) editSet][(size_t) b].on) continue;
            const float d = dotPos (b, prm, plot).getDistanceFrom (p);
            if (d < bestD) { bestD = d; best = b; }
        }
        return best;
    }

    void strokeTotal (Graphics& g, const eq8::Params& prm, int set, Rectangle<float> plot, double sr, Colour c, float width)
    {
        Path p;
        for (int i = 0; i <= 300; ++i)
        {
            const float n = (float) i / 300.0f;
            const float y = yOf (bassdsp::gainToDb (eq8::curveMagnitude (prm, set, 20.0 * std::pow (1000.0, (double) n), sr)), plot);
            if (i == 0) p.startNewSubPath (plot.getX(), y); else p.lineTo (plot.getX() + n * plot.getWidth(), y);
        }
        g.setColour (c);
        g.strokePath (p, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
    }

    BassRackProcessor& proc;
    Analyser& analyser;
    eq8::ParamRefs refs;
    bool dragging = false;
    float startQ = 0.71f, startY = 0.0f;
};

//==============================================================================
// Casilla de una banda: menú del tipo de filtro (con icono) + cuadrito de encendido + número
class BandCell : public Component
{
public:
    BandCell (AudioProcessorValueTreeState& s, int band) : state (s), b (band) {}

    int editSet = 0;
    bool selected = false;
    std::function<void (int)> onSelect;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (selected ? col::track.brighter (0.2f) : col::track);
        g.fillRoundedRectangle (r, 4.0f);
        if (selected)
        {
            g.setColour (eqDot.withAlpha (0.6f));
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        }

        auto menu = menuArea();
        g.setColour (col::screen);
        g.fillRoundedRectangle (menu, 3.0f);
        auto icon = menu.withTrimmedRight (20.0f).reduced (8.0f, 3.0f);
        g.setColour (col::text);
        g.strokePath (filterIconPath (type(), icon), PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        Path tri;
        const float ax = menu.getRight() - 11.0f, ay = menu.getCentreY();
        tri.addTriangle (ax - 4.0f, ay - 2.5f, ax + 4.0f, ay - 2.5f, ax, ay + 3.0f);
        g.setColour (col::muted);
        g.fillPath (tri);

        auto box = onArea();
        const bool on = val ("On") > 0.5f;
        g.setColour (on ? eqAccent : col::screen);
        g.fillRoundedRectangle (box, 2.0f);
        g.setColour (on ? eqAccent.brighter (0.3f) : col::muted);
        g.drawRoundedRectangle (box, 2.0f, 1.0f);
        g.setColour (col::text);
        g.setFont (Fonts::make (15.0f, 2));
        g.drawText (String (b + 1), Rectangle<float> (box.getRight() + 7.0f, box.getY() - 3.0f, 24.0f, box.getHeight() + 6.0f), Justification::centredLeft);
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (onSelect) onSelect (b);
        if (menuArea().contains (e.position))
        {
            PopupMenu m;
            for (int t = 0; t < eq8::typeNames().size(); ++t)
            {
                auto icon = std::make_unique<DrawablePath>();
                icon->setPath (filterIconPath (t, { 0, 0, 34, 18 }));
                icon->setFill (FillType());
                icon->setStrokeFill (FillType (col::text));
                icon->setStrokeType (PathStrokeType (1.6f));
                PopupMenu::Item item (eq8::typeNames()[t]);
                item.itemID = t + 1;
                item.image = std::move (icon);
                item.isTicked = t == type();
                m.addItem (std::move (item));
            }
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r)
            {
                if (r > 0) { setParamValue (state, eq8::id (editSet, b, "Type"), (float) (r - 1)); repaint(); }
            });
        }
        else if (onArea().expanded (6.0f).contains (e.position))
        {
            setParamValue (state, eq8::id (editSet, b, "On"), val ("On") > 0.5f ? 0.0f : 1.0f);
            repaint();
        }
    }

private:
    Rectangle<float> menuArea() const { return getLocalBounds().toFloat().reduced (5.0f, 5.0f).removeFromTop (26.0f); }
    Rectangle<float> onArea() const
    {
        auto r = getLocalBounds().toFloat().reduced (5.0f, 5.0f);
        r.removeFromTop (30.0f);
        return { r.getCentreX() - 18.0f, r.getCentreY() - 8.0f, 16.0f, 16.0f };
    }
    float val (const char* w) const { return state.getRawParameterValue (eq8::id (editSet, b, w))->load(); }
    int type() const { return (int) val ("Type"); }

    AudioProcessorValueTreeState& state;
    int b;
};

//==============================================================================
// Botón plano de una palabra (Edit A/B, Adapt. Q On/Off, ANA, HQ)
class FlatButton : public Component
{
public:
    std::function<String()> text;
    std::function<bool()> lit;
    std::function<void()> onClick;
    Colour litColour { eqDot };

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const bool on = lit && lit();
        g.setColour (on ? litColour : col::track);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (! isEnabled() ? col::muted.withAlpha (0.5f) : (on ? col::bg : col::text));
        g.setFont (Fonts::make (14.0f, 2));
        g.drawText (text ? text() : String(), r, Justification::centred);
    }
    void mouseDown (const MouseEvent&) override { if (isEnabled() && onClick) onClick(); }
};

//==============================================================================
class EqEightView : public Component
{
public:
    static constexpr int winW = 1000, winH = 420;

    explicit EqEightView (BassRackProcessor& p) : proc (p), graph (p, analyser)
    {
        auto& s = proc.apvts;
        addAndMakeVisible (graph);
        graph.onSelect = [this] (int b) { select (b); };
        for (int b = 0; b < eq8::numBands; ++b)
        {
            cells[(size_t) b] = std::make_unique<BandCell> (s, b);
            cells[(size_t) b]->onSelect = [this] (int i) { select (i); };
            addAndMakeVisible (*cells[(size_t) b]);
        }

        // Izquierda: Freq / Gain / Q de la banda seleccionada
        for (auto* k : { &freq, &gain, &q })
        {
            k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            k->setTextBoxStyle (Slider::TextBoxBelow, false, 90, 18);
            k->setColour (Slider::rotarySliderFillColourId, eqAccent);
            k->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            k->setMouseDragSensitivity (240);
            addAndMakeVisible (*k);
        }

        // Derecha
        modeBox.addItemList (eq8::modeNames(), 1);
        aMode = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, "eqMode", modeBox);
        addAndMakeVisible (modeBox);
        edit.text = [this]
        {
            static const char* names[3][2] { { "A", "B" }, { "L", "R" }, { "M", "S" } };
            return String (names[jlimit (0, 2, mode())][editSet]);
        };
        edit.onClick = [this] { setParamValue (proc.apvts, "eqEdit", editSet == 0 ? 1.0f : 0.0f); };
        adapt.text = [this] { return String (on ("eqAdaptQ") ? "On" : "Off"); };
        adapt.lit = [this] { return on ("eqAdaptQ"); };
        adapt.onClick = [this] { setParamValue (proc.apvts, "eqAdaptQ", on ("eqAdaptQ") ? 0.0f : 1.0f); };
        addAndMakeVisible (edit);
        addAndMakeVisible (adapt);

        for (auto* sl : { &scale, &outGain })
        {
            sl->setSliderStyle (Slider::LinearBar);
            sl->setTextBoxStyle (Slider::TextBoxLeft, false, 90, 24);
            sl->setColour (Slider::trackColourId, eqAccent.withAlpha (0.8f));
            addAndMakeVisible (*sl);
        }
        aScale = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqScale", scale);
        aOut = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqGain", outGain);
        scale.setDoubleClickReturnValue (true, 100.0);
        outGain.setDoubleClickReturnValue (true, 0.0);

        // Arriba a la derecha: analizador y oversampling (HQ)
        anaBtn.text = [] { return String ("ANA"); };
        anaBtn.lit = [this] { return graph.analyze; };
        anaBtn.litColour = Colour (0xff60a5fa);
        anaBtn.onClick = [this] { graph.analyze = ! graph.analyze; anaBtn.repaint(); };
        hqBtn.text = [] { return String ("HQ"); };
        hqBtn.lit = [this] { return on ("eqOversample"); };
        hqBtn.litColour = Colour (0xff60a5fa);
        hqBtn.onClick = [this] { setParamValue (proc.apvts, "eqOversample", on ("eqOversample") ? 0.0f : 1.0f); };
        addAndMakeVisible (anaBtn);
        addAndMakeVisible (hqBtn);

        power.setComponentID ("power");
        power.setColour (ToggleButton::tickColourId, eqDot);
        aPower = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqOn", power);
        addAndMakeVisible (power);
        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);

        select (0);
    }

    void tick()
    {
        if (! isVisible())
        {
            Analyser::drain (proc.eqScopeFifo);
            return;
        }
        analyser.pull (proc.eqScopeFifo, proc.eqScopeData.data());
        const int set = mode() == eq8::stereo ? 0 : (int) proc.apvts.getRawParameterValue ("eqEdit")->load();
        if (set != editSet)
        {
            editSet = set;
            bind();
        }
        edit.setEnabled (mode() != eq8::stereo);
        graph.editSet = set;
        for (auto& c : cells) { c->editSet = set; c->repaint(); }
        const bool g = eq8::hasGain ((int) proc.apvts.getRawParameterValue (eq8::id (editSet, selected, "Type"))->load());
        gain.setEnabled (g);
        gain.setAlpha (g ? 1.0f : 0.35f);
        graph.repaint();
        for (auto* c : std::initializer_list<Component*> { &edit, &adapt, &anaBtn, &hqBtn })
            c->repaint();
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (! window.contains (e.getPosition()))
            setVisible (false); // clic fuera de la ventana = cerrar
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colours::black.withAlpha (0.55f));
        auto w = window.toFloat();
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (w.translated (0, 6).expanded (2), 10.0f);
        g.setColour (col::panelHi);
        g.fillRoundedRectangle (w, 8.0f);
        g.setColour (Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (w.reduced (0.5f), 8.0f, 1.0f);

        auto title = w.removeFromTop (38.0f);
        g.setColour (col::text);
        g.setFont (Fonts::make (19.0f, 2));
        g.drawText ("EQ Eight", title.withTrimmedLeft (50.0f), Justification::centredLeft);

        g.setColour (col::screen.withAlpha (0.7f));
        g.fillRoundedRectangle (leftCol.toFloat(), 5.0f);
        g.fillRoundedRectangle (rightCol.toFloat(), 5.0f);

        g.setColour (col::text);
        g.setFont (Fonts::make (15.0f, 2));
        for (auto& [lbl, area] : labels)
            g.drawText (lbl, area, Justification::centred);
        for (auto& [lbl, area] : rightLabels)
            g.drawText (lbl, area, Justification::centredLeft);
    }

    void resized() override
    {
        window = getLocalBounds().withSizeKeepingCentre (winW, winH);
        auto r = window.reduced (10, 0);
        auto title = r.removeFromTop (38);
        power.setBounds (title.getX() + 2, title.getY() + 5, 28, 28);
        closeBtn.setBounds (title.removeFromRight (34).withSizeKeepingCentre (30, 26));
        title.removeFromRight (8);
        hqBtn.setBounds (title.removeFromRight (44).withSizeKeepingCentre (42, 24));
        title.removeFromRight (6);
        anaBtn.setBounds (title.removeFromRight (44).withSizeKeepingCentre (42, 24));
        r.removeFromBottom (10);

        leftCol = r.removeFromLeft (106);
        r.removeFromLeft (8);
        rightCol = r.removeFromRight (118);
        r.removeFromRight (8);
        auto cellsArea = r.removeFromBottom (62);
        r.removeFromBottom (8);
        graph.setBounds (r);

        const float cw = (float) cellsArea.getWidth() / (float) eq8::numBands;
        for (int b = 0; b < eq8::numBands; ++b)
            cells[(size_t) b]->setBounds (cellsArea.getX() + roundToInt (cw * (float) b), cellsArea.getY(), roundToInt (cw) - 4, cellsArea.getHeight());

        labels.clear();
        auto lc = leftCol.reduced (4, 6);
        const int kh = lc.getHeight() / 3;
        for (auto [k, name] : { std::pair<Slider*, const char*> { &freq, "Freq" }, { &gain, "Gain" }, { &q, "Q" } })
        {
            auto cell = lc.removeFromTop (kh);
            labels.push_back ({ name, cell.removeFromTop (20) });
            k->setBounds (cell);
        }

        rightLabels.clear();
        auto rc = rightCol.reduced (8, 6);
        auto row = [&rc, this] (const char* lbl, Component& c)
        {
            rightLabels.push_back ({ lbl, rc.removeFromTop (22) });
            c.setBounds (rc.removeFromTop (26));
            rc.removeFromTop (8);
        };
        row ("Mode", modeBox);
        row ("Edit", edit);
        row ("Adapt. Q", adapt);
        row ("Scale", scale);
        row ("Gain", outGain);
    }

private:
    int mode() const { return (int) proc.apvts.getRawParameterValue ("eqMode")->load(); }
    bool on (const char* pid) const { return proc.apvts.getRawParameterValue (pid)->load() > 0.5f; }

    void select (int b)
    {
        selected = b;
        graph.selected = b;
        for (int i = 0; i < eq8::numBands; ++i)
        {
            cells[(size_t) i]->selected = i == b;
            cells[(size_t) i]->repaint();
        }
        bind();
    }

    void bind()
    {
        auto& s = proc.apvts;
        aF.reset(); aG.reset(); aQ.reset();
        aF = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Freq"), freq);
        aG = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Gain"), gain);
        aQ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Q"), q);
        freq.setDoubleClickReturnValue (true, eq8::bandDefault (selected).freq);
        gain.setDoubleClickReturnValue (true, 0.0);
        q.setDoubleClickReturnValue (true, 0.71);
    }

    BassRackProcessor& proc;
    Analyser analyser;
    EqGraph graph;
    std::array<std::unique_ptr<BandCell>, eq8::numBands> cells;
    int selected = 0, editSet = 0;
    Rectangle<int> window, leftCol, rightCol;
    std::vector<std::pair<String, Rectangle<int>>> labels, rightLabels;
    Slider freq, gain, q, scale, outGain;
    ComboBox modeBox;
    FlatButton edit, adapt, anaBtn, hqBtn;
    ToggleButton power;
    TextButton closeBtn { "X" };
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> aMode;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aPower;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> aScale, aOut, aF, aG, aQ;
};

} // namespace ui
