#pragma once

#include "Visuals.h"

// Panel de Reverb con el estilo del rack. Funciones del Reverb de Ableton repartidas en dos páginas:
//  PRINCIPAL: Decay, Size, Predelay, Dry/Wet, Stereo, Lo Cut, Hi Cut, Hi shelf freq, Hi shelf, Lo shelf
//  AVANZADO:  Reflect, Diffuse, Shape, Spin, Spin rate, Diffusion, Scale, Chorus, Chorus rate, Lo shelf freq
namespace ui
{
class ReverbDisplay : public Display
{
public:
    using Display::Display;
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        const float decay = prm ("rvbDecay"), pre = prm ("rvbPredelay") * 0.001f, size = prm ("rvbSize") / 100.0f;
        const bool freeze = prm ("rvbFreeze") > 0.5f;
        const float total = jmax (0.4f, pre + (freeze ? 3.0f : decay * 1.15f));
        auto xOf = [&] (float t) { return r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, t / total); };
        auto yOf = [&] (float db) { return jmap (jlimit (-60.0f, 6.0f, db), 6.0f, -60.0f, r.getY(), r.getBottom()); };

        g.setColour (col::grid);
        for (float db : { -12.0f, -24.0f, -36.0f, -48.0f })
            g.drawHorizontalLine ((int) yOf (db), r.getX(), r.getRight());

        // Reflexiones tempranas
        static const float erMs[8] { 3.1f, 5.3f, 7.9f, 11.3f, 15.7f, 19.9f, 25.1f, 31.7f };
        const float erScale = 0.4f + 1.6f * size, fall = 0.92f - 0.6f * prm ("rvbShape") / 100.0f;
        float gk = 1.0f;
        g.setColour (accent.withAlpha (0.9f));
        for (int k = 0; k < 8; ++k)
        {
            const float x = xOf (pre + erMs[k] * erScale * 0.001f);
            g.drawLine (x, r.getBottom(), x, yOf (prm ("rvbReflect") + bassdsp::gainToDb (gk) - 4.0f), 1.5f);
            gk *= fall;
        }

        // Cola difusa y caída de los agudos (shelf)
        const float start = pre + 0.01f;
        const float meanLen = 74.0f * (0.25f + 1.6f * size) * 0.001f;
        const float hfDecay = freeze ? 1.0e6f : 60.0f / (60.0f / decay + std::abs (prm ("rvbHsGain")) / meanLen);
        Path tail, hf;
        for (int i = 0; i <= 120; ++i)
        {
            const float t = start + (total - start) * (float) i / 120.0f;
            const float dt = t - start;
            const float db = prm ("rvbDiffuse") - 6.0f - (freeze ? 0.0f : 60.0f * dt / decay);
            const float dbh = prm ("rvbDiffuse") - 6.0f - 60.0f * dt / hfDecay;
            if (i == 0) { tail.startNewSubPath (xOf (t), yOf (db)); hf.startNewSubPath (xOf (t), yOf (dbh)); }
            else { tail.lineTo (xOf (t), yOf (db)); hf.lineTo (xOf (t), yOf (dbh)); }
        }
        strokeCurve (g, tail, r, accent, r.getBottom());
        if (! freeze)
        {
            const float dash[] { 3.0f, 3.0f };
            Path d;
            PathStrokeType (1.2f).createDashedStroke (d, hf, dash, 2);
            g.setColour (col::text.withAlpha (0.5f));
            g.fillPath (d);
        }
        label (g, r, freeze ? String ("FREEZE") : "Decay " + String (decay, 1) + " s  |  Pre " + String (roundToInt (prm ("rvbPredelay"))) + " ms",
               Justification::topRight, freeze ? accent : col::muted);
    }
};

//==============================================================================
class ReverbModule : public Component
{
public:
    ReverbModule (BassRackProcessor& p, Colour acc, std::atomic<float>* mbParam) : proc (p), accent (acc), mb (mbParam), display (p, acc)
    {
        auto& s = proc.apvts;
        addAndMakeVisible (display);
        density.addItemList (StringArray { "Baja (4)", "Media (8)", "Alta (16)" }, 1);
        aDensity = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, "rvbDensity", density);
        density.setTooltip ("Density: calidad de la cola contra consumo de CPU");
        addAndMakeVisible (density);

        for (auto [t, id, tip] : { std::tuple<ToggleButton*, const char*, const char*> { &freeze, "rvbFreeze", "Freeze: sostiene la cola casi sin fin" },
                                   { &flat, "rvbFlat", "Flat: con Freeze, salta los shelves de la cola" },
                                   { &cut, "rvbCut", "Cut: con Freeze, la entrada deja de sumarse" } })
        {
            t->setColour (ToggleButton::tickColourId, accent);
            t->setTooltip (tip);
            addAndMakeVisible (*t);
            toggleAtts.push_back (std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, id, *t));
        }
        freeze.setButtonText ("Freeze");
        flat.setButtonText ("Flat");
        cut.setButtonText ("Cut");

        for (int i = 0; i < 2; ++i)
        {
            tab[i].setButtonText (i == 0 ? "PRINCIPAL" : "AVANZADO");
            tab[i].onClick = [this, i] { page = i; updatePage(); };
            addAndMakeVisible (tab[i]);
        }

        const std::pair<const char*, const char*> pages[2][10] {
            { { "rvbDecay", "Decay" }, { "rvbSize", "Size" }, { "rvbPredelay", "Predelay" }, { "rvbMix", "Dry/Wet" }, { "rvbWidth", "Stereo" },
              { "rvbLoCut", "Lo Cut" }, { "rvbHiCut", "Hi Cut" }, { "rvbHsFreq", "Hi shelf Hz" }, { "rvbHsGain", "Hi shelf" }, { "rvbLsGain", "Lo shelf" } },
            { { "rvbReflect", "Reflect" }, { "rvbDiffuse", "Diffuse" }, { "rvbShape", "Shape" }, { "rvbSpin", "Spin" }, { "rvbSpinRate", "Spin rate" },
              { "rvbDiff", "Diffusion" }, { "rvbScale", "Scale" }, { "rvbChorus", "Chorus" }, { "rvbChorusRate", "Chorus rate" }, { "rvbLsFreq", "Lo shelf Hz" } } };
        for (int pg = 0; pg < 2; ++pg)
            for (int k = 0; k < 10; ++k)
            {
                auto& kn = knobs[(size_t) pg][(size_t) k];
                kn.s = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
                kn.s->setTextBoxStyle (Slider::TextBoxBelow, false, 72, 15);
                kn.s->setColour (Slider::rotarySliderFillColourId, accent);
                kn.s->setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
                kn.s->setMouseDragSensitivity (220);
                kn.l = std::make_unique<Label> ("", String (pages[pg][k].second).toUpperCase());
                kn.l->setFont (Fonts::make (10.0f, 1));
                kn.l->setColour (Label::textColourId, col::muted);
                kn.l->setJustificationType (Justification::centred);
                kn.l->setInterceptsMouseClicks (false, false);
                addChildComponent (*kn.s);
                addChildComponent (*kn.l);
                kn.a = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, pages[pg][k].first, *kn.s);
                auto* prmPtr = s.getParameter (pages[pg][k].first);
                kn.s->setDoubleClickReturnValue (true, prmPtr->convertFrom0to1 (prmPtr->getDefaultValue()));
            }
        updatePage();
    }

    void tick (bool paramsChanged)
    {
        if (paramsChanged)
            display.repaint();
        const bool m = mb != nullptr && mb->load() > 0.5f;
        if (m != lastMb) { lastMb = m; resized(); }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        display.setVisible (! lastMb); // con MB activo la barra de bandas ocupa su lugar
        if (! lastMb)
        {
            display.setBounds (r.removeFromTop (58));
            r.removeFromTop (6);
        }
        auto row = r.removeFromTop (24);
        density.setBounds (row.removeFromLeft (row.getWidth() * 30 / 100).reduced (2, 0));
        const int rw = row.getWidth();
        freeze.setBounds (row.removeFromLeft (rw * 40 / 100).reduced (2, 0));
        flat.setBounds (row.removeFromLeft (rw * 30 / 100).reduced (2, 0));
        cut.setBounds (row.reduced (2, 0));
        r.removeFromTop (6);
        auto tabs = r.removeFromTop (20);
        tab[0].setBounds (tabs.removeFromLeft (tabs.getWidth() / 2).reduced (2, 0));
        tab[1].setBounds (tabs.reduced (2, 0));
        r.removeFromTop (4);

        const int cw = r.getWidth() / 5, ch = r.getHeight() / 2;
        for (int pg = 0; pg < 2; ++pg)
            for (int k = 0; k < 10; ++k)
            {
                Rectangle<int> cell (r.getX() + (k % 5) * cw, r.getY() + (k / 5) * ch, cw, ch);
                knobs[(size_t) pg][(size_t) k].l->setBounds (cell.removeFromTop (13));
                knobs[(size_t) pg][(size_t) k].s->setBounds (cell.reduced (1, 0).withTrimmedBottom (2));
            }
    }

private:
    void updatePage()
    {
        for (int pg = 0; pg < 2; ++pg)
            for (auto& kn : knobs[(size_t) pg])
            {
                kn.s->setVisible (pg == page);
                kn.l->setVisible (pg == page);
            }
        for (int i = 0; i < 2; ++i)
        {
            tab[i].setColour (TextButton::buttonColourId, i == page ? accent.withAlpha (0.85f) : col::track);
            tab[i].setColour (TextButton::textColourOffId, i == page ? col::bg : col::muted);
        }
    }

    struct Knob { std::unique_ptr<Slider> s; std::unique_ptr<Label> l; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> a; };

    BassRackProcessor& proc;
    Colour accent;
    std::atomic<float>* mb;
    bool lastMb = false;
    int page = 0;
    ReverbDisplay display;
    ComboBox density;
    ToggleButton freeze, flat, cut;
    TextButton tab[2];
    std::array<std::array<Knob, 10>, 2> knobs;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> aDensity;
    std::vector<std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment>> toggleAtts;
};

} // namespace ui
