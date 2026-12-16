#pragma once

#include "BassDsp.h"

// REVERB con las funciones del Reverb de Ableton Live (implementación propia):
//  filtro de entrada (Lo Cut / Hi Cut) -> Predelay -> Reflexiones tempranas (Spin, Shape)
//  -> red de difusión (Diffusion, Scale) -> FDN de 4 / 8 / 16 líneas (Density) con Size y Decay,
//  shelf de agudos y graves dentro de la cola, Chorus, Freeze / Flat / Cut,
//  Stereo (0-120 grados), Reflect, Diffuse y Dry/Wet.
namespace rvb
{
constexpr int maxLines = 16;

struct Params
{
    bool freeze = false, flat = false, cut = false;
    int density = 2;                    // 0 = 4 líneas, 1 = 8, 2 = 16
    float decay = 2.0f, size = 0.55f, predelayMs = 12.0f, mix = 0.25f, widthDeg = 100.0f;
    float loCut = 150.0f, hiCut = 9000.0f;
    float hsFreq = 4500.0f, hsGainDb = -1.5f, lsFreq = 250.0f, lsGainDb = -0.5f;
    float reflectDb = 0.0f, diffuseDb = 0.0f, shape = 0.5f, spin = 0.3f, spinRate = 0.4f;
    float diffusion = 0.7f, scale = 0.5f, chorus = 0.2f, chorusRate = 0.6f;
};

// Línea de retardo con lectura fraccional (interpolación lineal)
struct Delay
{
    std::vector<float> buf;
    int w = 0, mask = 0;

    void prepare (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    float read (float delay) const
    {
        const float pos = (float) w - 1.0f - delay;
        const int i0 = (int) std::floor (pos);
        const float t = pos - (float) i0;
        const float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
        return a + t * (b - a);
    }
};

// Shelf de primer orden (para la caída dependiente de la frecuencia dentro de la cola)
struct Shelf
{
    float a = 0.0f, g = 1.0f, z = 0.0f;
    bool high = true;
    void set (float freq, float gainDb, float sr, bool isHigh)
    {
        high = isHigh;
        a = std::exp (-bassdsp::kPi * 2.0f * freq / sr);
        g = bassdsp::dbToGain (gainDb);
    }
    float process (float x)
    {
        z = x * (1.0f - a) + z * a;           // pasa-bajos de un polo
        return high ? z + g * (x - z)         // agudos atenuados por g
                    : g * z + (x - z);        // graves atenuados por g
    }
};

class Reverb
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        pre.prepare ((int) (0.3f * sr));
        er.prepare ((int) (0.12f * sr));
        for (auto& d : diff) d.prepare ((int) (0.04f * sr));
        for (auto& l : lines) l.prepare ((int) (0.25f * sr));
        reset();
    }

    void reset()
    {
        pre.clear(); er.clear();
        for (auto& d : diff) d.clear();
        for (auto& l : lines) l.clear();
        for (auto& s : hs) s.z = 0;
        for (auto& s : ls) s.z = 0;
        hpL = hpZ = lpZ = 0;
        spinPh = chorusPh = 0;
        mixSm.reset (sr, 0.02);
        mixSm.setCurrentAndTargetValue (0.0f);
        snap = true;
    }

    void process (juce::dsp::AudioBlock<float>& block, const Params& p)
    {
        const int nch = juce::jmin (2, (int) block.getNumChannels());
        const int n = (int) block.getNumSamples();
        const int N = p.density == 0 ? 4 : (p.density == 1 ? 8 : 16);
        const int step = maxLines / N;

        // Longitudes de la FDN (ms, números primos) escaladas por Size
        static const float baseMs[maxLines] { 31.3f, 37.9f, 41.1f, 45.7f, 52.3f, 57.1f, 61.9f, 67.3f,
                                               71.9f, 77.1f, 83.9f, 89.3f, 97.1f, 103.7f, 109.9f, 117.3f };
        const float sizeF = 0.25f + 1.6f * p.size;
        std::array<float, maxLines> len {}, g {};
        for (int k = 0; k < N; ++k)
        {
            const int i = k * step;
            len[(size_t) k] = baseMs[i] * sizeF * 0.001f * sr;
            g[(size_t) k] = p.freeze ? 1.0f : std::pow (10.0f, -3.0f * (len[(size_t) k] + 1.0f) / (juce::jmax (0.1f, p.decay) * 1.12f * sr)); // 1.12: compensa la pérdida de la interpolación
            hs[(size_t) k].set (p.hsFreq, p.freeze && p.flat ? 0.0f : p.hsGainDb, sr, true);
            ls[(size_t) k].set (p.lsFreq, p.freeze && p.flat ? 0.0f : p.lsGainDb, sr, false);
        }

        // Filtro de entrada: Lo Cut / Hi Cut de un polo
        const float hpA = std::exp (-2.0f * bassdsp::kPi * p.loCut / sr);
        const float lpA = std::exp (-2.0f * bassdsp::kPi * juce::jmin (p.hiCut, 0.45f * sr) / sr);
        const float preSamples = juce::jlimit (0.0f, 0.29f * sr, p.predelayMs * 0.001f * sr);

        // Reflexiones tempranas: 8 ecos por lado; Shape = qué tan rápido se apagan
        static const float erMs[8] { 3.1f, 5.3f, 7.9f, 11.3f, 15.7f, 19.9f, 25.1f, 31.7f };
        const float erScale = 0.4f + 1.6f * p.size;
        const float erFall = 0.92f - 0.6f * p.shape;
        const float reflect = bassdsp::dbToGain (p.reflectDb) * 0.45f;
        const float diffuseG = bassdsp::dbToGain (p.diffuseDb) * 0.9f / std::sqrt ((float) N);

        // Difusores (allpass) a la entrada de la cola: Diffusion = cuánto, Scale = tamaño del grano
        static const float diffMs[4] { 4.77f, 3.59f, 12.73f, 9.31f };
        const float dG = p.diffusion * 0.72f;
        const float dScale = 0.35f + 1.3f * p.scale;

        const float spinDepth = p.spin * 0.0008f * sr, chorusDepth = p.chorus * 0.0016f * sr;
        const float spinInc = 2.0f * bassdsp::kPi * p.spinRate / sr, chorusInc = 2.0f * bassdsp::kPi * p.chorusRate / sr;
        // Osciladores por rotación: en vez de 17 sin() por muestra, una multiplicación compleja por oscilador
        const float cS = std::cos (spinInc), sS = std::sin (spinInc), cC = std::cos (chorusInc), sC = std::sin (chorusInc);
        float spS = std::sin (spinPh), spC = std::cos (spinPh);
        std::array<float, maxLines> chS {}, chC {};
        for (int k = 0; k < N; ++k) { chS[(size_t) k] = std::sin (chorusPh + (float) k * 0.7f); chC[(size_t) k] = std::cos (chorusPh + (float) k * 0.7f); }
        const bool modOn = chorusDepth > 0.0f;
        const float inject = (p.freeze && p.cut) ? 0.0f : (p.freeze ? 0.35f : 1.0f);
        const float width = juce::jlimit (0.0f, 1.0f, p.widthDeg / 120.0f);

        float* L = block.getChannelPointer (0);
        float* R = nch > 1 ? block.getChannelPointer (1) : nullptr;
        std::array<float, maxLines> y {};
        if (snap) { mixSm.setCurrentAndTargetValue (p.mix); snap = false; }
        mixSm.setTargetValue (p.mix);

        for (int i = 0; i < n; ++i)
        {
            const float dryL = L[i], dryR = R != nullptr ? R[i] : dryL;
            float x = 0.5f * (dryL + dryR);

            // Filtro de entrada
            lpZ = x * (1.0f - lpA) + lpZ * lpA;
            hpZ = lpZ * (1.0f - hpA) + hpZ * hpA;
            x = lpZ - hpZ;

            pre.push (x);
            const float xp = pre.read (preSamples);
            er.push (xp);

            // Early reflections con modulación Spin
            const float sp = spinDepth * spS;
            { const float ns = spS * cS + spC * sS; spC = spC * cS - spS * sS; spS = ns; }
            float eL = 0, eR = 0, gk = 1.0f;
            for (int k = 0; k < 8; ++k)
            {
                const float t = erMs[k] * erScale * 0.001f * sr;
                eL += gk * er.read (t + sp);
                eR += gk * er.read (t * 1.13f + 1.7f - sp);
                gk *= erFall;
            }

            // Difusión de entrada (allpass en serie)
            float d = xp * inject;
            for (int k = 0; k < 4; ++k)
            {
                const float delay = diffMs[k] * dScale * 0.001f * sr;
                const float v = diff[(size_t) k].read (delay - 1.0f);
                const float u = d + dG * v;
                diff[(size_t) k].push (u);
                d = v - dG * u;
            }

            // FDN: leer, filtrar (shelves), aplicar caída, mezclar (Householder), reinyectar
            float sum = 0;
            for (int k = 0; k < N; ++k)
            {
                float mod = 0.0f;
                if (modOn)
                {
                    mod = chorusDepth * chS[(size_t) k];
                    const float ns = chS[(size_t) k] * cC + chC[(size_t) k] * sC;
                    chC[(size_t) k] = chC[(size_t) k] * cC - chS[(size_t) k] * sC;
                    chS[(size_t) k] = ns;
                }
                float v = lines[(size_t) k].read (len[(size_t) k] + mod);
                if (! (p.freeze && p.flat))
                {
                    if (p.hsGainDb < -0.01f) v = hs[(size_t) k].process (v); // shelf en 0 dB: no se procesa
                    if (p.lsGainDb < -0.01f) v = ls[(size_t) k].process (v);
                }
                v *= g[(size_t) k];
                y[(size_t) k] = v;
                sum += v;
            }
            const float hh = 2.0f / (float) N * sum;
            float oL = 0, oR = 0;
            for (int k = 0; k < N; ++k)
            {
                float w = y[(size_t) k] - hh + d * ((k & 1) ? -1.0f : 1.0f) * 0.5f;
                if (p.freeze) w = std::tanh (w); // seguridad con Freeze (sin pérdidas)
                lines[(size_t) k].push (w);
                oL += y[(size_t) k] * (((k >> 1) & 1) ? -1.0f : 1.0f);
                oR += y[(size_t) k] * ((((k + 1) >> 1) & 1) ? -1.0f : 1.0f);
            }

            float wL = reflect * eL + diffuseG * oL;
            float wR = reflect * eR + diffuseG * oR;
            // Stereo: 120 grados = canales independientes, 0 = mono
            const float m = 0.5f * (wL + wR), s = 0.5f * (wL - wR) * width;
            wL = m + s; wR = m - s;

            const float mx = mixSm.getNextValue();
            L[i] = dryL + mx * (wL - dryL);
            if (R != nullptr) R[i] = dryR + mx * (wR - dryR);

        }
        // fase exacta al final del bloque (evita que la rotación acumule error)
        spinPh = std::fmod (spinPh + spinInc * (float) n, 6.2831853f);
        chorusPh = std::fmod (chorusPh + chorusInc * (float) n, 6.2831853f);
    }

private:
    float sr = 44100.0f;
    Delay pre, er;
    std::array<Delay, 4> diff;
    std::array<Delay, maxLines> lines;
    std::array<Shelf, maxLines> hs, ls;
    float hpL = 0, hpZ = 0, lpZ = 0, spinPh = 0, chorusPh = 0;
    juce::SmoothedValue<float> mixSm;
    bool snap = true;
};

} // namespace rvb
