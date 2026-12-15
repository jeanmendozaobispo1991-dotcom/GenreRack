#pragma once

#include "Visuals.h"

// Vista expandida del EQ de 8 bandas, con el flujo de trabajo del EQ Eight de Ableton:
// puntos arrastrables (frecuencia / ganancia), Alt + arrastrar o rueda = Q,
// doble clic = encender/apagar banda, analizador detrás de la curva y modos Stereo / L-R / M-S.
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
    EqGraph (BassRackProcessor& p, Analyser& a) : proc (p), analyser (a), refs (p.apvts) {}

    bool analyze = true;
    int editSet = 0;
    int selected = 0;
    std::function<void (int)> onSelect;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::screen);
        g.fillRoundedRectangle (r, 8.0f);
        const auto plot = plotArea();
        const double sr = jmax (44100.0, proc.getSampleRateForDisplay());
        const auto prm = refs.read();

        // Rejilla
        g.setColour (col::grid);
        for (float f : { 20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f, 90.0f, 100.0f, 200.0f, 300.0f, 400.0f, 500.0f, 600.0f,
                         700.0f, 800.0f, 900.0f, 1000.0f, 2000.0f, 3000.0f, 4000.0f, 5000.0f, 6000.0f, 7000.0f, 8000.0f,
                         9000.0f, 10000.0f, 20000.0f })
        {
            const bool major = f == 100.0f || f == 1000.0f || f == 10000.0f;
            g.setColour (major ? col::grid.brighter (0.25f) : col::grid);
            g.drawVerticalLine ((int) xOf (f, plot), plot.getY(), plot.getBottom());
        }
        g.setFont (Fonts::make (10.0f, 1));
        for (int db = -15; db <= 15; db += 3)
        {
            const float y = yOf ((float) db, plot);
            g.setColour (db == 0 ? col::muted.withAlpha (0.6f) : col::grid);
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            if (db % 6 == 0)
            {
                g.setColour (col::muted);
                g.drawText ((db > 0 ? "+" : "") + String (db), Rectangle<float> (r.getX() + 2.0f, y - 6.0f, 30.0f, 12.0f), Justification::centredRight);
            }
        }
        drawFreqLabels (g, plot, plot.getBottom() + 4.0f);

        if (analyze)
            analyser.draw (g, plot, sr, Colour (0xff38bdf8), Colour (0xffa78bfa), 0.0f, -90.0f, 0.16f, 0.3f);

        const bool two = prm.mode != eq8::stereo;
        // Curva del otro canal (L/R o M/S) en gris
        if (two)
            strokeTotal (g, prm, 1 - editSet, plot, sr, col::muted.withAlpha (0.7f), false);

        // Curva de cada banda
        for (int b = 0; b < eq8::numBands; ++b)
        {
            const auto& band = prm.sets[(size_t) editSet][(size_t) b];
            if (! band.on) continue;
            const auto d = eq8::design (band.type, band.freq, prm.bandGainDb (editSet, b), band.q, prm.adaptQ, sr);
            Path p;
            for (int i = 0; i <= 240; ++i)
            {
                const float n = (float) i / 240.0f;
                const float y = yOf (bassdsp::gainToDb (eq8::magnitude (d, 20.0 * std::pow (1000.0, (double) n), sr)), plot);
                if (i == 0) p.startNewSubPath (plot.getX(), y); else p.lineTo (plot.getX() + n * plot.getWidth(), y);
            }
            Path f (p);
            f.lineTo (plot.getRight(), yOf (0.0f, plot));
            f.lineTo (plot.getX(), yOf (0.0f, plot));
            f.closeSubPath();
            const auto c = eqBandColour (b);
            g.setColour (c.withAlpha (b == selected || b == hover ? 0.22f : 0.09f));
            g.fillPath (f);
            g.setColour (c.withAlpha (0.45f));
            g.strokePath (p, PathStrokeType (1.0f));
        }

        // Curva total
        strokeTotal (g, prm, editSet, plot, sr, col::text, true);

        // Puntos
        for (int b = 0; b < eq8::numBands; ++b)
        {
            const auto& band = prm.sets[(size_t) editSet][(size_t) b];
            const auto pos = dotPos (b, prm, plot);
            const auto c = eqBandColour (b);
            const float rad = (b == selected || b == hover) ? 11.0f : 9.0f;
            if (band.on)
            {
                g.setColour (c.withAlpha (0.25f));
                g.fillEllipse (pos.x - rad - 3, pos.y - rad - 3, (rad + 3) * 2, (rad + 3) * 2);
                g.setColour (c);
                g.fillEllipse (pos.x - rad, pos.y - rad, rad * 2, rad * 2);
                g.setColour (col::bg);
            }
            else
            {
                g.setColour (col::screen);
                g.fillEllipse (pos.x - rad, pos.y - rad, rad * 2, rad * 2);
                g.setColour (col::muted);
                g.drawEllipse (pos.x - rad, pos.y - rad, rad * 2, rad * 2, 1.5f);
            }
            g.setFont (Fonts::make (11.5f, 2));
            g.drawText (String (b + 1), Rectangle<float> (pos.x - rad, pos.y - rad, rad * 2, rad * 2), Justification::centred);
        }

        // Info de la banda activa
        const int info = hover >= 0 ? hover : selected;
        if (info >= 0)
        {
            const auto& band = prm.sets[(size_t) editSet][(size_t) info];
            String t = String (info + 1) + "  " + eq8::typeNames()[band.type] + "   " + hzText (band.freq);
            if (eq8::hasGain (band.type)) t << "   " << String (prm.bandGainDb (editSet, info), 1) << " dB";
            t << "   Q " << String (band.q, 2);
            g.setColour (eqBandColour (info));
            g.setFont (Fonts::make (13.0f, 2));
            g.drawText (t, plot.reduced (8.0f, 4.0f), Justification::topLeft);
        }
        g.setColour (col::muted.withAlpha (0.8f));
        g.setFont (Fonts::make (10.5f, 1));
        g.drawText ("ALT + ARRASTRAR = Q   |   DOBLE CLIC = ON / OFF", plot.reduced (8.0f, 4.0f), Justification::topRight);
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int h = hit (e.position);
        if (h != hover) { hover = h; repaint(); }
    }
    void mouseExit (const MouseEvent&) override { hover = -1; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        const int h = hit (e.position);
        dragging = false;
        if (h < 0) return;
        selected = h;
        if (onSelect) onSelect (h);
        const auto prm = refs.read();
        const auto& band = prm.sets[(size_t) editSet][(size_t) selected];
        startQ = band.q;
        startY = e.position.y;
        for (auto* w : { "Freq", "Gain", "Q" })
            if (auto* p = proc.apvts.getParameter (eq8::id (editSet, selected, w)))
                p->beginChangeGesture();
        dragging = true;
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (! dragging || selected < 0) return;
        const auto plot = plotArea();
        const auto prm = refs.read();
        const int type = prm.sets[(size_t) editSet][(size_t) selected].type;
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
        if (eq8::hasGain (type))
        {
            const float scale = prm.scale;
            const float shown = jmap (e.position.y, plot.getY(), plot.getBottom(), 18.0f, -18.0f);
            if (std::abs (scale) > 0.01f)
                setParamValue (proc.apvts, eq8::id (editSet, selected, "Gain"), jlimit (-15.0f, 15.0f, shown / scale));
        }
    }

    void mouseUp (const MouseEvent&) override
    {
        if (dragging && selected >= 0)
            for (auto* w : { "Freq", "Gain", "Q" })
                if (auto* p = proc.apvts.getParameter (eq8::id (editSet, selected, w)))
                    p->endChangeGesture();
        dragging = false;
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int h = hit (e.position);
        if (h < 0) return;
        const auto pid = eq8::id (editSet, h, "On");
        setParamValue (proc.apvts, pid, proc.apvts.getRawParameterValue (pid)->load() > 0.5f ? 0.0f : 1.0f);
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int h = hit (e.position);
        if (h < 0) return;
        const float q = proc.apvts.getRawParameterValue (eq8::id (editSet, h, "Q"))->load();
        setParamValue (proc.apvts, eq8::id (editSet, h, "Q"), jlimit (0.1f, 18.0f, q * std::pow (2.0f, w.deltaY * 2.0f)));
    }

private:
    Rectangle<float> plotArea() const { return getLocalBounds().toFloat().withTrimmedLeft (36.0f).withTrimmedRight (14.0f).withTrimmedTop (10.0f).withTrimmedBottom (20.0f); }
    static float xOf (float f, Rectangle<float> plot) { return plot.getX() + plot.getWidth() * freqToNorm (f); }
    static float yOf (float db, Rectangle<float> plot) { return jmap (jlimit (-18.0f, 18.0f, db), 18.0f, -18.0f, plot.getY(), plot.getBottom()); }
    static String hzText (float f) { return f >= 1000.0f ? String (f / 1000.0f, 2) + " kHz" : String (roundToInt (f)) + " Hz"; }

    Point<float> dotPos (int b, const eq8::Params& prm, Rectangle<float> plot) const
    {
        const auto& band = prm.sets[(size_t) editSet][(size_t) b];
        const float y = eq8::hasGain (band.type) ? yOf (prm.bandGainDb (editSet, b), plot) : yOf (0.0f, plot);
        return { jlimit (plot.getX(), plot.getRight(), xOf (band.freq, plot)), y };
    }

    int hit (Point<float> p) const
    {
        const auto prm = refs.read();
        const auto plot = plotArea();
        int best = -1;
        float bestD = 14.0f;
        for (int b = 0; b < eq8::numBands; ++b)
        {
            const float d = dotPos (b, prm, plot).getDistanceFrom (p);
            if (d < bestD) { bestD = d; best = b; }
        }
        return best;
    }

    void strokeTotal (Graphics& g, const eq8::Params& prm, int set, Rectangle<float> plot, double sr, Colour c, bool glow)
    {
        Path p;
        for (int i = 0; i <= 300; ++i)
        {
            const float n = (float) i / 300.0f;
            const float y = yOf (bassdsp::gainToDb (eq8::curveMagnitude (prm, set, 20.0 * std::pow (1000.0, (double) n), sr)), plot);
            if (i == 0) p.startNewSubPath (plot.getX(), y); else p.lineTo (plot.getX() + n * plot.getWidth(), y);
        }
        if (glow)
        {
            g.setColour (c.withAlpha (0.18f));
            g.strokePath (p, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (p, PathStrokeType (glow ? 2.2f : 1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    BassRackProcessor& proc;
    Analyser& analyser;
    eq8::ParamRefs refs;
    int hover = -1;
    bool dragging = false;
    float startQ = 0.71f, startY = 0.0f;
};

//==============================================================================
// Icono de la forma de cada filtro, calculado con la respuesta real
inline void drawFilterIcon (Graphics& g, Rectangle<float> r, int type, Colour c)
{
    const auto d = eq8::design (type, 1000.0f, eq8::hasGain (type) ? 9.0f : 0.0f, type == eq8::notch ? 2.0f : 1.2f, false, 48000.0);
    Path p;
    for (int i = 0; i <= 40; ++i)
    {
        const float n = (float) i / 40.0f;
        const float db = jlimit (-18.0f, 12.0f, bassdsp::gainToDb (eq8::magnitude (d, 40.0 * std::pow (500.0, (double) n), 48000.0)));
        const float y = jmap (db, 12.0f, -18.0f, r.getY(), r.getBottom());
        if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + n * r.getWidth(), y);
    }
    g.setColour (c);
    g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
// Fila de 8 bandas: arriba el interruptor con el icono del filtro, abajo el número para seleccionarla
class BandRow : public Component
{
public:
    BandRow (AudioProcessorValueTreeState& s) : state (s) {}

    int editSet = 0, selected = 0;
    std::function<void (int)> onSelect;

    void paint (Graphics& g) override
    {
        const float w = (float) getWidth() / (float) eq8::numBands;
        for (int b = 0; b < eq8::numBands; ++b)
        {
            auto cell = Rectangle<float> (w * (float) b, 0.0f, w, (float) getHeight()).reduced (3.0f, 0.0f);
            const bool on = val (b, "On") > 0.5f;
            const int type = (int) val (b, "Type");
            const auto c = eqBandColour (b);
            auto top = cell.removeFromTop (cell.getHeight() * 0.58f);
            g.setColour (on ? c.withAlpha (0.22f) : col::track);
            g.fillRoundedRectangle (top, 5.0f);
            if (on)
            {
                g.setColour (c.withAlpha (0.7f));
                g.drawRoundedRectangle (top.reduced (0.5f), 5.0f, 1.0f);
            }
            drawFilterIcon (g, top.reduced (8.0f, 7.0f), type, on ? c : col::muted);
            cell.removeFromTop (4.0f);
            const bool sel = b == selected;
            g.setColour (sel ? c : col::panelHi.brighter (0.1f));
            g.fillRoundedRectangle (cell, 5.0f);
            g.setColour (sel ? col::bg : (on ? col::text : col::muted));
            g.setFont (Fonts::make (14.0f, 2));
            g.drawText (String (b + 1), cell, Justification::centred);
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        const float w = (float) getWidth() / (float) eq8::numBands;
        const int b = jlimit (0, eq8::numBands - 1, (int) (e.position.x / w));
        if (e.position.y < (float) getHeight() * 0.58f)
            setParamValue (state, eq8::id (editSet, b, "On"), val (b, "On") > 0.5f ? 0.0f : 1.0f);
        if (onSelect) onSelect (b);
    }

private:
    float val (int b, const char* w) const { return state.getRawParameterValue (eq8::id (editSet, b, w))->load(); }
    AudioProcessorValueTreeState& state;
};

//==============================================================================
class EqEightView : public Component
{
public:
    explicit EqEightView (BassRackProcessor& p) : proc (p), graph (p, analyser), bands (p.apvts)
    {
        auto& s = proc.apvts;
        addAndMakeVisible (graph);
        addAndMakeVisible (bands);
        graph.onSelect = [this] (int b) { select (b); };
        bands.onSelect = [this] (int b) { select (b); };

        modeBox.addItemList (eq8::modeNames(), 1);
        aMode = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, "eqMode", modeBox);
        for (int i = 0; i < 2; ++i)
        {
            editBtn[i].onClick = [this, i] { setParamValue (proc.apvts, "eqEdit", (float) i); };
            addAndMakeVisible (editBtn[i]);
        }
        const Colour blue (0xff60a5fa);
        adaptQ.setButtonText ("Adaptive Q");
        oversample.setButtonText ("Oversampling");
        analyze.setButtonText ("Analyze");
        analyze.setToggleState (true, dontSendNotification);
        analyze.onClick = [this] { graph.analyze = analyze.getToggleState(); };
        for (auto* t : { &adaptQ, &oversample, &analyze, &power })
            t->setColour (ToggleButton::tickColourId, blue);
        aAdapt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqAdaptQ", adaptQ);
        aOs = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqOversample", oversample);
        power.setComponentID ("power");
        aPower = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqOn", power);

        for (auto* sl : { &scale, &gain })
        {
            sl->setSliderStyle (Slider::LinearBar);
            sl->setTextBoxStyle (Slider::TextBoxLeft, false, 110, 24);
            sl->setColour (Slider::trackColourId, blue.withAlpha (0.55f));
            addAndMakeVisible (*sl);
        }
        aScale = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqScale", scale);
        aGain = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqGain", gain);
        scale.setDoubleClickReturnValue (true, 100.0);
        gain.setDoubleClickReturnValue (true, 0.0);

        // Controles de UNA banda: la seleccionada
        type.addItemList (eq8::typeNames(), 1);
        addAndMakeVisible (type);
        for (auto* k : { &freq, &bGain, &q })
        {
            k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            k->setTextBoxStyle (Slider::TextBoxBelow, false, 80, 17);
            k->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            k->setMouseDragSensitivity (240);
            addAndMakeVisible (*k);
        }
        for (auto* l : { &modeL, &scaleL, &gainL, &freqL, &bGainL, &qL, &typeL })
        {
            l->setFont (Fonts::make (10.5f, 1));
            l->setColour (Label::textColourId, col::muted);
            addAndMakeVisible (*l);
        }
        for (auto* l : { &freqL, &bGainL, &qL })
            l->setJustificationType (Justification::centred);
        modeL.setText ("MODO", dontSendNotification);
        scaleL.setText ("SCALE", dontSendNotification);
        gainL.setText ("GAIN", dontSendNotification);
        freqL.setText ("FREQ", dontSendNotification);
        bGainL.setText ("GAIN", dontSendNotification);
        qL.setText ("Q", dontSendNotification);
        closeBtn.onClick = [this] { setVisible (false); };
        for (auto* c : std::initializer_list<Component*> { &modeBox, &adaptQ, &oversample, &analyze, &power, &closeBtn })
            addAndMakeVisible (c);
        bind();
    }

    void tick()
    {
        if (! isVisible())
        {
            Analyser::drain (proc.eqScopeFifo);
            return;
        }
        analyser.pull (proc.eqScopeFifo, proc.eqScopeData.data());
        const int mode = (int) proc.apvts.getRawParameterValue ("eqMode")->load();
        const int set = mode == eq8::stereo ? 0 : (int) proc.apvts.getRawParameterValue ("eqEdit")->load();
        static const char* names[3][2] { { "A", "B" }, { "L", "R" }, { "M", "S" } };
        for (int i = 0; i < 2; ++i)
        {
            editBtn[i].setEnabled (mode != eq8::stereo);
            editBtn[i].setAlpha (mode != eq8::stereo ? 1.0f : 0.35f);
            editBtn[i].setButtonText (names[mode][i]);
            editBtn[i].setColour (TextButton::buttonColourId, i == set && mode != eq8::stereo ? Colour (0xff60a5fa) : col::track);
            editBtn[i].setColour (TextButton::textColourOffId, i == set && mode != eq8::stereo ? col::bg : col::text);
        }
        if (set != editSet)
        {
            editSet = set;
            bind();
        }
        graph.editSet = bands.editSet = set;
        const bool g = eq8::hasGain (type.getSelectedItemIndex());
        bGain.setEnabled (g);
        bGain.setAlpha (g ? 1.0f : 0.3f);
        bGainL.setAlpha (g ? 1.0f : 0.3f);
        graph.repaint();
        bands.repaint();
        repaint (selArea);
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0, 4), 12.0f);
        g.setGradientFill (ColourGradient (col::panelHi, 0, 0, col::panel, 0, r.getHeight(), false));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (Colour (0xff60a5fa).withAlpha (0.4f));
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
        g.setColour (col::text);
        g.setFont (Fonts::make (22.0f, 2));
        g.drawText ("EQ EIGHT", 56, 14, 200, 26, Justification::centredLeft);

        // Panel lateral y panel de la banda seleccionada
        for (auto a : { sideArea, selArea })
        {
            g.setColour (col::screen.withAlpha (0.6f));
            g.fillRoundedRectangle (a.toFloat(), 8.0f);
        }
        const auto c = eqBandColour (selected);
        g.setColour (c);
        g.setFont (Fonts::make (15.0f, 2));
        g.drawText ("BANDA " + String (selected + 1), selArea.getX() + 14, selArea.getY() + 10, 120, 20, Justification::centredLeft);
        g.setFont (Fonts::make (10.5f, 1));
        g.setColour (col::muted);
        g.drawText ("EDIT", editLabel, Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        auto header = r.removeFromTop (40);
        power.setBounds (header.getX() - 4, header.getY() + 2, 34, 34);
        closeBtn.setBounds (header.removeFromRight (100).withSizeKeepingCentre (100, 30));
        r.removeFromTop (8);

        // Columna izquierda: modo y globales (como en Ableton)
        sideArea = r.removeFromLeft (190);
        auto side = sideArea.reduced (12, 12);
        auto put = [&side] (Label& l, Component& c, int h)
        {
            l.setBounds (side.removeFromTop (14));
            c.setBounds (side.removeFromTop (h));
            side.removeFromTop (12);
        };
        put (modeL, modeBox, 26);
        editLabel = side.removeFromTop (14);
        auto e = side.removeFromTop (26);
        editBtn[0].setBounds (e.removeFromLeft (e.getWidth() / 2 - 3));
        e.removeFromLeft (6);
        editBtn[1].setBounds (e);
        side.removeFromTop (16);
        adaptQ.setBounds (side.removeFromTop (26));
        side.removeFromTop (12);
        put (scaleL, scale, 24);
        put (gainL, gain, 24);
        oversample.setBounds (side.removeFromTop (26));
        side.removeFromTop (8);
        analyze.setBounds (side.removeFromTop (26));

        r.removeFromLeft (12);
        // Abajo: fila de bandas + controles de la banda seleccionada
        auto bottom = r.removeFromBottom (150);
        r.removeFromBottom (12);
        graph.setBounds (r);

        selArea = bottom.removeFromRight (380);
        bottom.removeFromRight (12);
        bands.setBounds (bottom);

        auto sel = selArea.reduced (14, 10);
        sel.removeFromTop (24);
        auto typeRow = sel.removeFromLeft (120);
        typeL.setBounds (typeRow.removeFromTop (14));
        type.setBounds (typeRow.removeFromTop (26));
        sel.removeFromLeft (8);
        const int kw = sel.getWidth() / 3;
        for (auto [k, l] : { std::pair<Slider*, Label*> { &freq, &freqL }, { &bGain, &bGainL }, { &q, &qL } })
        {
            auto cell = sel.removeFromLeft (kw);
            l->setBounds (cell.removeFromTop (14));
            k->setBounds (cell);
        }
    }

private:
    void select (int b)
    {
        selected = b;
        graph.selected = bands.selected = b;
        bind();
        repaint();
    }

    void bind()
    {
        auto& s = proc.apvts;
        aType.reset(); aF.reset(); aG.reset(); aQ.reset();
        aType = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, eq8::id (editSet, selected, "Type"), type);
        aF = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Freq"), freq);
        aG = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Gain"), bGain);
        aQ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, eq8::id (editSet, selected, "Q"), q);
        freq.setDoubleClickReturnValue (true, eq8::bandDefault (selected).freq);
        bGain.setDoubleClickReturnValue (true, 0.0);
        q.setDoubleClickReturnValue (true, 0.71);
        const auto c = eqBandColour (selected);
        for (auto* k : { &freq, &bGain, &q })
            k->setColour (Slider::rotarySliderFillColourId, c);
        typeL.setText ("TIPO", dontSendNotification);
    }

    BassRackProcessor& proc;
    Analyser analyser;
    EqGraph graph;
    BandRow bands;
    int selected = 0, editSet = 0;
    Rectangle<int> sideArea, selArea, editLabel;
    ComboBox modeBox, type;
    TextButton editBtn[2];
    ToggleButton adaptQ, oversample, analyze, power;
    Slider scale, gain, freq, bGain, q;
    Label modeL, scaleL, gainL, freqL, bGainL, qL, typeL;
    TextButton closeBtn { "CERRAR" };
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> aMode, aType;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aAdapt, aOs, aPower;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> aScale, aGain, aF, aG, aQ;
};

} // namespace ui
