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
        const int info = selected >= 0 ? selected : hover;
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
        g.drawText ("ARRASTRA: FREQ / GANANCIA   |   ALT + ARRASTRA O RUEDA: Q   |   DOBLE CLIC: ON / OFF",
                    plot.reduced (8.0f, 4.0f), Justification::topRight);
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int h = hit (e.position);
        if (h != hover) { hover = h; repaint(); }
    }
    void mouseExit (const MouseEvent&) override { hover = -1; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        selected = hit (e.position);
        if (selected < 0) { repaint(); return; }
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
    int selected = -1, hover = -1;
    bool dragging = false;
    float startQ = 0.71f, startY = 0.0f;
};

//==============================================================================
class EqBandStrip : public Component
{
public:
    EqBandStrip (AudioProcessorValueTreeState& s, int band) : state (s), b (band), colour (eqBandColour (band))
    {
        onBtn.setColour (ToggleButton::tickColourId, colour);
        addAndMakeVisible (onBtn);
        type.addItemList (eq8::typeNames(), 1);
        addAndMakeVisible (type);
        for (auto* k : { &freq, &gain, &q })
        {
            k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            k->setTextBoxStyle (Slider::TextBoxBelow, false, 72, 15);
            k->setColour (Slider::rotarySliderFillColourId, colour);
            k->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            k->setMouseDragSensitivity (220);
            addAndMakeVisible (*k);
        }
        for (auto* l : { &fl, &gl, &ql })
        {
            l->setFont (Fonts::make (10.0f, 1));
            l->setColour (Label::textColourId, col::muted);
            l->setJustificationType (Justification::centred);
            addAndMakeVisible (*l);
        }
        fl.setText ("FREQ", dontSendNotification);
        gl.setText ("GAIN", dontSendNotification);
        ql.setText ("Q", dontSendNotification);
        bind (0);
    }

    void bind (int set)
    {
        if (set == boundSet) return;
        boundSet = set;
        aOn.reset(); aType.reset(); aF.reset(); aG.reset(); aQ.reset();
        aOn = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (state, eq8::id (set, b, "On"), onBtn);
        aType = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (state, eq8::id (set, b, "Type"), type);
        aF = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, eq8::id (set, b, "Freq"), freq);
        aG = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, eq8::id (set, b, "Gain"), gain);
        aQ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, eq8::id (set, b, "Q"), q);
        freq.setDoubleClickReturnValue (true, eq8::bandDefault (b).freq);
        gain.setDoubleClickReturnValue (true, 0.0);
        q.setDoubleClickReturnValue (true, 0.71);
    }

    void refresh()
    {
        const bool on = onBtn.getToggleState();
        const bool g = eq8::hasGain (type.getSelectedItemIndex());
        for (auto* c : std::initializer_list<Component*> { &type, &freq, &q, &fl, &ql })
            c->setAlpha (on ? 1.0f : 0.4f);
        gain.setEnabled (g);
        gain.setAlpha (on && g ? 1.0f : 0.25f);
        gl.setAlpha (on && g ? 1.0f : 0.25f);
        if (on != lastOn) { lastOn = on; repaint(); }
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::panelHi);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colour.withAlpha (lastOn ? 0.9f : 0.25f));
        g.fillRoundedRectangle (r.removeFromTop (3.0f).reduced (8.0f, 0.0f), 1.5f);
        g.setColour (lastOn ? colour : col::muted);
        g.setFont (Fonts::make (18.0f, 2));
        g.drawText (String (b + 1), 10, 8, 24, 22, Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        auto top = r.removeFromTop (26);
        top.removeFromLeft (26);
        onBtn.setBounds (top.removeFromLeft (40));
        r.removeFromTop (4);
        type.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        auto fr = r.removeFromTop (r.getHeight() / 2);
        fl.setBounds (fr.removeFromTop (13));
        freq.setBounds (fr.withSizeKeepingCentre (jmin (fr.getWidth(), 90), fr.getHeight()));
        auto left = r.removeFromLeft (r.getWidth() / 2);
        gl.setBounds (left.removeFromTop (13));
        gain.setBounds (left);
        ql.setBounds (r.removeFromTop (13));
        q.setBounds (r);
    }

private:
    AudioProcessorValueTreeState& state;
    int b, boundSet = -1;
    bool lastOn = true;
    Colour colour;
    ToggleButton onBtn;
    ComboBox type;
    Slider freq, gain, q;
    Label fl, gl, ql;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aOn;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> aType;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> aF, aG, aQ;
};

//==============================================================================
class EqEightView : public Component
{
public:
    explicit EqEightView (BassRackProcessor& p) : proc (p), graph (p, analyser)
    {
        auto& s = proc.apvts;
        addAndMakeVisible (graph);
        modeBox.addItemList (eq8::modeNames(), 1);
        aMode = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, "eqMode", modeBox);
        for (int i = 0; i < 2; ++i)
        {
            auto& btn = editBtn[i];
            btn.setClickingTogglesState (false);
            btn.onClick = [this, i] { setParamValue (proc.apvts, "eqEdit", (float) i); };
            addAndMakeVisible (btn);
        }
        adaptQ.setButtonText ("Adaptive Q");
        adaptQ.setColour (ToggleButton::tickColourId, Colour (0xff60a5fa));
        aAdapt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqAdaptQ", adaptQ);
        oversample.setButtonText ("Oversampling x2");
        oversample.setColour (ToggleButton::tickColourId, Colour (0xff60a5fa));
        aOs = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqOversample", oversample);
        analyze.setButtonText ("Analyze");
        analyze.setToggleState (true, dontSendNotification);
        analyze.setColour (ToggleButton::tickColourId, Colour (0xff60a5fa));
        analyze.onClick = [this] { graph.analyze = analyze.getToggleState(); };
        power.setComponentID ("power");
        power.setColour (ToggleButton::tickColourId, Colour (0xff60a5fa));
        aPower = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, "eqOn", power);

        for (auto* sl : { &scale, &gain })
        {
            sl->setSliderStyle (Slider::LinearBar);
            sl->setTextBoxStyle (Slider::TextBoxLeft, false, 112, 26);
            sl->setColour (Slider::trackColourId, Colour (0xff60a5fa).withAlpha (0.55f));
            sl->setColour (Slider::backgroundColourId, col::track.brighter (0.35f));
            sl->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            addAndMakeVisible (*sl);
        }
        aScale = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqScale", scale);
        aGain = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, "eqGain", gain);
        scale.setDoubleClickReturnValue (true, 100.0);
        gain.setDoubleClickReturnValue (true, 0.0);
        for (auto* l : { &modeL, &scaleL, &gainL })
        {
            l->setFont (Fonts::make (10.0f, 1));
            l->setColour (Label::textColourId, col::muted);
            addAndMakeVisible (*l);
        }
        modeL.setText ("MODO", dontSendNotification);
        scaleL.setText ("SCALE", dontSendNotification);
        gainL.setText ("GAIN", dontSendNotification);
        closeBtn.onClick = [this] { setVisible (false); };
        for (auto* c : std::initializer_list<Component*> { &modeBox, &adaptQ, &oversample, &analyze, &power, &closeBtn })
            addAndMakeVisible (c);
        for (int b = 0; b < eq8::numBands; ++b)
        {
            strips[(size_t) b] = std::make_unique<EqBandStrip> (s, b);
            addAndMakeVisible (*strips[(size_t) b]);
        }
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
            editBtn[i].setVisible (mode != eq8::stereo);
            editBtn[i].setButtonText (names[mode][i]);
            editBtn[i].setColour (TextButton::buttonColourId, i == set ? Colour (0xff60a5fa) : col::track);
            editBtn[i].setColour (TextButton::textColourOffId, i == set ? col::bg : col::text);
        }
        graph.editSet = set;
        for (auto& st : strips)
        {
            st->bind (set);
            st->refresh();
        }
        graph.repaint();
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
        g.drawText ("EQ EIGHT", 54, 12, 200, 26, Justification::centredLeft);
        g.setColour (col::muted);
        g.setFont (Fonts::make (11.0f));
        g.drawText ("8 bandas  /  estilo EQ Eight de Ableton", 54, 36, 240, 14, Justification::centredLeft);
        if (editBtn[0].isVisible())
        {
            g.setFont (Fonts::make (10.0f, 1));
            g.drawText ("EDIT", editBtn[0].getX(), 10, 80, 12, Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);
        auto header = r.removeFromTop (48);
        power.setBounds (header.getX() - 2, header.getY() + 4, 34, 34);
        header.removeFromLeft (300);
        closeBtn.setBounds (header.removeFromRight (90).withSizeKeepingCentre (90, 30));
        header.removeFromRight (16);
        auto colWithLabel = [&header] (int w, Label& l, Component& c)
        {
            auto a = header.removeFromLeft (w);
            l.setBounds (a.removeFromTop (14));
            c.setBounds (a.removeFromTop (26));
            header.removeFromLeft (12);
        };
        colWithLabel (110, modeL, modeBox);
        auto edit = header.removeFromLeft (80);
        edit.removeFromTop (14);
        editBtn[0].setBounds (edit.removeFromLeft (38).removeFromTop (26));
        edit.removeFromLeft (4);
        editBtn[1].setBounds (edit.removeFromLeft (38).removeFromTop (26));
        header.removeFromLeft (12);
        colWithLabel (112, scaleL, scale);
        colWithLabel (112, gainL, gain);
        auto toggles = header;
        toggles.removeFromTop (14);
        adaptQ.setBounds (toggles.removeFromLeft (122).removeFromTop (26));
        oversample.setBounds (toggles.removeFromLeft (150).removeFromTop (26));
        analyze.setBounds (toggles.removeFromLeft (110).removeFromTop (26));

        r.removeFromTop (8);
        graph.setBounds (r.removeFromTop (330));
        r.removeFromTop (10);
        const int gap = 8;
        const int w = (r.getWidth() - gap * (eq8::numBands - 1)) / eq8::numBands;
        for (int b = 0; b < eq8::numBands; ++b)
        {
            strips[(size_t) b]->setBounds (r.removeFromLeft (b == eq8::numBands - 1 ? r.getWidth() : w));
            r.removeFromLeft (gap);
        }
    }

private:
    BassRackProcessor& proc;
    Analyser analyser;
    EqGraph graph;
    ComboBox modeBox;
    TextButton editBtn[2];
    ToggleButton adaptQ, oversample, analyze, power;
    Slider scale, gain;
    Label modeL, scaleL, gainL;
    TextButton closeBtn { "CERRAR" };
    std::array<std::unique_ptr<EqBandStrip>, eq8::numBands> strips;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> aMode;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aAdapt, aOs, aPower;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> aScale, aGain;
};

} // namespace ui
