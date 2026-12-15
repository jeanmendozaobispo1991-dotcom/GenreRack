#pragma once

#include "BassDsp.h"
#include <complex>

// EQ de 8 bandas con el mismo flujo de trabajo que el EQ Eight de Ableton Live:
// 8 tipos de filtro por banda, modos Stereo / L-R / M-S, Adaptive Q, Scale, Gain
// y oversampling x2. Implementación propia con biquads (fórmulas RBJ).
namespace eq8
{
constexpr int numBands = 8;

enum Type { lowCut48 = 0, lowCut12, lowShelf, peak, notch, highShelf, highCut12, highCut48 };
enum Mode { stereo = 0, leftRight, midSide };

inline const juce::StringArray& typeNames()
{
    static const juce::StringArray n { "Low cut 48", "Low cut 12", "Low shelf", "Campana", "Notch",
                                       "High shelf", "High cut 12", "High cut 48" };
    return n;
}
inline const juce::StringArray& modeNames()
{
    static const juce::StringArray n { "Stereo", "L/R", "M/S" };
    return n;
}
inline bool hasGain (int t) { return t == lowShelf || t == peak || t == highShelf; }

// Valores iniciales de cada banda: tipo, frecuencia, encendida
struct BandDefault { int type; float freq; bool on; };
inline const BandDefault& bandDefault (int b)
{
    static const BandDefault d[numBands] { { lowCut48, 30.0f, false }, { lowShelf, 100.0f, true },
                                           { peak, 250.0f, true },     { peak, 500.0f, true },
                                           { peak, 1000.0f, true },    { peak, 2500.0f, true },
                                           { highShelf, 6000.0f, true }, { highCut12, 18000.0f, false } };
    return d[b];
}

// "eqA3Freq" = set A (Stereo / Left / Mid), banda 3, parámetro Freq
inline juce::String id (int set, int band, const char* what)
{
    return juce::String ("eq") + (set == 0 ? "A" : "B") + juce::String (band + 1) + what;
}

//==============================================================================
struct Coef { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
struct Design { std::array<Coef, 4> s; int n = 0; };

enum class Rbj { lp, hp, lowShelf, highShelf, peak, notch };

inline Coef rbj (Rbj kind, double f, double q, double gainDb, double fs)
{
    f = juce::jlimit (5.0, 0.49 * fs, f);
    q = juce::jmax (0.05, q);
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * f / fs;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * q);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (kind)
    {
        case Rbj::lp: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Rbj::hp: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Rbj::notch: b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Rbj::peak:
            b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
            a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
        case Rbj::lowShelf:
        {
            const double sa = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + sa); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sa);
            a0 = (A + 1) + (A - 1) * cw + sa; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sa; break;
        }
        case Rbj::highShelf:
        {
            const double sa = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + sa); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sa);
            a0 = (A + 1) - (A - 1) * cw + sa; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sa; break;
        }
    }
    return { (float) (b0 / a0), (float) (b1 / a0), (float) (b2 / a0), (float) (a1 / a0), (float) (a2 / a0) };
}

// Diseña una banda. gainDb ya incluye Scale; adaptQ sube la Q con la ganancia.
inline Design design (int type, float freq, float gainDb, float q, bool adaptQ, double fs)
{
    // Pendiente de 48 dB/oct = Butterworth de 8º orden (4 secciones); la Q de la banda da resonancia
    static const double bw8[4] { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
    Design d;
    const double qe = adaptQ && hasGain (type) ? q * (1.0 + std::abs (gainDb) / 12.0) : q;
    switch (type)
    {
        case lowCut48:
        case highCut48:
            for (int i = 0; i < 4; ++i)
                d.s[(size_t) i] = rbj (type == lowCut48 ? Rbj::hp : Rbj::lp, freq,
                                       i == 3 ? bw8[i] * q / 0.7071 : bw8[i], 0.0, fs);
            d.n = 4; break;
        case lowCut12:  d.s[0] = rbj (Rbj::hp, freq, q, 0.0, fs); d.n = 1; break;
        case highCut12: d.s[0] = rbj (Rbj::lp, freq, q, 0.0, fs); d.n = 1; break;
        case lowShelf:  d.s[0] = rbj (Rbj::lowShelf, freq, qe, gainDb, fs); d.n = 1; break;
        case highShelf: d.s[0] = rbj (Rbj::highShelf, freq, qe, gainDb, fs); d.n = 1; break;
        case notch:     d.s[0] = rbj (Rbj::notch, freq, q, 0.0, fs); d.n = 1; break;
        default:        d.s[0] = rbj (Rbj::peak, freq, qe, gainDb, fs); d.n = 1; break;
    }
    return d;
}

inline float magnitude (const Design& d, double f, double fs)
{
    const std::complex<double> z1 = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / fs), z2 = z1 * z1;
    double m = 1.0;
    for (int i = 0; i < d.n; ++i)
    {
        const auto& c = d.s[(size_t) i];
        m *= std::abs (((double) c.b0 + (double) c.b1 * z1 + (double) c.b2 * z2) / (1.0 + (double) c.a1 * z1 + (double) c.a2 * z2));
    }
    return (float) m;
}

//==============================================================================
struct Band { bool on = false; int type = peak; float freq = 1000, gain = 0, q = 0.71f; };

struct Params
{
    bool on = false, adaptQ = false, oversample = false;
    int mode = stereo;
    float scale = 1.0f, outDb = 0.0f;
    std::array<std::array<Band, numBands>, 2> sets;

    float bandGainDb (int set, int b) const { return sets[(size_t) set][(size_t) b].gain * scale; }
};

// Punteros a los parámetros, resueltos una sola vez (leer en el hilo de audio sin reservar memoria)
struct ParamRefs
{
    explicit ParamRefs (const juce::AudioProcessorValueTreeState& s)
    {
        on = s.getRawParameterValue ("eqOn");
        adaptQ = s.getRawParameterValue ("eqAdaptQ");
        oversample = s.getRawParameterValue ("eqOversample");
        mode = s.getRawParameterValue ("eqMode");
        scale = s.getRawParameterValue ("eqScale");
        gain = s.getRawParameterValue ("eqGain");
        for (int set = 0; set < 2; ++set)
            for (int b = 0; b < numBands; ++b)
            {
                auto& r = bands[(size_t) set][(size_t) b];
                r[0] = s.getRawParameterValue (id (set, b, "On"));
                r[1] = s.getRawParameterValue (id (set, b, "Type"));
                r[2] = s.getRawParameterValue (id (set, b, "Freq"));
                r[3] = s.getRawParameterValue (id (set, b, "Gain"));
                r[4] = s.getRawParameterValue (id (set, b, "Q"));
            }
    }

    Params read() const
    {
        Params p;
        p.on = on->load() > 0.5f;
        p.adaptQ = adaptQ->load() > 0.5f;
        p.oversample = oversample->load() > 0.5f;
        p.mode = (int) mode->load();
        p.scale = scale->load() / 100.0f;
        p.outDb = gain->load();
        for (int set = 0; set < 2; ++set)
            for (int b = 0; b < numBands; ++b)
            {
                const auto& r = bands[(size_t) set][(size_t) b];
                auto& band = p.sets[(size_t) set][(size_t) b];
                band.on = r[0]->load() > 0.5f;
                band.type = (int) r[1]->load();
                band.freq = r[2]->load();
                band.gain = r[3]->load();
                band.q = r[4]->load();
            }
        return p;
    }

    std::atomic<float>* on = nullptr, * adaptQ = nullptr, * oversample = nullptr, * mode = nullptr, * scale = nullptr, * gain = nullptr;
    std::array<std::array<std::array<std::atomic<float>*, 5>, numBands>, 2> bands {};
};

// Respuesta total de una curva (set) a la frecuencia f, para dibujarla
inline float curveMagnitude (const Params& p, int set, double f, double fs)
{
    float m = bassdsp::dbToGain (p.outDb);
    for (int b = 0; b < numBands; ++b)
    {
        const auto& band = p.sets[(size_t) set][(size_t) b];
        if (band.on)
            m *= magnitude (design (band.type, band.freq, p.bandGainDb (set, b), band.q, p.adaptQ, fs), f, fs);
    }
    return m;
}

inline void addParams (juce::AudioProcessorValueTreeState::ParameterLayout& l)
{
    using namespace juce;
    auto num = [] (int dec, const String& unit)
    {
        return AudioParameterFloatAttributes().withStringFromValueFunction ([dec, unit] (float v, int)
        {
            if (std::abs (v) < 0.005f) v = 0.0f;
            if (unit == " Hz" && v >= 1000.0f) return String (v / 1000.0f, 2) + " kHz";
            return String (v, dec) + unit;
        });
    };
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "eqOn", 1 }, "EQ activo", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "eqMode", 1 }, "EQ modo", modeNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "eqEdit", 1 }, "EQ editar", StringArray { "A", "B" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "eqAdaptQ", 1 }, "EQ Adaptive Q", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "eqScale", 1 }, "EQ Scale", NormalisableRange<float> (-200, 200), 100.0f, num (0, " %")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "eqGain", 1 }, "EQ Gain", NormalisableRange<float> (-15, 15), 0.0f, num (1, " dB")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "eqOversample", 1 }, "EQ Oversampling", false));

    NormalisableRange<float> fr (10.0f, 22000.0f);
    fr.setSkewForCentre (630.0f);
    NormalisableRange<float> qr (0.1f, 18.0f);
    qr.setSkewForCentre (1.5f);
    for (int set = 0; set < 2; ++set)
        for (int b = 0; b < numBands; ++b)
        {
            const String nm = String ("EQ ") + (set == 0 ? "A" : "B") + String (b + 1) + " ";
            const auto& d = bandDefault (b);
            l.add (std::make_unique<AudioParameterBool> (ParameterID { id (set, b, "On"), 1 }, nm + "On", d.on));
            l.add (std::make_unique<AudioParameterChoice> (ParameterID { id (set, b, "Type"), 1 }, nm + "Tipo", typeNames(), d.type));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id (set, b, "Freq"), 1 }, nm + "Freq", fr, d.freq, num (0, " Hz")));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id (set, b, "Gain"), 1 }, nm + "Gain", NormalisableRange<float> (-15, 15), 0.0f, num (1, " dB")));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id (set, b, "Q"), 1 }, nm + "Q", qr, 0.71f, num (2, "")));
        }
}

//==============================================================================
class Processor
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1,
                juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        os->initProcessing ((size_t) maxBlock);
        delay.prepare (latency());
        reset();
    }

    int latency() const { return os ? (int) std::round (os->getLatencyInSamples()) : 0; }

    void reset()
    {
        for (auto& ch : z) for (auto& band : ch) for (auto& s : band) s = { 0.0f, 0.0f };
        if (os) os->reset();
        delay.reset();
    }

    void process (juce::dsp::AudioBlock<float>& block, const Params& p)
    {
        if (! p.on)
        {
            delay.process (block);
            return;
        }
        if (p.oversample != lastOs)
        {
            lastOs = p.oversample;
            for (auto& ch : z) for (auto& band : ch) for (auto& s : band) s = { 0.0f, 0.0f };
        }
        if (p.oversample)
        {
            auto up = os->processSamplesUp (block);
            run (up, p, sr * 2.0);
            os->processSamplesDown (block);
        }
        else
        {
            run (block, p, sr);
            delay.process (block); // misma latencia con o sin oversampling
        }
        block.multiplyBy (bassdsp::dbToGain (p.outDb));
    }

private:
    void run (juce::dsp::AudioBlock<float>& block, const Params& p, double fs)
    {
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const bool twoCurves = nch == 2 && p.mode != stereo;

        std::array<std::array<Design, numBands>, 2> d;
        std::array<std::array<bool, numBands>, 2> act {};
        for (int set = 0; set < (twoCurves ? 2 : 1); ++set)
            for (int b = 0; b < numBands; ++b)
            {
                const auto& band = p.sets[(size_t) set][(size_t) b];
                act[(size_t) set][(size_t) b] = band.on;
                if (band.on)
                    d[(size_t) set][(size_t) b] = design (band.type, band.freq, p.bandGainDb (set, b), band.q, p.adaptQ, fs);
            }

        float* L = block.getChannelPointer (0);
        float* R = nch > 1 ? block.getChannelPointer (1) : nullptr;
        if (twoCurves && p.mode == midSide)
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]);
                L[i] = m; R[i] = s;
            }

        for (int ch = 0; ch < nch; ++ch)
        {
            const int set = twoCurves ? ch : 0;
            float* x = ch == 0 ? L : R;
            for (int b = 0; b < numBands; ++b)
            {
                if (! act[(size_t) set][(size_t) b])
                    continue;
                const auto& des = d[(size_t) set][(size_t) b];
                for (int s = 0; s < des.n; ++s)
                {
                    const auto& c = des.s[(size_t) s];
                    auto& st = z[(size_t) ch][(size_t) b][(size_t) s];
                    float z1 = st[0], z2 = st[1];
                    for (int i = 0; i < n; ++i)
                    {
                        const float in = x[i];
                        const float y = c.b0 * in + z1;
                        z1 = c.b1 * in - c.a1 * y + z2;
                        z2 = c.b2 * in - c.a2 * y;
                        x[i] = y;
                    }
                    st = { z1, z2 };
                }
            }
        }

        if (twoCurves && p.mode == midSide)
            for (int i = 0; i < n; ++i)
            {
                const float m = L[i], s = R[i];
                L[i] = m + s; R[i] = m - s;
            }
    }

    double sr = 44100.0;
    bool lastOs = false;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    bassdsp::BypassDelay delay;
    std::array<std::array<std::array<std::array<float, 2>, 4>, numBands>, 2> z {};
};

} // namespace eq8
