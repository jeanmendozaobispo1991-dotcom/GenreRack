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
// Diseño de filtros en doble precisión.
// Cada sección se diseña de dos formas y se usa la que más se acerca al filtro analógico ideal:
//  - RBJ (transformada bilineal, la clásica)
//  - "Analog-matched": polos por invariancia al impulso + ceros ajustados por mínimos cuadrados
//    a la respuesta analógica en toda la banda. Elimina casi todo el "cramping" de agudos.
struct Coef { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
struct Design { std::array<Coef, 4> s; int n = 0; };

enum class Rbj { lp, hp, lowShelf, highShelf, peak, notch, bandpass };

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
        case Rbj::bandpass: b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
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
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

// Prototipo analógico de cada tipo (mismo filtro "ideal" que aproxima RBJ), s normalizado a w0
struct Analog { double n2, n1, n0, d2, d1, d0; };

inline Analog analogProto (Rbj kind, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0), sA = std::sqrt (A);
    switch (kind)
    {
        case Rbj::lp:        return { 0, 0, 1, 1, 1 / q, 1 };
        case Rbj::hp:        return { 1, 0, 0, 1, 1 / q, 1 };
        case Rbj::notch:     return { 1, 0, 1, 1, 1 / q, 1 };
        case Rbj::bandpass:  return { 0, 1 / q, 0, 1, 1 / q, 1 };
        case Rbj::lowShelf:  return { A, sA / q * A, A * A, A, sA / q, 1 };
        case Rbj::highShelf: return { A * A, sA / q * A, A, 1, sA / q, A };
        default:             return { 1, A / q, 1, 1, 1 / (A * q), 1 };
    }
}

inline double analogMag2 (const Analog& p, double wr)
{
    const double re_n = p.n0 - p.n2 * wr * wr, im_n = p.n1 * wr;
    const double re_d = p.d0 - p.d2 * wr * wr, im_d = p.d1 * wr;
    return (re_n * re_n + im_n * im_n) / juce::jmax (1.0e-30, re_d * re_d + im_d * im_d);
}

inline double digitalMag2 (const Coef& c, double w)
{
    const double s = std::sin (w * 0.5), p1 = s * s, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    const double B0 = (c.b0 + c.b1 + c.b2) * (c.b0 + c.b1 + c.b2), B1 = (c.b0 - c.b1 + c.b2) * (c.b0 - c.b1 + c.b2), B2 = -4.0 * c.b0 * c.b2;
    const double A0 = (1 + c.a1 + c.a2) * (1 + c.a1 + c.a2), A1 = (1 - c.a1 + c.a2) * (1 - c.a1 + c.a2), A2 = -4.0 * c.a2;
    return juce::jmax (0.0, B0 * p0 + B1 * p1 + B2 * p2) / juce::jmax (1.0e-30, A0 * p0 + A1 * p1 + A2 * p2);
}

// Diseño "analog-matched". Devuelve false si no es válido (entonces se usa RBJ).
inline bool matched (Rbj kind, const Analog& p, double f, double fs, Coef& out)
{
    const double pi = juce::MathConstants<double>::pi;
    const double w0 = 2.0 * pi * juce::jlimit (5.0, 0.49 * fs, f) / fs;
    const double wp = w0 * std::sqrt (p.d0 / p.d2), qp = std::sqrt (p.d0 * p.d2) / p.d1, z = 1.0 / (2.0 * qp);
    if (wp >= pi * 0.98)
        return false; // polos más allá de Nyquist: no se puede igualar
    double a1;
    if (z <= 1.0) a1 = -2.0 * std::exp (-z * wp) * std::cos (std::sqrt (1.0 - z * z) * wp);
    else          a1 = -2.0 * std::exp (-z * wp) * std::cosh (std::sqrt (z * z - 1.0) * wp);
    const double a2 = std::exp (-2.0 * z * wp);
    const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4.0 * a2;

    if (kind == Rbj::notch) // ceros exactamente en w0 (anulación total), ganancia 1 en DC
    {
        const double k = (1 + a1 + a2) / (2.0 - 2.0 * std::cos (w0));
        out = { k, -2.0 * std::cos (w0) * k, k, a1, a2 };
        return true;
    }

    // Mínimos cuadrados (error relativo) para |N|^2 = B0 p0 + B1 p1 + B2 p2
    double M[3][3] {}, v[3] {};
    constexpr int npts = 44;
    for (int i = 0; i < npts; ++i)
    {
        double w;
        if (i == 0) w = 1.0e-4;
        else if (i == npts - 1) w = pi;
        else w = (2.0 * pi * 20.0 / fs) * std::pow ((0.999 * pi) / (2.0 * pi * 20.0 / fs), (double) (i - 1) / (double) (npts - 3));
        const double s = std::sin (w * 0.5), p1 = s * s, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
        const double y = analogMag2 (p, w / w0) * (A0 * p0 + A1 * p1 + A2 * p2);
        const double wt = 1.0 / juce::jmax (y, 1.0e-12);
        const double row[3] { p0, p1, p2 };
        for (int r = 0; r < 3; ++r)
        {
            v[r] += wt * row[r] * y;
            for (int c = 0; c < 3; ++c)
                M[r][c] += wt * row[r] * row[c];
        }
    }
    // Resolver 3x3 por Cramer
    auto det3 = [] (const double m[3][3])
    {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
             + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    };
    const double D = det3 (M);
    if (std::abs (D) < 1.0e-300 || ! std::isfinite (D))
        return false;
    double B[3];
    for (int k = 0; k < 3; ++k)
    {
        double Mk[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                Mk[r][c] = c == k ? v[r] : M[r][c];
        B[k] = det3 (Mk) / D;
    }
    B[0] = juce::jmax (0.0, B[0]); // DC o Nyquist pueden ser exactamente 0 (cortes): el ajuste da un valor ~0
    B[1] = juce::jmax (0.0, B[1]);
    const double W = 0.5 * (std::sqrt (B[0]) + std::sqrt (B[1]));
    const double disc = W * W + B[2];
    if (disc < 0.0 || ! std::isfinite (disc))
        return false;
    const double b0 = 0.5 * (W + std::sqrt (disc));
    out = { b0, 0.5 * (std::sqrt (B[0]) - std::sqrt (B[1])), W - b0, a1, a2 };
    return std::isfinite (out.b0) && std::isfinite (out.b1) && std::isfinite (out.b2);
}

// Error máximo (dB) frente al analógico en la zona audible por encima de -30 dB
inline double designError (const Coef& c, const Analog& p, double f, double fs)
{
    const double pi = juce::MathConstants<double>::pi, w0 = 2.0 * pi * f / fs;
    double e = 0;
    for (int i = 0; i < 48; ++i)
    {
        const double hz = 20.0 * std::pow (juce::jmin (20000.0, 0.49 * fs) / 20.0, (double) i / 47.0);
        const double w = 2.0 * pi * hz / fs;
        const double t = analogMag2 (p, w / w0);
        if (t < 1.0e-3) continue;
        e = juce::jmax (e, std::abs (10.0 * std::log10 (juce::jmax (1.0e-30, digitalMag2 (c, w)) / t)));
    }
    return e;
}

inline Coef section (Rbj kind, double f, double q, double gainDb, double fs)
{
    const Coef classic = rbj (kind, f, q, gainDb, fs);
    const Analog p = analogProto (kind, juce::jmax (0.05, q), gainDb);
    Coef m;
    if (matched (kind, p, f, fs, m) && designError (m, p, f, fs) < designError (classic, p, f, fs))
        return m;
    return classic;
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
                d.s[(size_t) i] = section (type == lowCut48 ? Rbj::hp : Rbj::lp, freq,
                                           i == 3 ? bw8[i] * q / 0.7071 : bw8[i], 0.0, fs);
            d.n = 4; break;
        case lowCut12:  d.s[0] = section (Rbj::hp, freq, q, 0.0, fs); d.n = 1; break;
        case highCut12: d.s[0] = section (Rbj::lp, freq, q, 0.0, fs); d.n = 1; break;
        case lowShelf:  d.s[0] = section (Rbj::lowShelf, freq, qe, gainDb, fs); d.n = 1; break;
        case highShelf: d.s[0] = section (Rbj::highShelf, freq, qe, gainDb, fs); d.n = 1; break;
        case notch:     d.s[0] = section (Rbj::notch, freq, q, 0.0, fs); d.n = 1; break;
        default:        d.s[0] = section (Rbj::peak, freq, qe, gainDb, fs); d.n = 1; break;
    }
    return d;
}

// Filtro para "Audition": campana/notch -> pasa-banda en esa zona; cortes y shelves -> la banda sola
inline Design auditionDesign (int type, float freq, float gainDb, float q, bool adaptQ, double fs)
{
    if (type == peak || type == notch)
    {
        Design d;
        d.s[0] = section (Rbj::bandpass, freq, juce::jmax (0.5f, q), 0.0, fs);
        d.n = 1;
        return d;
    }
    return design (type, freq, gainDb, q, adaptQ, fs);
}

inline float magnitude (const Design& d, double f, double fs)
{
    const double w = juce::MathConstants<double>::twoPi * f / fs;
    double m2 = 1.0;
    for (int i = 0; i < d.n; ++i)
        m2 *= digitalMag2 (d.s[(size_t) i], w);
    return (float) std::sqrt (m2);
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

// Diseños de una curva (set) calculados una sola vez, para dibujar sin recalcular por cada punto
struct CurveDesigns
{
    CurveDesigns (const Params& p, int set, double fs) : outGain (bassdsp::dbToGain (p.outDb)), rate (fs)
    {
        for (int b = 0; b < numBands; ++b)
        {
            const auto& band = p.sets[(size_t) set][(size_t) b];
            on[(size_t) b] = band.on;
            if (band.on)
                d[(size_t) b] = design (band.type, band.freq, p.bandGainDb (set, b), band.q, p.adaptQ, fs);
        }
    }
    float magnitudeAt (double f) const
    {
        float m = outGain;
        for (int b = 0; b < numBands; ++b)
            if (on[(size_t) b]) m *= magnitude (d[(size_t) b], f, rate);
        return m;
    }
    std::array<Design, numBands> d;
    std::array<bool, numBands> on {};
    float outGain;
    double rate;
};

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
        scratch.setSize (2, maxBlock * 2 + 8);
        reset();
    }

    int latency() const { return os ? (int) std::round (os->getLatencyInSamples()) : 0; }

    // Limpia solo los filtros (para el fundido de entrada); la línea de retardo sigue llena
    void resetFilters (const bassdsp::BypassDelay* syncFrom = nullptr)
    {
        if (syncFrom != nullptr && syncFrom->len == delay.len) { delay.buf = syncFrom->buf; delay.pos = syncFrom->pos; }
        if (os && ! osWarm) os->reset(); // si no estaba recibiendo señal, que no suelte audio viejo
        for (auto& ch : z) for (auto& band : ch) for (auto& s : band) s = { 0.0, 0.0 };
        for (auto& s : za) s = { 0.0, 0.0 };
        for (auto& set : sm) for (auto& b : set) b.init = false;
    }

    // Con el EQ apagado y HQ activo: el oversampling sigue recibiendo una copia de la señal,
    // así al encender no arranca vacío (sin transitorio). No cambia el audio que pasa.
    void keepWarm (const juce::dsp::AudioBlock<float>& block, bool hq)
    {
        osWarm = hq && os != nullptr;
        if (! osWarm) return;
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        for (int ch = 0; ch < nch; ++ch)
            juce::FloatVectorOperations::copy (scratch.getWritePointer (ch), block.getChannelPointer ((size_t) ch), n);
        juce::dsp::AudioBlock<float> c (scratch.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
        os->processSamplesUp (c);
        os->processSamplesDown (c);
    }

    void reset()
    {
        osWarm = false;
        for (auto& ch : z) for (auto& band : ch) for (auto& s : band) s = { 0.0, 0.0 };
        for (auto& s : za) s = { 0.0, 0.0 };
        if (os) os->reset();
        delay.reset();
        for (auto& set : sm) for (auto& b : set) b.init = false;
    }

    // audition = set * 8 + banda, o -1 si no se está escuchando una banda sola
    void process (juce::dsp::AudioBlock<float>& block, const Params& p, int audition = -1)
    {
        if (! p.on)
        {
            delay.process (block);
            return;
        }
        if (p.oversample != lastOs)
        {
            lastOs = p.oversample;
            for (auto& ch : z) for (auto& band : ch) for (auto& s : band) s = { 0.0, 0.0 };
            for (auto& set : sm) for (auto& b : set) b.init = false;
        }
        if (p.oversample)
        {
            auto up = os->processSamplesUp (block);
            run (up, p, sr * 2.0, audition);
            os->processSamplesDown (block);
        }
        else
        {
            run (block, p, sr, audition);
            delay.process (block); // misma latencia con o sin oversampling
        }
        block.multiplyBy (bassdsp::dbToGain (p.outDb));
    }

private:
    // Parámetros suavizados de cada banda (evitan clics al mover o automatizar)
    struct Smooth
    {
        bool init = false;
        int type = -1;
        double logF = 0, gain = 0, q = 0.71;      // valores actuales suavizados
        double dLogF = 0, dGain = 0, dQ = 0;       // valores con los que se diseñó
        bool dAdapt = false;
        bool identity = false; // campana / shelf en 0 dB: no cambia nada, no se procesa
        Design des;
    };

    void updateBand (Smooth& s, const Band& band, float gainDb, bool adaptQ, double fs, double k)
    {
        updateBandDesign (s, band, gainDb, adaptQ, fs, k);
        s.identity = hasGain (s.type) && std::abs (s.gain) < 1.0e-4;
    }

    void updateBandDesign (Smooth& s, const Band& band, float gainDb, bool adaptQ, double fs, double k)
    {
        const double tLogF = std::log (juce::jlimit (10.0, 22000.0, (double) band.freq));
        if (! s.init || s.type != band.type)
        {
            s.logF = tLogF; s.gain = gainDb; s.q = band.q;
            s.type = band.type; s.init = true;
            s.des = design (band.type, (float) std::exp (s.logF), (float) s.gain, (float) s.q, adaptQ, fs);
            s.dLogF = s.logF; s.dGain = s.gain; s.dQ = s.q; s.dAdapt = adaptQ;
            return;
        }
        s.logF += k * (tLogF - s.logF);
        s.gain += k * (gainDb - s.gain);
        s.q += k * (band.q - s.q);
        if (std::abs (s.logF - tLogF) < 1.0e-4) s.logF = tLogF;
        if (std::abs (s.gain - gainDb) < 1.0e-3) s.gain = gainDb;
        if (std::abs (s.q - band.q) < 1.0e-4) s.q = band.q;
        if (std::abs (s.logF - s.dLogF) > 1.0e-5 || std::abs (s.gain - s.dGain) > 1.0e-4
            || std::abs (s.q - s.dQ) > 1.0e-5 || adaptQ != s.dAdapt)
        {
            s.des = design (s.type, (float) std::exp (s.logF), (float) s.gain, (float) s.q, adaptQ, fs);
            s.dLogF = s.logF; s.dGain = s.gain; s.dQ = s.q; s.dAdapt = adaptQ;
        }
    }

    static void filter (float* x, int n, const Design& d, std::array<std::array<double, 2>, 4>& st)
    {
        for (int sIdx = 0; sIdx < d.n; ++sIdx)
        {
            const auto& c = d.s[(size_t) sIdx];
            double z1 = st[(size_t) sIdx][0], z2 = st[(size_t) sIdx][1];
            for (int i = 0; i < n; ++i)
            {
                const double in = x[i];
                const double y = c.b0 * in + z1;
                z1 = c.b1 * in - c.a1 * y + z2;
                z2 = c.b2 * in - c.a2 * y;
                x[i] = (float) y;
            }
            st[(size_t) sIdx] = { z1, z2 };
        }
    }

    void run (juce::dsp::AudioBlock<float>& block, const Params& p, double fs, int audition)
    {
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const bool twoCurves = nch == 2 && p.mode != stereo;
        constexpr int sub = 32;
        const double k = 1.0 - std::exp (-(double) sub / (0.015 * fs)); // ~15 ms

        float* L = block.getChannelPointer (0);
        float* R = nch > 1 ? block.getChannelPointer (1) : nullptr;
        if (twoCurves && p.mode == midSide)
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]);
                L[i] = m; R[i] = s;
            }

        // Audition: guardar la entrada para escuchar solo una banda
        const int aSet = audition >= 0 ? audition / numBands : -1, aBand = audition >= 0 ? audition % numBands : -1;
        const bool auditionOn = audition >= 0 && n <= scratch.getNumSamples();
        if (auditionOn)
            for (int ch = 0; ch < nch; ++ch)
                scratch.copyFrom (ch, 0, block.getChannelPointer ((size_t) ch), n);

        for (int start = 0; start < n; start += sub)
        {
            const int len = juce::jmin (sub, n - start);
            for (int set = 0; set < (twoCurves ? 2 : 1); ++set)
                for (int b = 0; b < numBands; ++b)
                {
                    const auto& band = p.sets[(size_t) set][(size_t) b];
                    auto& s = sm[(size_t) set][(size_t) b];
                    if (! band.on) { s.init = false; continue; }
                    updateBand (s, band, p.bandGainDb (set, b), p.adaptQ, fs, k);
                }
            for (int ch = 0; ch < nch; ++ch)
            {
                const int set = twoCurves ? ch : 0;
                float* x = (ch == 0 ? L : R) + start;
                for (int b = 0; b < numBands; ++b)
                {
                    if (! p.sets[(size_t) set][(size_t) b].on) continue;
                    auto& skip = skipped[(size_t) ch][(size_t) b];
                    if (sm[(size_t) set][(size_t) b].identity) { skip = true; continue; } // 0 dB: no se procesa
                    if (skip) { for (auto& st : z[(size_t) ch][(size_t) b]) st = { 0.0, 0.0 }; skip = false; }
                    filter (x, len, sm[(size_t) set][(size_t) b].des, z[(size_t) ch][(size_t) b]);
                }
            }
        }

        if (auditionOn)
        {
            const auto& band = p.sets[(size_t) aSet][(size_t) aBand];
            const auto d = auditionDesign (band.type, band.freq, p.bandGainDb (aSet, aBand), band.q, p.adaptQ, fs);
            for (int ch = 0; ch < nch; ++ch)
            {
                float* x = ch == 0 ? L : R;
                std::copy (scratch.getReadPointer (ch), scratch.getReadPointer (ch) + n, x);
                if (! twoCurves || ch == aSet)
                    filter (x, n, d, za[(size_t) ch]);
                else
                    std::fill (x, x + n, 0.0f); // en L/R o M/S solo se escucha el canal de esa curva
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
    bool osWarm = false;
    juce::AudioBuffer<float> scratch;
    std::array<std::array<Smooth, numBands>, 2> sm;
    std::array<std::array<std::array<std::array<double, 2>, 4>, numBands>, 2> z {};
    std::array<std::array<std::array<double, 2>, 4>, 2> za {};
    std::array<std::array<bool, numBands>, 2> skipped {};
};

} // namespace eq8
