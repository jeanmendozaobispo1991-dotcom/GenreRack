#pragma once

#include "PluginProcessor.h"
#include "BinaryData.h"
#include <complex>

// Gráficos en vivo de BassRack: cada módulo muestra la curva real que aplica el DSP.
namespace ui
{
using namespace juce;

namespace col
{
const Colour bg (0xff0a0a0e), panel (0xff14141a), panelHi (0xff1b1b23), screen (0xff0d0d12),
    text (0xffece8de), muted (0xff8a8a96), track (0xff272730), grid (0xff1f1f28), red (0xffef4444);
}

//==============================================================================
struct Fonts
{
    Typeface::Ptr regular, semibold, bold;

    static Fonts& get()
    {
        static Fonts f;
        return f;
    }

    static Font make (float size, int weight = 0)
    {
        auto& f = get();
        auto tf = weight >= 2 ? f.bold : (weight == 1 ? f.semibold : f.regular);
        return Font (FontOptions (tf).withHeight (size));
    }

private:
    Fonts()
    {
        regular = Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchRegular_ttf, BinaryData::ChakraPetchRegular_ttfSize);
        semibold = Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchSemiBold_ttf, BinaryData::ChakraPetchSemiBold_ttfSize);
        bold = Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchBold_ttf, BinaryData::ChakraPetchBold_ttfSize);
    }
};

inline float freqToNorm (float f, float lo = 20.0f, float hi = 20000.0f)
{
    return std::log (jlimit (lo, hi, f) / lo) / std::log (hi / lo);
}

//==============================================================================
class Display : public Component
{
public:
    Display (BassRackProcessor& p, Colour a) : proc (p), accent (a) { setInterceptsMouseClicks (false, false); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::screen);
        g.fillRoundedRectangle (r, 6.0f);
        auto inner = r.reduced (6.0f, 5.0f);
        drawContent (g, inner);
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    }

    virtual void drawContent (Graphics&, Rectangle<float>) = 0;

    // true si el gráfico se mueve solo (medidores, LFO...) y hay que redibujarlo en cada cuadro;
    // los demás solo se redibujan cuando cambia un parámetro
    virtual bool isLive() const { return false; }

protected:
    float prm (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    void drawFreqGrid (Graphics& g, Rectangle<float> r, float lo = 20.0f, float hi = 20000.0f)
    {
        g.setColour (col::grid);
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
            if (f > lo && f < hi)
            {
                const float x = r.getX() + r.getWidth() * freqToNorm (f, lo, hi);
                g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            }
    }

    // Traza una curva con relleno degradado hacia "baseY"
    void strokeCurve (Graphics& g, const Path& p, Rectangle<float> r, Colour c, float baseY, bool fill = true)
    {
        if (fill)
        {
            Path f (p);
            f.lineTo (r.getRight(), baseY);
            f.lineTo (r.getX(), baseY);
            f.closeSubPath();
            g.setGradientFill (ColourGradient (c.withAlpha (0.35f), r.getX(), r.getY(), c.withAlpha (0.02f), r.getX(), r.getBottom(), false));
            g.fillPath (f);
        }
        g.setColour (c.withAlpha (0.25f));
        g.strokePath (p, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (c);
        g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    void label (Graphics& g, Rectangle<float> r, const String& t, Justification j = Justification::topRight, Colour c = col::muted)
    {
        g.setColour (c);
        g.setFont (Fonts::make (10.5f, 1));
        g.drawText (t, r.reduced (2.0f, 0.0f), j);
    }

    BassRackProcessor& proc;
    Colour accent;
};

//==============================================================================
// 1. Cruce sub / mids
class CrossoverDisplay : public Display
{
public:
    using Display::Display;
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        drawFreqGrid (g, r);
        const bool on = prm ("splitOn") > 0.5f;
        const float fc = prm ("splitFreq");
        auto yOf = [r] (float db) { return jmap (jlimit (-36.0f, 6.0f, db), 6.0f, -36.0f, r.getY(), r.getBottom()); };
        Path lo, hi;
        for (int i = 0; i <= 120; ++i)
        {
            const float n = (float) i / 120.0f;
            const float f = 20.0f * std::pow (1000.0f, n);
            const float x = r.getX() + n * r.getWidth();
            const float q = std::pow (f / fc, 4.0f);
            const float l = on ? 1.0f / (1.0f + q) : 0.0f;
            const float h = on ? q / (1.0f + q) : 1.0f;
            const float yl = yOf (bassdsp::gainToDb (l)), yh = yOf (bassdsp::gainToDb (h));
            if (i == 0) { lo.startNewSubPath (x, yl); hi.startNewSubPath (x, yh); }
            else { lo.lineTo (x, yl); hi.lineTo (x, yh); }
        }
        strokeCurve (g, hi, r, col::muted, r.getBottom());
        if (on)
            strokeCurve (g, lo, r, accent, r.getBottom());
        label (g, r, on ? String (roundToInt (fc)) + " Hz" : "banda completa");
        if (on)
        {
            label (g, r, "SUB", Justification::bottomLeft, accent);
            label (g, r, "MIDS", Justification::bottomRight);
        }
    }
};

//==============================================================================
// 2. Curva de transferencia de la distorsión
class DriveDisplay : public Display
{
public:
    using Display::Display;
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        const int type = (int) prm ("drvType");
        const float amt = prm ("drvAmount"), b = prm ("drvBias") / 100.0f * 0.8f, mix = prm ("drvMix") / 100.0f;
        const float pre = bassdsp::dbToGain (amt), lv = bassdsp::crushLevels (amt);
        auto sq = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight() * 1.9f), r.getHeight());
        g.setColour (col::grid);
        g.drawHorizontalLine ((int) sq.getCentreY(), sq.getX(), sq.getRight());
        g.drawVerticalLine ((int) sq.getCentreX(), sq.getY(), sq.getBottom());
        g.drawLine (sq.getX(), sq.getBottom(), sq.getRight(), sq.getY(), 1.0f);
        Path p;
        for (int i = 0; i <= 200; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / 200.0f;
            const float y = x + mix * (bassdsp::driveShape (type, x * pre, b, lv) - x);
            const float px = sq.getX() + (x + 1.0f) * 0.5f * sq.getWidth();
            const float py = jmap (jlimit (-1.2f, 1.2f, y), 1.2f, -1.2f, sq.getY(), sq.getBottom());
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        strokeCurve (g, p, r, accent, r.getBottom(), false);
        label (g, r, "+" + String (amt, 1) + " dB");
    }
};

//==============================================================================
// 3. Respuesta de los formantes (vocal actual, también cuando la mueve el LFO)
class FormantDisplay : public Display
{
public:
    using Display::Display;
    bool isLive() const override { return prm ("fmtOn") > 0.5f && prm ("lfoOn") > 0.5f && prm ("lfoFormant") > 0.0f; }
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        auto plot = r.withTrimmedBottom (14.0f);
        drawFreqGrid (g, plot, 100.0f, 5000.0f);
        const bool lfoMod = prm ("lfoOn") > 0.5f && prm ("lfoFormant") > 0.0f && prm ("fmtOn") > 0.5f;
        const float vowel = jlimit (0.0f, 4.0f, lfoMod ? proc.vowelDisp.load() : prm ("fmtVowel"));
        const float res = prm ("fmtRes") / 100.0f, mix = prm ("fmtMix") / 100.0f;
        const float q = 3.0f + res * 17.0f, makeup = 1.5f + res * 2.5f;
        const float shift = std::pow (2.0f, prm ("fmtShift") / 12.0f);
        const auto& fr = bassdsp::vowelFreqs();
        const auto& gd = bassdsp::vowelGains();
        const int i0 = (int) vowel, i1 = jmin (4, i0 + 1);
        const float t = vowel - (float) i0;
        float f0[3], gk[3];
        for (int k = 0; k < 3; ++k)
        {
            f0[k] = (fr[i0][k] + t * (fr[i1][k] - fr[i0][k])) * shift;
            gk[k] = bassdsp::dbToGain (gd[i0][k] + t * (gd[i1][k] - gd[i0][k]));
        }
        Path p;
        for (int i = 0; i <= 150; ++i)
        {
            const float n = (float) i / 150.0f;
            const float f = 100.0f * std::pow (50.0f, n);
            float wet = 0;
            for (int k = 0; k < 3; ++k)
            {
                const float d = f / f0[k] - f0[k] / f;
                wet += gk[k] / std::sqrt (1.0f + q * q * d * d);
            }
            const float mag = (1.0f - mix) + mix * wet * makeup;
            const float y = jmap (jlimit (-30.0f, 14.0f, bassdsp::gainToDb (mag)), 14.0f, -30.0f, plot.getY(), plot.getBottom());
            const float x = plot.getX() + n * plot.getWidth();
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        strokeCurve (g, p, plot, accent, plot.getBottom());

        // Fila de vocales
        static const char* letters[] { "A", "E", "I", "O", "U" };
        auto row = r.removeFromBottom (13.0f);
        const float w = row.getWidth() / 5.0f;
        for (int k = 0; k < 5; ++k)
        {
            const float closeness = jlimit (0.0f, 1.0f, 1.0f - std::abs (vowel - (float) k));
            g.setColour (col::muted.interpolatedWith (accent, closeness));
            g.setFont (Fonts::make (11.0f, closeness > 0.5f ? 2 : 1));
            g.drawText (letters[k], row.withX (row.getX() + w * (float) k).withWidth (w), Justification::centred);
        }
    }
};

//==============================================================================
// 4. Ganancia por banda del OTT (en vivo)
class OttDisplay : public Display
{
public:
    using Display::Display;
    bool isLive() const override { return prm ("ottOn") > 0.5f || std::abs (smooth[0]) + std::abs (smooth[1]) + std::abs (smooth[2]) > 0.05f; }
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        static const char* names[] { "LOW", "MID", "HIGH" };
        const float colW = r.getWidth() / 3.0f;
        for (int b = 0; b < 3; ++b)
        {
            const float target = proc.ottGr[(size_t) b].load();
            smooth[b] += 0.35f * (target - smooth[b]);
            auto c = Rectangle<float> (r.getX() + colW * (float) b, r.getY(), colW, r.getHeight()).reduced (8.0f, 0.0f);
            auto bar = c.withTrimmedBottom (13.0f).withSizeKeepingCentre (jmin (26.0f, c.getWidth()), c.getHeight() - 13.0f);
            g.setColour (col::track);
            g.fillRoundedRectangle (bar, 3.0f);
            const float mid = bar.getCentreY();
            const float y = jmap (jlimit (-24.0f, 24.0f, smooth[b]), 24.0f, -24.0f, bar.getY(), bar.getBottom());
            auto fill = Rectangle<float>::leftTopRightBottom (bar.getX(), jmin (y, mid), bar.getRight(), jmax (y, mid));
            g.setColour (smooth[b] >= 0 ? accent : col::red);
            g.fillRoundedRectangle (fill, 2.0f);
            g.setColour (col::muted.withAlpha (0.6f));
            g.drawHorizontalLine ((int) mid, bar.getX() - 4, bar.getRight() + 4);
            g.setColour (col::text);
            g.setFont (Fonts::make (10.0f, 1));
            g.drawText (String (smooth[b], 1), c.withTrimmedBottom (13.0f).withY (y < mid ? y - 13.0f : y), Justification::centredTop);
            g.setColour (col::muted);
            g.drawText (names[b], c.removeFromBottom (12.0f), Justification::centred);
        }
    }

private:
    float smooth[3] {};
};

//==============================================================================
// 5. Retardo de grupo del dispersor (cuánto "se estira" cada frecuencia)
class DisperserDisplay : public Display
{
public:
    using Display::Display;
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        drawFreqGrid (g, r);
        const float sr = (float) jmax (22050.0, proc.getSampleRateForDisplay());
        const int stages = (int) prm ("dspAmount");
        const float fc = jlimit (20.0f, 0.45f * sr, prm ("dspFreq")), q = prm ("dspPinch");
        const float w0 = 2.0f * bassdsp::kPi * fc / sr, alpha = std::sin (w0) / (2.0f * q), a0 = 1.0f + alpha;
        const float b0 = (1.0f - alpha) / a0, b1 = -2.0f * std::cos (w0) / a0;
        auto phase = [&] (float w)
        {
            const std::complex<float> z1 = std::polar (1.0f, -w), z2 = z1 * z1;
            const auto h = (b0 + b1 * z1 + z2) / (1.0f + b1 * z1 + b0 * z2);
            return std::arg (h);
        };
        std::vector<float> gdMs (151);
        float mx = 1.0f;
        for (int i = 0; i <= 150; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, (float) i / 150.0f);
            const float w = 2.0f * bassdsp::kPi * jmin (f, 0.49f * sr) / sr, dw = 0.0005f;
            float d = phase (w + dw) - phase (w - dw);
            while (d > bassdsp::kPi) d -= 2.0f * bassdsp::kPi;
            while (d < -bassdsp::kPi) d += 2.0f * bassdsp::kPi;
            gdMs[(size_t) i] = (float) stages * (-d / (2.0f * dw)) / sr * 1000.0f;
            mx = jmax (mx, gdMs[(size_t) i]);
        }
        Path p;
        for (int i = 0; i <= 150; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / 150.0f;
            const float y = jmap (gdMs[(size_t) i], 0.0f, mx * 1.15f, r.getBottom(), r.getY());
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        strokeCurve (g, p, r, accent, r.getBottom());
        label (g, r, String (stages) + " etapas  |  " + String (mx, 1) + " ms");
    }
};

//==============================================================================
// 6. Forma del LFO con cursor, o historial del sidechain externo (en vivo)
class LfoDisplay : public Display
{
public:
    using Display::Display;
    bool isLive() const override { return prm ("lfoOn") > 0.5f; }
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        const float depth = prm ("lfoDepth") / 100.0f;
        const bool external = (int) prm ("lfoSource") == 1;
        const bool on = prm ("lfoOn") > 0.5f;
        auto yOf = [r] (float gain) { return jmap (gain, 0.0f, 1.0f, r.getBottom(), r.getY() + 2.0f); };
        g.setColour (col::grid);
        for (int k = 1; k < 4; ++k)
            g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) k / 4.0f), r.getY(), r.getBottom());

        history[(size_t) pos] = on ? 1.0f - depth * (1.0f - proc.lfoDisplay.load()) : 1.0f;
        pos = (pos + 1) % (int) history.size();

        Path p;
        if (external)
        {
            for (int i = 0; i < (int) history.size(); ++i)
            {
                const float v = history[(size_t) ((pos + i) % (int) history.size())];
                const float x = r.getX() + r.getWidth() * (float) i / (float) (history.size() - 1);
                if (i == 0) p.startNewSubPath (x, yOf (v)); else p.lineTo (x, yOf (v));
            }
            strokeCurve (g, p, r, accent, r.getBottom());
            label (g, r, "SIDECHAIN EXTERNO");
            return;
        }

        const int shape = (int) prm ("lfoShape");
        const float off = prm ("lfoPhase") / 360.0f;
        for (int i = 0; i <= 200; ++i)
        {
            const float t = (float) i / 200.0f;
            float ph = t + off;
            ph -= std::floor (ph);
            const float v = 1.0f - depth * (1.0f - bassdsp::lfoShape (shape, ph));
            const float x = r.getX() + t * r.getWidth();
            if (i == 0) p.startNewSubPath (x, yOf (v)); else p.lineTo (x, yOf (v));
        }
        strokeCurve (g, p, r, accent, r.getBottom());
        if (on)
        {
            float t = proc.lfoPhaseDisp.load() - off;
            t -= std::floor (t);
            const float x = r.getX() + t * r.getWidth();
            g.setColour (col::text.withAlpha (0.8f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            const float v = 1.0f - depth * (1.0f - proc.lfoDisplay.load());
            g.setColour (accent);
            g.fillEllipse (x - 4.0f, yOf (v) - 4.0f, 8.0f, 8.0f);
        }
        static const char* rates[] { "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/4D", "1/8D" };
        label (g, r, String (rates[jlimit (0, 11, (int) prm ("lfoRate"))]) + "  |  "
                         + String (roundToInt (proc.lfoDisplay.load() * 100.0f)) + " %");
    }

private:
    std::array<float, 160> history {};
    int pos = 0;
};

//==============================================================================
// 7. Vista mini del EQ de 8 bandas (curva total y puntos)
inline Colour eqBandColour (int b)
{
    static const Colour c[] { Colour (0xfff87171), Colour (0xfffb923c), Colour (0xfffacc15), Colour (0xff4ade80),
                              Colour (0xff2dd4bf), Colour (0xff38bdf8), Colour (0xff818cf8), Colour (0xffe879f9) };
    return c[jlimit (0, 7, b)];
}

class EqDisplay : public Display
{
public:
    EqDisplay (BassRackProcessor& p, Colour a) : Display (p, a), refs (p.apvts) {}
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        drawFreqGrid (g, r);
        const double sr = jmax (44100.0, proc.getSampleRateForDisplay());
        const auto prm = refs.read();
        const bool two = prm.mode != eq8::stereo;
        g.setColour (col::muted.withAlpha (0.4f));
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
        auto yOf = [r] (float db) { return jmap (jlimit (-18.0f, 18.0f, db), 18.0f, -18.0f, r.getY(), r.getBottom()); };
        for (int set = two ? 1 : 0; set >= 0; --set)
        {
            const eq8::CurveDesigns cd (prm, set, sr);
            Path p;
            for (int i = 0; i <= 140; ++i)
            {
                const float n = (float) i / 140.0f;
                const float y = yOf (bassdsp::gainToDb (cd.magnitudeAt (20.0 * std::pow (1000.0, (double) n))));
                if (i == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + n * r.getWidth(), y);
            }
            strokeCurve (g, p, r, set == 0 ? accent : col::muted, r.getCentreY(), set == 0);
        }
        for (int b = 0; b < eq8::numBands; ++b)
        {
            const auto& band = prm.sets[0][(size_t) b];
            if (! band.on) continue;
            const float x = r.getX() + r.getWidth() * freqToNorm (band.freq);
            const float y = yOf (eq8::hasGain (band.type) ? prm.bandGainDb (0, b) : 0.0f);
            g.setColour (eqBandColour (b));
            g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
        }
        label (g, r, eq8::modeNames()[jlimit (0, 2, prm.mode)]);
    }

private:
    eq8::ParamRefs refs;
};

//==============================================================================
// 8. Curva del clipper
class ClipDisplay : public Display
{
public:
    using Display::Display;
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        const float gIn = bassdsp::dbToGain (prm ("clipDrive")), c = bassdsp::dbToGain (prm ("clipCeiling"));
        const float k = c * (1.0f - jlimit (0.0f, 0.95f, prm ("clipSoft") / 100.0f));
        auto sq = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight() * 1.9f), r.getHeight());
        auto yOf = [sq] (float v) { return jmap (v, 1.1f, -1.1f, sq.getY(), sq.getBottom()); };
        g.setColour (col::grid);
        g.drawLine (sq.getX(), sq.getBottom(), sq.getRight(), sq.getY(), 1.0f);
        const float dash[] { 3.0f, 3.0f };
        g.setColour (col::red.withAlpha (0.6f));
        g.drawDashedLine (Line<float> (sq.getX(), yOf (c), sq.getRight(), yOf (c)), dash, 2);
        g.drawDashedLine (Line<float> (sq.getX(), yOf (-c), sq.getRight(), yOf (-c)), dash, 2);
        Path p;
        for (int i = 0; i <= 200; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / 200.0f;
            const float y = bassdsp::clipShape (x * gIn, c, k);
            const float px = sq.getX() + (x + 1.0f) * 0.5f * sq.getWidth();
            if (i == 0) p.startNewSubPath (px, yOf (y)); else p.lineTo (px, yOf (y));
        }
        strokeCurve (g, p, r, accent, r.getBottom(), false);
        label (g, r, "techo " + String (prm ("clipCeiling"), 1) + " dB");
    }
};

//==============================================================================
// 9. Historial del limitador: nivel de salida y reducción de ganancia (en vivo)
class LimiterDisplay : public Display
{
public:
    using Display::Display;
    bool isLive() const override { return true; } // historial de nivel de salida
    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        level[(size_t) pos] = bassdsp::gainToDb (jmax (proc.peakL.load(), proc.peakR.load()));
        gr[(size_t) pos] = proc.limiterGr.load();
        pos = (pos + 1) % (int) level.size();
        auto yOf = [r] (float db) { return jmap (jlimit (-36.0f, 0.0f, db), 0.0f, -36.0f, r.getY(), r.getBottom()); };
        g.setColour (col::grid);
        for (float db : { -6.0f, -12.0f, -24.0f })
            g.drawHorizontalLine ((int) yOf (db), r.getX(), r.getRight());
        Path lv, gp;
        const int n = (int) level.size();
        for (int i = 0; i < n; ++i)
        {
            const size_t idx = (size_t) ((pos + i) % n);
            const float x = r.getX() + r.getWidth() * (float) i / (float) (n - 1);
            const float yl = yOf (level[idx]);
            const float yg = jmap (jlimit (-12.0f, 0.0f, gr[idx]), 0.0f, -12.0f, r.getY(), r.getCentreY());
            if (i == 0) { lv.startNewSubPath (x, yl); gp.startNewSubPath (x, yg); }
            else { lv.lineTo (x, yl); gp.lineTo (x, yg); }
        }
        strokeCurve (g, lv, r, col::muted, r.getBottom());
        g.setColour (accent);
        g.strokePath (gp, PathStrokeType (2.0f));
        label (g, r, "GR " + String (proc.limiterGr.load(), 1) + " dB", Justification::topRight, accent);
    }

private:
    std::array<float, 150> level {}, gr {};
    int pos = 0;
};

//==============================================================================
// Analizador FFT reutilizable (salida del plugin y salida del EQ)
class Analyser
{
public:
    Analyser() : fft (order), window (fftSize, dsp::WindowingFunction<float>::hann)
    {
        ring.fill (0.0f);
        smoothDb.fill (-100.0f);
    }

    void pull (AbstractFifo& fifo, const float* data)
    {
        int s1, b1, s2, b2;
        fifo.prepareToRead (fifo.getNumReady(), s1, b1, s2, b2);
        auto push = [this] (const float* d, int n) { for (int i = 0; i < n; ++i) { ring[(size_t) wpos] = d[i]; wpos = (wpos + 1) % fftSize; } };
        push (data + s1, b1);
        push (data + s2, b2);
        fifo.finishedRead (b1 + b2);
        if (b1 + b2 == 0)
            return;
        for (int i = 0; i < fftSize; ++i)
            fftData[(size_t) i] = ring[(size_t) ((wpos + i) % fftSize)];
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        for (int i = 0; i < fftSize / 2; ++i)
        {
            const float db = bassdsp::gainToDb (fftData[(size_t) i] * 4.0f / (float) fftSize);
            auto& sm = smoothDb[(size_t) i];
            sm = db > sm ? db : sm + 0.25f * (db - sm);
        }
    }

    static void drain (AbstractFifo& fifo) { fifo.finishedRead (fifo.getNumReady()); }

    // Nivel en dB a la frecuencia f, con pendiente +3 dB/oct (lectura "plana" como en analizadores de mezcla)
    float dbAt (float f, double sr) const
    {
        const float bin = f / (float) sr * (float) fftSize;
        const int b0 = jlimit (1, fftSize / 2 - 2, (int) bin);
        const float t = jlimit (0.0f, 1.0f, bin - (float) b0);
        return smoothDb[(size_t) b0] + t * (smoothDb[(size_t) b0 + 1] - smoothDb[(size_t) b0]) + 3.0f * std::log2 (f / 1000.0f);
    }

    // Dibuja el espectro relleno en r, con el rango de dB indicado
    void draw (Graphics& g, Rectangle<float> r, double sr, Colour c1, Colour c2, float dbTop = 0.0f, float dbBottom = -90.0f,
               float fillAlpha = 0.45f, float lineAlpha = 0.85f) const
    {
        Path p;
        const int cols = (int) r.getWidth();
        for (int px = 0; px <= cols; px += 2)
        {
            const float n = (float) px / (float) cols;
            const float y = jmap (jlimit (dbBottom, dbTop, dbAt (20.0f * std::pow (1000.0f, n), sr)), dbTop, dbBottom, r.getY(), r.getBottom());
            if (px == 0) p.startNewSubPath (r.getX(), y); else p.lineTo (r.getX() + (float) px, y);
        }
        Path fill (p);
        fill.lineTo (r.getRight(), r.getBottom());
        fill.lineTo (r.getX(), r.getBottom());
        fill.closeSubPath();
        g.setGradientFill (ColourGradient (c1.withAlpha (fillAlpha), r.getX(), 0, c2.withAlpha (fillAlpha * 0.8f), r.getRight(), 0, false));
        g.fillPath (fill);
        g.setColour (col::text.withAlpha (lineAlpha));
        g.strokePath (p, PathStrokeType (1.3f));
    }

private:
    static constexpr int order = 12, fftSize = 1 << order;
    dsp::FFT fft;
    dsp::WindowingFunction<float> window;
    std::array<float, fftSize> ring {};
    std::array<float, fftSize * 2> fftData {};
    std::array<float, fftSize / 2> smoothDb {};
    int wpos = 0;
};

inline void drawFreqLabels (Graphics& g, Rectangle<float> plot, float y)
{
    g.setFont (Fonts::make (9.5f, 1));
    g.setColour (col::muted);
    const std::pair<float, const char*> marks[] { { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" },
                                                  { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } };
    for (auto& [f, txt] : marks)
    {
        const float x = plot.getX() + plot.getWidth() * freqToNorm (f);
        g.drawText (txt, Rectangle<float> (x - 15.0f, y, 30.0f, 11.0f), Justification::centred);
    }
}

// Analizador de espectro de la salida (arriba al centro)
class SpectrumDisplay : public Display
{
public:
    using Display::Display;

    void pull() { analyser.pull (proc.scopeFifo, proc.scopeData.data()); }

    void drawContent (Graphics& g, Rectangle<float> r) override
    {
        auto plot = r.withTrimmedBottom (12.0f);
        drawFreqGrid (g, plot);
        g.setColour (col::grid);
        for (float db : { -12.0f, -24.0f, -36.0f, -48.0f, -60.0f, -72.0f })
            g.drawHorizontalLine ((int) jmap (db, 0.0f, -90.0f, plot.getY(), plot.getBottom()), plot.getX(), plot.getRight());
        analyser.draw (g, plot, jmax (22050.0, proc.getSampleRateForDisplay()), accent, Colour (0xffe879f9));
        drawFreqLabels (g, plot, plot.getBottom() + 1.0f);
        label (g, plot, "ESPECTRO SALIDA", Justification::topLeft);
    }

private:
    Analyser analyser;
};

//==============================================================================
// Medidor de salida estéreo con escala y retención de pico
class OutputMeter : public Component
{
public:
    explicit OutputMeter (BassRackProcessor& p) : proc (p) {}

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::screen);
        g.fillRoundedRectangle (r, 6.0f);
        r = r.reduced (6.0f, 8.0f);
        auto scale = r.removeFromRight (20.0f);
        auto bars = r.withTrimmedBottom (12.0f);
        auto yOf = [&bars] (float db) { return jmap (jlimit (-48.0f, 3.0f, db), 3.0f, -48.0f, bars.getY(), bars.getBottom()); };
        g.setFont (Fonts::make (9.0f, 1));
        for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -36.0f })
        {
            g.setColour (col::muted);
            g.drawText (String (roundToInt (db)), scale.withY (yOf (db) - 5.0f).withHeight (10.0f), Justification::centredRight);
        }
        const float lv[2] { proc.peakL.load(), proc.peakR.load() };
        const float bw = (bars.getWidth() - 4.0f) / 2.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto b = Rectangle<float> (bars.getX() + (float) ch * (bw + 4.0f), bars.getY(), bw, bars.getHeight());
            g.setColour (col::track);
            g.fillRoundedRectangle (b, 2.0f);
            const float db = bassdsp::gainToDb (lv[ch]);
            hold[ch] = db > hold[ch] ? db : hold[ch] - 0.4f;
            auto fill = b.withTop (yOf (db));
            g.setGradientFill (ColourGradient (Colour (0xffef4444), 0, yOf (0.0f), Colour (0xff34d399), 0, yOf (-24.0f), false));
            g.fillRoundedRectangle (fill, 2.0f);
            g.setColour (col::text);
            g.fillRect (b.getX(), yOf (hold[ch]), b.getWidth(), 1.5f);
        }
        g.setColour (hold[0] > -0.1f || hold[1] > -0.1f ? col::red : col::muted);
        g.drawText (String (jmax (hold[0], hold[1]), 1), r.removeFromBottom (11.0f), Justification::centred);
    }

private:
    BassRackProcessor& proc;
    float hold[2] { -60.0f, -60.0f };
};

//==============================================================================
// Barra multibanda de un módulo: graves / medios / altos.
//  - arrastrar una división: cambia dónde termina una banda y empieza la otra
//  - clic en una zona: apaga / enciende el efecto en esa banda
class BandBar : public Component, public SettableTooltipClient
{
public:
    BandBar (AudioProcessorValueTreeState& s, const String& prefix, Colour a) : state (s), accent (a)
    {
        ids[0] = prefix + "X1";
        ids[1] = prefix + "X2";
        for (int b = 0; b < 3; ++b)
            bandIds[b] = prefix + "B" + String (b + 1);
        setTooltip ("Arrastra las divisiones para cambiar las bandas. Clic en una banda: el efecto se apaga / enciende ahi.");
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::screen);
        g.fillRoundedRectangle (r, 5.0f);
        const float xs[4] { r.getX(), xOf (val (ids[0])), xOf (val (ids[1])), r.getRight() };
        static const char* names[3] { "GRAVES", "MEDIOS", "ALTOS" };
        for (int b = 0; b < 3; ++b)
        {
            auto z = Rectangle<float>::leftTopRightBottom (xs[b], r.getY(), xs[b + 1], r.getBottom()).reduced (1.0f, 1.0f);
            const bool on = val (bandIds[b]) > 0.5f;
            if (on)
            {
                g.setColour (accent.withAlpha (b == hoverZone ? 0.42f : 0.30f));
                g.fillRoundedRectangle (z, 4.0f);
            }
            else
            {
                Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (z.toNearestInt());
                g.setColour (col::muted.withAlpha (0.18f));
                for (float x = z.getX() - z.getHeight(); x < z.getRight(); x += 7.0f)
                    g.drawLine (x, z.getBottom(), x + z.getHeight(), z.getY(), 1.0f);
            }
            g.setColour (on ? col::text : col::muted);
            g.setFont (Fonts::make (10.5f, 2));
            if (z.getWidth() > 30.0f)
                g.drawText (on ? names[b] : "OFF", z, Justification::centred);
        }
        // Divisiones con su frecuencia
        for (int d = 0; d < 2; ++d)
        {
            const float x = xs[d + 1];
            g.setColour (d == dragDiv || d == hoverDiv ? accent.brighter (0.4f) : col::text.withAlpha (0.85f));
            g.fillRoundedRectangle (x - 1.5f, r.getY() + 2.0f, 3.0f, r.getHeight() - 4.0f, 1.5f);
            const float f = val (ids[d]);
            const String t = f >= 1000.0f ? String (f / 1000.0f, 1) + "k" : String (roundToInt (f));
            g.setFont (Fonts::make (9.5f, 1));
            g.setColour (col::muted);
            g.drawText (t, Rectangle<float> (x + 3.0f, r.getY() + 1.0f, 34.0f, 11.0f), Justification::centredLeft);
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int d = divAt (e.position.x);
        const int z = d < 0 ? zoneAt (e.position.x) : -1;
        setMouseCursor (d >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::PointingHandCursor);
        if (d != hoverDiv || z != hoverZone) { hoverDiv = d; hoverZone = z; repaint(); }
    }
    void mouseExit (const MouseEvent&) override { hoverDiv = hoverZone = -1; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        dragDiv = divAt (e.position.x);
        if (dragDiv >= 0)
            if (auto* p = state.getParameter (ids[dragDiv])) p->beginChangeGesture();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragDiv < 0) return;
        auto r = getLocalBounds().toFloat();
        const float n = jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth());
        float f = 20.0f * std::pow (1000.0f, n);
        if (dragDiv == 0) f = jlimit (30.0f, jmin (2000.0f, val (ids[1]) / 1.25f), f);
        else              f = jlimit (jmax (300.0f, val (ids[0]) * 1.25f), 16000.0f, f);
        set (ids[dragDiv], f);
        repaint();
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (dragDiv >= 0)
        {
            if (auto* p = state.getParameter (ids[dragDiv])) p->endChangeGesture();
            dragDiv = -1;
            return;
        }
        if (e.mouseWasDraggedSinceMouseDown()) return;
        const int z = zoneAt (e.position.x);
        if (z >= 0)
            set (bandIds[z], val (bandIds[z]) > 0.5f ? 0.0f : 1.0f);
        repaint();
    }

private:
    float val (const String& pid) const { return state.getRawParameterValue (pid)->load(); }
    void set (const String& pid, float v)
    {
        if (auto* p = state.getParameter (pid))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    }
    float xOf (float f) const { auto r = getLocalBounds().toFloat(); return r.getX() + r.getWidth() * freqToNorm (f); }
    int divAt (float x) const
    {
        for (int d = 0; d < 2; ++d)
            if (std::abs (x - xOf (val (ids[d]))) < 7.0f) return d;
        return -1;
    }
    int zoneAt (float x) const
    {
        if (x < xOf (val (ids[0]))) return 0;
        if (x < xOf (val (ids[1]))) return 1;
        return 2;
    }

    AudioProcessorValueTreeState& state;
    Colour accent;
    String ids[2], bandIds[3];
    int dragDiv = -1, hoverDiv = -1, hoverZone = -1;
};

} // namespace ui
