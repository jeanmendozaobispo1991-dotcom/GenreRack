#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>

// Módulos DSP de BassRack. Cada uno imita un PROCESO (no un plugin concreto)
// de los que usan los productores de bass music en sus drops.

namespace bassdsp
{
constexpr float kPi = 3.14159265358979f;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

//==============================================================================
// Curvas compartidas entre el DSP y los gráficos de la interfaz.

// Distorsión: u = entrada ya amplificada, b = asimetría, levels = niveles del bitcrush
inline float driveShape (int type, float u, float b, float levels)
{
    switch (type)
    {
        case 1: return juce::jlimit (-1.0f, 1.0f, u + b) - juce::jlimit (-1.0f, 1.0f, b);
        case 2: return std::sin (u + b) - std::sin (b);
        case 3: { const float t = std::tanh (u + b) - std::tanh (b); return 1.6f * std::abs (t) - 0.8f + 0.4f * t; }
        case 4: { const float t = std::tanh (u + b) - std::tanh (b); return std::round (t * levels) / levels; }
        default: return std::tanh (u + b) - std::tanh (b);
    }
}
inline float crushLevels (float amountDb) { return std::pow (2.0f, (16.0f - (amountDb / 48.0f) * 13.0f) - 1.0f); }

// Clipper con rodilla suave: c = techo lineal, k = inicio de la rodilla
inline float clipShape (float x, float c, float k)
{
    const float a = std::abs (x);
    float y = a;
    const float span = c - k;
    if (a > k)
        y = span > 1.0e-6f ? k + span * std::tanh ((a - k) / span) : c;
    return std::copysign (juce::jmin (y, c), x);
}

// Formas del LFO: t = fase 0..1, devuelve volumen 0..1
inline float lfoShape (int shape, float t)
{
    switch (shape)
    {
        case 1: return 0.5f + 0.5f * std::cos (2.0f * kPi * t);
        case 2: return t < 0.5f ? 1.0f : 0.0f;
        case 3: return 1.0f - t;
        case 4: return t;
        case 5: { static const float steps[] { 1.0f, 0.15f, 0.7f, 0.35f }; return steps[juce::jlimit (0, 3, (int) (t * 4.0f))]; }
        default: { const float r = juce::jmin (1.0f, t / 0.5f); return 1.0f - (1.0f - r) * (1.0f - r) * (1.0f - r); }
    }
}

// Tabla de vocales (formantes de voz grave): frecuencias y ganancias en dB
inline const float (&vowelFreqs())[5][3]
{
    static const float fr[5][3] = { { 600, 1040, 2250 }, { 400, 1620, 2400 }, { 250, 1750, 2600 },
                                    { 400, 750, 2400 },  { 350, 600, 2400 } };
    return fr;
}
inline const float (&vowelGains())[5][3]
{
    static const float gd[5][3] = { { 0, -7, -9 }, { 0, -12, -9 }, { 0, -30, -16 }, { 0, -11, -21 }, { 0, -20, -32 } };
    return gd;
}

//==============================================================================
// Filtro de estado variable TPT (para formantes). Salida pasa-banda normalizada.
struct Svf
{
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;

    void set (float fc, float q, float sr)
    {
        fc = juce::jlimit (20.0f, 0.45f * sr, fc);
        g = std::tan (kPi * fc / sr);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float bandpass (float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return k * v1;
    }

    void reset() { ic1 = ic2 = 0; }
};

//==============================================================================
// Retardo puro: cuando un módulo con sobremuestreo está apagado, la señal pasa
// intacta pero con la misma latencia (bypass transparente, sin saltos de fase).
struct BypassDelay
{
    std::array<std::vector<float>, 2> buf;
    int len = 0, pos = 0;

    void prepare (int latency)
    {
        len = juce::jmax (1, latency);
        for (auto& b : buf) b.assign ((size_t) len, 0.0f);
        pos = 0;
    }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); pos = 0; }

    void process (juce::dsp::AudioBlock<float>& block)
    {
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        int p = pos;
        for (int ch = 0; ch < nch; ++ch)
        {
            p = pos;
            auto* d = block.getChannelPointer ((size_t) ch);
            auto& b = buf[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                const float y = b[(size_t) p];
                b[(size_t) p] = d[i];
                d[i] = y;
                if (++p == len) p = 0;
            }
        }
        pos = p;
    }
};

//==============================================================================
// DRIVE: distorsión con sobremuestreo x4 (proceso tipo Trash / Ohmicide / Saturn).
class Drive
{
public:
    enum Type { tube = 0, hard, fold, rectify, crush };

    void prepare (double sampleRate, int maxBlock, int numCh)
    {
        sr = (float) sampleRate;
        channels = numCh;
        os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numCh, 2,
                juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true); // IIR: mismo control de aliasing, mucho menos cálculo y latencia
        os->initProcessing ((size_t) maxBlock);
        bypass.prepare (latency());
        for (auto* sm : { &preSm, &mixSm })
            sm->reset (sampleRate * 4.0, 0.02); // ~20 ms: girar perillas sin "zipper"
        snap = true;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, (juce::uint32) numCh };
        for (auto& f : tone) { f.prepare (spec); f.reset(); }
        dcX.fill (0); dcY.fill (0);
        lastTone = -1.0f;
    }

    int latency() const { return os ? (int) std::round (os->getLatencyInSamples()) : 0; }

    void reset()
    {
        resetWet();
        bypass.reset();
    }

    // Limpia el camino con efecto (se usa justo antes de un fundido de entrada)
    void resetWet()
    {
        if (os) os->reset();
        for (auto& f : tone) f.reset();
        dcX.fill (0); dcY.fill (0);
        snap = true;
    }

    void process (juce::dsp::AudioBlock<float>& block, bool on, int type, float amountDb,
                  float bias, float toneHz, float mix)
    {
        if (! on)
        {
            bypass.process (block);
            return;
        }
        auto up = os->processSamplesUp (block);
        {
            const float levels = crushLevels (amountDb);
            const float b = bias * 0.8f;
            if (snap) { preSm.setCurrentAndTargetValue (dbToGain (amountDb)); mixSm.setCurrentAndTargetValue (mix); snap = false; }
            preSm.setTargetValue (dbToGain (amountDb));
            mixSm.setTargetValue (mix);
            const size_t nch = up.getNumChannels();
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const float pre = preSm.getNextValue(), m = mixSm.getNextValue();
                for (size_t ch = 0; ch < nch; ++ch)
                {
                    auto* d = up.getChannelPointer (ch);
                    const float x = d[i];
                    d[i] = x + m * (driveShape (type, x * pre, b, levels) - x);
                }
            }
        }
        os->processSamplesDown (block);

        // DC blocker (la asimetría y el rectificado generan DC) + filtro de tono
        const float R = 1.0f - (2.0f * kPi * 10.0f / sr);
        if (std::abs (toneHz - lastTone) > 0.5f)
        {
            lastTone = toneHz;
            auto c = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, juce::jmin (toneHz, 0.45f * sr), 0.707f);
            for (auto& f : tone) *f.coefficients = *c;
        }
        for (size_t ch = 0; ch < block.getNumChannels() && ch < 2; ++ch)
        {
            auto* d = block.getChannelPointer (ch);
            for (size_t i = 0; i < block.getNumSamples(); ++i)
            {
                const float x = d[i];
                const float y = x - dcX[ch] + R * dcY[ch];
                dcX[ch] = x; dcY[ch] = y;
                d[i] = tone[ch].processSample (y);
            }
        }
    }

private:
    float sr = 44100.0f, lastTone = -1.0f;
    int channels = 2;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    BypassDelay bypass;
    juce::SmoothedValue<float> preSm, mixSm;
    bool snap = true;
    std::array<juce::dsp::IIR::Filter<float>, 2> tone;
    std::array<float, 2> dcX {}, dcY {};
};

//==============================================================================
// FORMANT: 3 filtros pasa-banda que forman vocales A-E-I-O-U (bajo que "habla").
class Formant
{
public:
    void prepare (double sampleRate) { sr = (float) sampleRate; reset(); }
    void reset() { for (auto& c : f) for (auto& s : c) s.reset(); }

    // vowel: 0..4 por muestra (puede venir modulado por el LFO)
    void process (juce::dsp::AudioBlock<float>& block, const float* vowel, float res, float shiftSemis, float mix)
    {
        const auto& fr = vowelFreqs();
        const auto& gd = vowelGains();
        const float q = 3.0f + res * 17.0f;
        const float makeup = 1.5f + res * 2.5f;
        const float shift = std::pow (2.0f, shiftSemis / 12.0f);
        const int n = (int) block.getNumSamples();
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        std::array<float, 3> gains {};

        for (int i = 0; i < n; ++i)
        {
            if ((i & 15) == 0)
            {
                const float v = juce::jlimit (0.0f, 4.0f, vowel[i]);
                const int i0 = (int) v;
                const int i1 = juce::jmin (4, i0 + 1);
                const float t = v - (float) i0;
                for (int k = 0; k < 3; ++k)
                {
                    const float freq = (fr[i0][k] + t * (fr[i1][k] - fr[i0][k])) * shift;
                    gains[(size_t) k] = dbToGain (gd[i0][k] + t * (gd[i1][k] - gd[i0][k]));
                    for (int ch = 0; ch < nch; ++ch)
                        f[(size_t) ch][(size_t) k].set (freq, q, sr);
                }
            }
            for (int ch = 0; ch < nch; ++ch)
            {
                auto* d = block.getChannelPointer ((size_t) ch);
                const float x = d[i];
                float wet = 0;
                for (int k = 0; k < 3; ++k)
                    wet += gains[(size_t) k] * f[(size_t) ch][(size_t) k].bandpass (x);
                d[i] = x + mix * (wet * makeup - x);
            }
        }
    }

private:
    float sr = 44100.0f;
    std::array<std::array<Svf, 3>, 2> f;
};

//==============================================================================
// OTT-STYLE: compresión multibanda (3 bandas) hacia ARRIBA y hacia ABAJO.
class Ott
{
public:
    void prepare (double sampleRate, int maxBlock, int numCh)
    {
        sr = (float) sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, (juce::uint32) numCh };
        for (auto* f : { &x1, &x2, &ap })
            f->prepare (spec);
        x1.setCutoffFrequency (88.3f);
        x2.setCutoffFrequency (2500.0f);
        ap.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        ap.setCutoffFrequency (2500.0f);
        reset();
    }

    void reset()
    {
        x1.reset(); x2.reset(); ap.reset();
        env.fill (0);
        envB.fill (0);
        pre.fill (0);
        grDb.fill (0);
        gCur.fill (1.0f);
        gStep.fill (0);
        subCount = 0;
        depthSm.reset (sr, 0.02);
        outSm.reset (sr, 0.02);
        depthSm.setCurrentAndTargetValue (0.0f);
        outSm.setCurrentAndTargetValue (1.0f);
    }

    float getBandGainDb (int b) const { return grDb[(size_t) b]; }

    // Valores del preset "OTT" de Multiband Dynamics (Ableton Live):
    //  cruces 88.3 Hz / 2.5 kHz, +5.2 dB de entrada por banda, Above 66.7:1 (graves, medios) e inf:1 (agudos),
    //  Below 4:1 hacia arriba, salida +10.3 / +5.7 / +10.3 dB, detección RMS.
    //  Umbrales: valores difundidos por la comunidad (no figuran en el manual).
    void process (juce::dsp::AudioBlock<float>& block, float depth, float timePct, float up, float down, float outDb)
    {
        static const float att[3]   = { 0.0478f, 0.0224f, 0.0135f };
        static const float rel[3]   = { 0.282f, 0.282f, 0.132f };
        static const float aboveT[3] = { -33.8f, -30.2f, -35.5f };
        static const float aboveR[3] = { 66.7f, 66.7f, 1.0e6f };
        static const float belowT[3] = { -40.8f, -41.8f, -40.8f };
        constexpr float belowR = 4.0f, maxBoost = 36.0f;
        static const float outBand[3] = { 10.3f, 5.7f, 10.3f };
        const float inG = dbToGain (5.2f);

        depthSm.setTargetValue (depth);           // Depth y Salida suavizados (girar perillas sin raspado)
        outSm.setTargetValue (dbToGain (outDb));
        const float tScale = juce::jmax (0.05f, timePct / 100.0f);
        // Above (hacia abajo): tiempos del preset. Below (hacia arriba): detector propio y más rápido,
        // para que la subida de las colas y detalles se note en cada nota (como en Ableton, que separa
        // los tiempos de Above y Below).
        std::array<float, 3> aC {}, rC {}, aB {}, rB {}, bandOut {}, preC {};
        static const float preT[3] = { 0.010f, 0.0f, 0.0f }; // solo en graves (medios y agudos sin cambio)
        for (int b = 0; b < 3; ++b)
        {
            aC[(size_t) b] = 1.0f - std::exp (-1.0f / (att[b] * tScale * sr));
            rC[(size_t) b] = 1.0f - std::exp (-1.0f / (rel[b] * tScale * sr));
            static const float belowAtt[3] = { 0.012f, 0.005f, 0.002f }; // más lento en graves: no sigue la forma de onda del sub
            aB[(size_t) b] = 1.0f - std::exp (-1.0f / (belowAtt[b] * tScale * sr));
            rB[(size_t) b] = 1.0f - std::exp (-1.0f / (rel[b] * 0.12f * tScale * sr));  // baja rápido en la cola
            bandOut[(size_t) b] = dbToGain (outBand[b]);
            preC[(size_t) b] = preT[b] > 0.0f ? 1.0f - std::exp (-1.0f / (preT[b] * sr)) : 1.0f;
        }
        const int n = (int) block.getNumSamples();
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        float bands[2][3];
        std::array<float, 3> lastGr {};

        constexpr int sub = 1; // cada muestra: con el detector rápido de Below, calcular menos seguido deja pasar picos (probado)
        for (int i = 0; i < n; ++i)
        {
            std::array<float, 3> pow2 {};
            for (int ch = 0; ch < nch; ++ch)
            {
                const float x = block.getSample (ch, i);
                float lo, rest, mid, hi;
                x1.processSample (ch, x, lo, rest);
                lo = ap.processSample (ch, lo);
                x2.processSample (ch, rest, mid, hi);
                bands[ch][0] = lo; bands[ch][1] = mid; bands[ch][2] = hi;
                for (int b = 0; b < 3; ++b)
                {
                    const float v = bands[ch][b] * inG;
                    pow2[(size_t) b] += v * v / (float) nch; // RMS (estéreo enlazado)
                }
            }

            for (int b = 0; b < 3; ++b)
            {
                auto& e = env[(size_t) b];
                auto& eb = envB[(size_t) b];
                // Pre-suavizado de la potencia: quita la ondulación al doble de la frecuencia (el detector
                // no "sigue" la onda de un bajo grave y no lo distorsiona)
                pre[(size_t) b] += preC[(size_t) b] * (pow2[(size_t) b] - pre[(size_t) b]);
                const float p = pre[(size_t) b];
                e += (p > e ? aC[(size_t) b] : rC[(size_t) b]) * (p - e);
                eb += (p > eb ? aB[(size_t) b] : rB[(size_t) b]) * (p - eb);
            }

            if (subCount <= 0)
            {
                subCount = sub;
                for (int b = 0; b < 3; ++b)
                {
                    const float lvl = 10.0f * std::log10 (std::max (env[(size_t) b], 1.0e-20f));
                    const float lvlB = 10.0f * std::log10 (std::max (envB[(size_t) b], 1.0e-20f));
                    float gdB = 0.0f;
                    if (lvl > aboveT[b])
                        gdB -= (lvl - aboveT[b]) * (1.0f - 1.0f / aboveR[b]) * down;     // compresión hacia abajo
                    if (lvlB < belowT[b])
                    {
                        float boost = juce::jmin ((belowT[b] - lvlB) * (1.0f - 1.0f / belowR), maxBoost) * up; // hacia arriba
                        boost *= juce::jlimit (0.0f, 1.0f, (lvlB + 110.0f) / 20.0f);      // no subir el silencio digital
                        gdB += boost;
                    }
                    const float target = inG * dbToGain (gdB) * bandOut[(size_t) b];
                    gStep[(size_t) b] = (target - gCur[(size_t) b]) / (float) sub;
                    lastGr[(size_t) b] = gdB;
                }
            }
            --subCount;
            for (int b = 0; b < 3; ++b)
                gCur[(size_t) b] += gStep[(size_t) b];

            const float dep = depthSm.getNextValue(), outG = outSm.getNextValue();
            for (int ch = 0; ch < nch; ++ch)
            {
                const float dry = bands[ch][0] + bands[ch][1] + bands[ch][2];
                const float wet = bands[ch][0] * gCur[0] + bands[ch][1] * gCur[1] + bands[ch][2] * gCur[2];
                block.setSample (ch, i, (dry + dep * (wet - dry)) * outG);
            }
        }
        grDb = lastGr;
    }

private:
    float sr = 44100.0f;
    juce::dsp::LinkwitzRileyFilter<float> x1, x2, ap;
    std::array<float, 3> env {}, envB {}, pre {}, grDb {}, gCur { 1.0f, 1.0f, 1.0f }, gStep {};
    int subCount = 0;
    juce::SmoothedValue<float> depthSm, outSm;
};

//==============================================================================
// DISPERSOR: cadena de filtros all-pass (rotación de fase, tipo Disperser).
class Disperser
{
public:
    static constexpr int maxStages = 32;

    void prepare (double sampleRate) { sr = (float) sampleRate; reset(); }
    void reset() { for (auto& s : z) s.fill (0); }

    void process (juce::dsp::AudioBlock<float>& block, int stages, float freq, float q)
    {
        stages = juce::jlimit (0, maxStages, stages);
        if (stages == 0) return;
        const float w0 = 2.0f * kPi * juce::jlimit (20.0f, 0.45f * sr, freq) / sr;
        const float alpha = std::sin (w0) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        const float b0 = (1.0f - alpha) / a0, b1 = (-2.0f * std::cos (w0)) / a0, b2 = 1.0f; // b2 = a0/a0
        const float a1 = b1, a2 = b0;
        const int n = (int) block.getNumSamples();
        const int nch = juce::jmin (2, (int) block.getNumChannels());

        for (int ch = 0; ch < nch; ++ch)
        {
            auto* d = block.getChannelPointer ((size_t) ch);
            for (int i = 0; i < n; ++i)
            {
                float x = d[i];
                for (int s = 0; s < stages; ++s)
                {
                    auto& st = z[(size_t) (s * 2 + ch)];
                    const float y = b0 * x + st[0];
                    st[0] = b1 * x - a1 * y + st[1];
                    st[1] = b2 * x - a2 * y;
                    x = y;
                }
                d[i] = x;
            }
        }
    }

private:
    float sr = 44100.0f;
    std::array<std::array<float, 2>, maxStages * 2> z {};
};

//==============================================================================
// CLIPPER: recorte suave/duro con sobremuestreo x4 (tipo StandardCLIP / KClip).
class Clipper
{
public:
    void prepare (int maxBlock, int numCh)
    {
        os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numCh, 2,
                juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true); // IIR: mismo control de aliasing, mucho menos cálculo y latencia
        os->initProcessing ((size_t) maxBlock);
        bypass.prepare (latency());
    }
    void setSampleRate (double sampleRate)
    {
        for (auto* sm : { &gSm, &cSm })
            sm->reset (sampleRate * 4.0, 0.02);
        snap = true;
    }
    int latency() const { return os ? (int) std::round (os->getLatencyInSamples()) : 0; }
    void reset() { resetWet(); bypass.reset(); }
    void resetWet() { if (os) os->reset(); snap = true; }

    void process (juce::dsp::AudioBlock<float>& block, bool on, float driveDb, float ceilingDb, float soft)
    {
        if (! on)
        {
            bypass.process (block);
            return;
        }
        auto up = os->processSamplesUp (block);
        {
            if (snap) { gSm.setCurrentAndTargetValue (dbToGain (driveDb)); cSm.setCurrentAndTargetValue (dbToGain (ceilingDb)); snap = false; }
            gSm.setTargetValue (dbToGain (driveDb));
            cSm.setTargetValue (dbToGain (ceilingDb));
            const float softK = 1.0f - juce::jlimit (0.0f, 0.95f, soft);
            const size_t nch = up.getNumChannels();
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const float g = gSm.getNextValue(), c = cSm.getNextValue(), k = c * softK;
                for (size_t ch = 0; ch < nch; ++ch)
                {
                    auto* d = up.getChannelPointer (ch);
                    d[i] = clipShape (d[i] * g, c, k);
                }
            }
        }
        os->processSamplesDown (block);
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    BypassDelay bypass;
    juce::SmoothedValue<float> gSm, cSm;
    bool snap = true;
};

//==============================================================================
// LIMITER: limitador de picos con lookahead de 1.5 ms (tipo Pro-L).
class Limiter
{
public:
    void prepare (double sampleRate, int numCh)
    {
        sr = (float) sampleRate;
        look = juce::jmax (1, (int) std::round (0.0015 * sampleRate));
        channels = juce::jmin (2, numCh);
        for (auto& b : buf) b.assign ((size_t) look + 1, 0.0f);
        peaks.assign ((size_t) look + 1, 0.0f);
        reset();
    }
    int latency() const { return look; }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        std::fill (peaks.begin(), peaks.end(), 0.0f);
        pos = 0; gain = 1.0f; minGain = 1.0f; hold = 0;
        preSm.reset (sr, 0.02);
        preSm.setCurrentAndTargetValue (1.0f);
    }
    float takeMinGain() { const float m = minGain; minGain = 1.0f; return m; }

    // amountFrom / amountTo: 0 = apagado, 1 = encendido (permite fundidos sin clics al encender/apagar)
    void process (juce::dsp::AudioBlock<float>& block, float amountFrom, float amountTo, float driveDb, float releaseMs, float ceilingDb)
    {
        preSm.setTargetValue (dbToGain (driveDb));
        const float ceil = dbToGain (ceilingDb);
        const float attC = 1.0f - std::exp (-5.0f / (float) look);
        const float relC = 1.0f - std::exp (-1.0f / (juce::jmax (1.0f, releaseMs) * 0.001f * sr));
        const int holdSamples = (int) (0.025f * sr); // 25 ms de retención: cubre medio ciclo hasta 20 Hz, no "respira" con el bajo
        const int n = (int) block.getNumSamples();
        const int size = look + 1;
        const int nch = juce::jmin (channels, (int) block.getNumChannels());
        const bool active = amountFrom > 0.0f || amountTo > 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const float amt = amountFrom + (amountTo - amountFrom) * (float) (i + 1) / (float) n;
            const float preRaw = preSm.getNextValue();
            const float pre = 1.0f + amt * (preRaw - 1.0f);
            float pk = 0;
            for (int ch = 0; ch < nch; ++ch)
            {
                const float x = block.getSample (ch, i) * pre;
                buf[(size_t) ch][(size_t) pos] = x;
                pk = juce::jmax (pk, std::abs (x));
            }
            peaks[(size_t) pos] = pk;
            const int outPos = (pos + 1) % size; // muestra más antigua = salida retrasada
            pos = outPos;

            float g = 1.0f;
            if (active)
            {
                float mx = 0;
                for (float p : peaks) mx = juce::jmax (mx, p);
                const float target = mx > ceil ? ceil / mx : 1.0f;
                if (target < gain)
                {
                    gain += attC * (target - gain);
                    hold = holdSamples;
                }
                else if (hold > 0)
                    --hold;
                else
                    gain += relC * (target - gain);
                g = 1.0f + amt * (gain - 1.0f);
                minGain = juce::jmin (minGain, g);
            }
            for (int ch = 0; ch < nch; ++ch)
            {
                float y = buf[(size_t) ch][(size_t) outPos] * g;
                if (amt > 0.999f) y = juce::jlimit (-ceil, ceil, y); // seguridad final
                block.setSample (ch, i, y);
            }
        }
    }

private:
    float sr = 44100.0f, gain = 1.0f, minGain = 1.0f;
    int look = 64, channels = 2, pos = 0, hold = 0;
    juce::SmoothedValue<float> preSm;
    std::array<std::vector<float>, 2> buf;
    std::vector<float> peaks;
};

//==============================================================================
// MULTIBANDA POR MÓDULO: divide en graves / medios / altos (Linkwitz-Riley 24 dB/oct).
// Las bandas encendidas se juntan en "sel" y el efecto las procesa UNA sola vez;
// las apagadas quedan en el bloque original y pasan limpias (luego se alinean en latencia).
class Crossover3
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        sel.setSize (2, maxBlock);
        lastF1 = lastF2 = -1.0f;
        reset();
    }

    void reset()
    {
        for (auto* f : { &lp1, &hp1, &lp2, &hp2, &apLp, &apHp })
            for (auto& ch : f->z) for (auto& st : ch) st = { 0.0, 0.0 };
    }

    // Deja en "block" las bandas apagadas y devuelve un bloque con la suma de las encendidas
    juce::dsp::AudioBlock<float> split (juce::dsp::AudioBlock<float>& block, float f1, float f2, const bool on[3])
    {
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        f1 = juce::jlimit (20.0f, 18000.0f, f1);
        f2 = juce::jlimit (f1 * 1.25f, 20000.0f, f2);
        // acercarse al valor nuevo en pasos (arrastrar una división no hace clics)
        auto glide = [] (float cur, float target) { return cur < 0 ? target : (std::abs (target - cur) < 0.5f ? target : cur + 0.3f * (target - cur)); };
        f1 = glide (lastF1, f1);
        f2 = glide (lastF2, f2);
        if (f1 != lastF1) { lastF1 = f1; lp1.design (f1, sr, false); hp1.design (f1, sr, true); }
        if (f2 != lastF2) { lastF2 = f2; lp2.design (f2, sr, false); hp2.design (f2, sr, true); apLp.design (f2, sr, false); apHp.design (f2, sr, true); }
        for (int ch = 0; ch < nch; ++ch)
        {
            float* x = block.getChannelPointer ((size_t) ch);
            float* s = sel.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const double in = x[i];
                double lo = lp1.process (ch, in), rest = hp1.process (ch, in);
                lo = apLp.process (ch, lo) + apHp.process (ch, lo); // misma rotación de fase que sufre el resto en f2
                const double mid = lp2.process (ch, rest), hi = hp2.process (ch, rest);
                const double picked = (on[0] ? lo : 0.0) + (on[1] ? mid : 0.0) + (on[2] ? hi : 0.0);
                s[i] = (float) picked;
                x[i] = (float) (lo + mid + hi - picked);
            }
        }
        return juce::dsp::AudioBlock<float> (sel.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
    }

private:
    // Linkwitz-Riley de 8º orden (48 dB/oct) = Butterworth de 4º orden al cuadrado: 4 secciones biquad
    struct LR8
    {
        struct C { double b0, b1, b2, a1, a2; };
        std::array<C, 4> c {};
        std::array<std::array<std::array<double, 2>, 4>, 2> z {};

        void design (double f, double fs, bool high)
        {
            static const double qs[4] { 0.54119610, 1.30656296, 0.54119610, 1.30656296 };
            const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, 0.45 * fs, f) / fs;
            const double cw = std::cos (w0), sw = std::sin (w0);
            for (int k = 0; k < 4; ++k)
            {
                const double alpha = sw / (2.0 * qs[k]), a0 = 1.0 + alpha;
                const double b0 = high ? (1 + cw) / 2 : (1 - cw) / 2, b1 = high ? -(1 + cw) : 1 - cw;
                c[(size_t) k] = { b0 / a0, b1 / a0, b0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
            }
        }
        double process (int ch, double x)
        {
            for (int k = 0; k < 4; ++k)
            {
                auto& st = z[(size_t) ch][(size_t) k];
                const auto& q = c[(size_t) k];
                const double y = q.b0 * x + st[0];
                st[0] = q.b1 * x - q.a1 * y + st[1];
                st[1] = q.b2 * x - q.a2 * y;
                x = y;
            }
            return x;
        }
    };

    double sr = 44100.0;
    float lastF1 = -1.0f, lastF2 = -1.0f;
    LR8 lp1, hp1, lp2, hp2, apLp, apHp;
    juce::AudioBuffer<float> sel;
};

} // namespace bassdsp
