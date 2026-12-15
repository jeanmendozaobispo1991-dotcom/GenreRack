// Prueba offline: pasa un bajo de sierra + kick por cada preset y revisa niveles,
// NaN, techo del limitador y transparencia del preset Init.
#include "../Source/PluginEditor.h"

using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<AudioProcessor> base (createPluginFilter());
    auto& proc = dynamic_cast<BassRackProcessor&> (*base);

    if (argc > 1 && String (argv[1]) == "--snap")
    {
        proc.prepareToPlay (48000.0, 512);
        proc.setCurrentProgram (argc > 3 ? std::atoi (argv[3]) : 3);
        std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (1320, 900);
        // Llenar el analizador con audio de prueba para que el gráfico tenga contenido
        AudioBuffer<float> b (4, 512);
        MidiBuffer m;
        for (int blk = 0; blk < 40; ++blk)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double t = (blk * 512 + i) / 48000.0;
                double v = 0;
                for (int h = 1; h < 120; ++h) v += std::sin (2.0 * MathConstants<double>::pi * 55.0 * h * t) / h;
                for (int ch = 0; ch < 4; ++ch) b.setSample (ch, i, (float) (0.25 * v));
            }
            proc.processBlock (b, m);
        }
        if (argc > 4 && String (argv[4]) == "eq")
        {
            // Configuración de ejemplo para ver el EQ: corte 48 dB, shelf, campana, notch
            auto set = [&proc] (const char* pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
            set ("eqOn", 1); set ("eqA1On", 1); set ("eqA1Freq", 35); set ("eqA2Gain", 3.5f);
            set ("eqA4Gain", -5); set ("eqA4Q", 3); set ("eqA5Type", 4); set ("eqA5Freq", 1600); set ("eqA5Q", 6);
            set ("eqA7Gain", 2.5f); set ("eqA8On", 1); set ("eqA8Type", 7); set ("eqA8Freq", 14000);
            for (auto* c : ed->getChildren())
                for (auto* cc : c->getChildren())
                    if (auto* v = dynamic_cast<ui::EqEightView*> (cc)) v->setVisible (true);
        }
        MessageManager::getInstance()->runDispatchLoopUntil (400); // deja correr el timer de la interfaz
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        File out (argv[2]);
        out.deleteFile();
        FileOutputStream os (out);
        PNGImageFormat().writeImageToStream (img, os);
        std::printf ("snapshot %dx%d\n", img.getWidth(), img.getHeight());
        return 0;
    }

    auto layout = proc.getBusesLayout();
    if (layout.inputBuses.size() > 1)
        layout.inputBuses.getReference (1) = AudioChannelSet::stereo();
    const bool scOk = proc.setBusesLayout (layout);

    const double sr = argc > 1 ? std::atof (argv[1]) : 48000.0;
    const int block = argc > 2 ? std::atoi (argv[2]) : 512;          // tamaño que manda el host
    const int prepBlock = argc > 3 ? std::atoi (argv[3]) : block;    // tamaño anunciado en prepare
    const int seconds = 4, total = (int) sr * seconds;
    proc.setRateAndBufferSizeDetails (sr, prepBlock);
    proc.prepareToPlay (sr, prepBlock);
    const int latency = proc.getLatencySamples();
    std::printf ("Sidechain bus: %s  Latencia: %d muestras (%.2f ms)\n", scOk ? "si" : "no", latency,
                 1000.0 * latency / sr);

    // Señal de prueba
    std::vector<float> bass ((size_t) total), kick ((size_t) total);
    const double beat = 60.0 / 140.0;
    for (int i = 0; i < total; ++i)
    {
        const double t = i / sr;
        double saw = 0; // sierra limitada en banda (armonicos hasta 15 kHz)
        for (int h = 1; h * 55.0 < 15000.0; ++h)
            saw += std::sin (2.0 * MathConstants<double>::pi * 55.0 * h * t) / h;
        bass[(size_t) i] = (float) (0.45 * 0.6 * saw);
        const double kt = std::fmod (t, beat);
        kick[(size_t) i] = (float) (0.8 * std::exp (-kt * 18.0) * std::sin (2.0 * MathConstants<double>::pi * (50.0 + 120.0 * std::exp (-kt * 30.0)) * kt));
    }

    const int nCh = proc.getTotalNumInputChannels();
    bool allOk = true;
    for (int pIdx = 0; pIdx < proc.getNumPrograms(); ++pIdx)
    {
        proc.setCurrentProgram (pIdx);
        proc.prepareToPlay (sr, prepBlock); // resetea estados
        AudioBuffer<float> buf (jmax (2, nCh), block);
        MidiBuffer midi;
        double sumSq = 0;
        float peak = 0, nullErr = 0;
        bool nan = false;
        std::vector<float> out ((size_t) total);

        for (int start = 0; start < total; start += block)
        {
            const int n = jmin (block, total - start);
            buf.setSize (buf.getNumChannels(), n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                const float x = bass[(size_t) (start + i)] + kick[(size_t) (start + i)];
                buf.setSample (0, i, x);
                buf.setSample (1, i, x);
                for (int ch = 2; ch < buf.getNumChannels(); ++ch)
                    buf.setSample (ch, i, kick[(size_t) (start + i)]);
            }
            proc.processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
            {
                const float y = buf.getSample (0, i);
                if (! std::isfinite (y)) nan = true;
                out[(size_t) (start + i)] = y;
                if (start + i > (int) sr / 2) // ignorar el arranque
                {
                    peak = jmax (peak, std::abs (y));
                    sumSq += (double) y * y;
                }
            }
        }
        if (pIdx == 0)
            for (int lag = latency - 4; lag <= latency + 4; ++lag)
            {
                float e = 0;
                for (int i = lag + 2000; i < total; ++i)
                    e = jmax (e, std::abs (out[(size_t) i] - bass[(size_t) (i - lag)] - kick[(size_t) (i - lag)]));
                std::printf ("   lag %d -> error %.2f dB\n", lag, Decibels::gainToDecibels (e));
            }
        if (pIdx == 0)
            for (int i = latency + 2000; i < total; ++i)
            {
                const float x = bass[(size_t) (i - latency)] + kick[(size_t) (i - latency)];
                nullErr = jmax (nullErr, std::abs (out[(size_t) i] - x));
            }

        const double rms = std::sqrt (sumSq / (total - sr / 2));
        const bool limOn = proc.apvts.getRawParameterValue ("limOn")->load() > 0.5f;
        const float ceil = proc.apvts.getRawParameterValue ("limCeiling")->load();
        const bool ceilOk = ! limOn || Decibels::gainToDecibels (peak) <= ceil + 0.05f;
        const bool ok = ! nan && ceilOk && peak > 1.0e-4f;
        allOk &= ok;
        std::printf ("%-34s pico %6.2f dBFS  RMS %6.2f dB  %s%s%s\n", proc.getProgramName (pIdx).toRawUTF8(),
                     Decibels::gainToDecibels (peak), Decibels::gainToDecibels ((float) rms),
                     nan ? "NaN! " : "", ceilOk ? "" : "SUPERA TECHO! ", ok ? "OK" : "FALLO");
        if (pIdx == 0)
            std::printf ("   Init vs entrada (null test): error max %.2f dB\n", Decibels::gainToDecibels (nullErr));
    }
    // ---- Precisión del EQ de 8 bandas ----
    auto measure = [&] (std::function<void()> setup, float freq, bool stereoDiff) -> float
    {
        proc.setCurrentProgram (0);
        setup();
        proc.prepareToPlay (sr, prepBlock);
        AudioBuffer<float> b (jmax (2, nCh), block);
        MidiBuffer m;
        double inSq = 0, outSq = 0;
        long idx = 0;
        for (int start = 0; start < (int) sr * 2; start += block)
        {
            for (int i = 0; i < block; ++i, ++idx)
            {
                const float x = 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * freq * idx / sr);
                b.setSample (0, i, x);
                b.setSample (1, i, stereoDiff ? -x : x);
                for (int ch = 2; ch < b.getNumChannels(); ++ch) b.setSample (ch, i, 0.0f);
                if (start > (int) sr) inSq += (double) x * x;
            }
            proc.processBlock (b, m);
            if (start > (int) sr)
                for (int i = 0; i < block; ++i) outSq += (double) b.getSample (0, i) * b.getSample (0, i);
        }
        return (float) (10.0 * std::log10 (outSq / inSq));
    };
    auto set = [&proc] (const char* pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    struct EqCase { const char* name; std::function<void()> setup; float freq; bool diff; float expect; float tol; };
    std::vector<EqCase> cases {
        { "Campana +6 dB en 1 kHz", [&] { set ("eqOn", 1); set ("eqAdaptQ", 0); set ("eqA5Gain", 6); }, 1000.0f, false, 6.0f, 0.2f },
        { "Campana +6 dB con oversampling", [&] { set ("eqOn", 1); set ("eqAdaptQ", 0); set ("eqA5Gain", 6); set ("eqOversample", 1); }, 1000.0f, false, 6.0f, 0.2f },
        { "Scale 50 % -> +3 dB", [&] { set ("eqOn", 1); set ("eqAdaptQ", 0); set ("eqA5Gain", 6); set ("eqScale", 50); }, 1000.0f, false, 3.0f, 0.2f },
        { "Low cut 48 en 100 Hz, tono 50 Hz", [&] { set ("eqOn", 1); set ("eqA1On", 1); set ("eqA1Freq", 100); }, 50.0f, false, -48.2f, 1.0f },
        { "Low cut 12 en 100 Hz, tono 50 Hz", [&] { set ("eqOn", 1); set ("eqA1On", 1); set ("eqA1Type", 1); set ("eqA1Freq", 100); }, 50.0f, false, -12.3f, 0.6f },
        { "Notch en 1 kHz", [&] { set ("eqOn", 1); set ("eqA5Type", 4); }, 1000.0f, false, -40.0f, 40.0f },
        { "M/S: +6 dB solo Side, senal mono", [&] { set ("eqOn", 1); set ("eqAdaptQ", 0); set ("eqMode", 2); set ("eqB5Gain", 6); }, 1000.0f, false, 0.0f, 0.05f },
        { "M/S: +6 dB solo Side, senal Side", [&] { set ("eqOn", 1); set ("eqAdaptQ", 0); set ("eqMode", 2); set ("eqB5Gain", 6); }, 1000.0f, true, 6.0f, 0.2f },
        { "EQ Gain -3 dB", [&] { set ("eqOn", 1); set ("eqGain", -3); }, 440.0f, false, -3.0f, 0.05f },
    };
    std::printf ("\nEQ de 8 bandas:\n");
    for (auto& c : cases)
    {
        const float got = measure (c.setup, c.freq, c.diff);
        const bool ok = c.expect <= -39.0f ? got <= -30.0f : std::abs (got - c.expect) <= c.tol;
        allOk &= ok;
        std::printf ("  %-36s esperado %6.1f dB  medido %6.2f dB  %s\n", c.name, c.expect, got, ok ? "OK" : "FALLO");
    }

    std::printf (allOk ? "\nTODO OK\n" : "\nHAY FALLOS\n");
    return allOk ? 0 : 1;
}
