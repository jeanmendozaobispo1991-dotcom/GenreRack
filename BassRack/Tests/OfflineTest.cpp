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

    // ---- Multibanda por módulo ----
    std::printf ("\nMultibanda por modulo:\n");
    struct MbCase { const char* name; std::function<void()> setup; float freq; std::function<bool (float)> ok; const char* expect; };
    auto drvBase = [&] { set ("drvOn", 1); set ("drvType", 1); set ("drvAmount", 30); };
    std::vector<MbCase> mbCases {
        { "Drive Duro 30 dB sin MB, 60 Hz", [&] { drvBase(); }, 60.0f, [] (float g) { return g > 6.0f; }, "> +6 dB (distorsiona)" },
        { "Drive MB graves OFF, 60 Hz", [&] { drvBase(); set ("drvMb", 1); set ("drvB1", 0); }, 60.0f, [] (float g) { return std::abs (g) < 0.3f; }, "0 dB (limpio)" },
        { "Drive MB graves OFF, 1 kHz", [&] { drvBase(); set ("drvMb", 1); set ("drvB1", 0); }, 1000.0f, [] (float g) { return g > 6.0f; }, "> +6 dB (distorsiona)" },
        { "Drive MB, Mix 0, tono en el cruce 200 Hz", [&] { drvBase(); set ("drvMix", 0); set ("drvMb", 1); set ("drvB1", 0); }, 200.0f, [] (float g) { return std::abs (g) < 0.1f; }, "0 dB (sin cancelacion)" },
        { "Drive MB, Mix 0, tono en el cruce 2.5 kHz", [&] { drvBase(); set ("drvMix", 0); set ("drvMb", 1); set ("drvB3", 0); }, 2500.0f, [] (float g) { return std::abs (g) < 0.1f; }, "0 dB (sin cancelacion)" },
        { "Drive MB 3 bandas OFF, 200 Hz", [&] { drvBase(); set ("drvMb", 1); set ("drvB1", 0); set ("drvB2", 0); set ("drvB3", 0); }, 200.0f, [] (float g) { return std::abs (g) < 0.1f; }, "0 dB (todo limpio)" },
        { "Clipper MB solo graves, 1 kHz", [&] { set ("clipOn", 1); set ("clipDrive", 18); set ("clipMb", 1); set ("clipB2", 0); set ("clipB3", 0); }, 1000.0f, [] (float g) { return std::abs (g) < 0.3f; }, "0 dB (no lo toca)" },
        { "Clipper MB solo graves, 60 Hz", [&] { set ("clipOn", 1); set ("clipDrive", 18); set ("clipMb", 1); set ("clipB2", 0); set ("clipB3", 0); }, 60.0f, [] (float g) { return g > 3.0f; }, "> +3 dB (recorta)" },
        { "OTT MB graves OFF, 60 Hz", [&] { set ("ottOn", 1); set ("ottDepth", 100); set ("ottMb", 1); set ("ottB1", 0); }, 60.0f, [] (float g) { return std::abs (g) < 0.3f; }, "0 dB (no lo toca)" },
    };
    for (auto& c : mbCases)
    {
        const float got = measure (c.setup, c.freq, false);
        const bool ok = c.ok (got);
        allOk &= ok;
        std::printf ("  %-42s %+7.2f dB  esperado %-24s %s\n", c.name, got, c.expect, ok ? "OK" : "FALLO");
    }

    // ---- Audition: campana en 1 kHz, se escucha solo esa zona ----
    {
        auto withAudition = [&] (float f) { return measure ([&] { set ("eqOn", 1); set ("eqA5Gain", 6); proc.eqAudition.store (4); }, f, false); };
        const float at1k = withAudition (1000.0f), at100 = withAudition (100.0f);
        proc.eqAudition.store (-1);
        const bool ok = std::abs (at1k) < 0.5f && at100 < -15.0f;
        allOk &= ok;
        std::printf ("  %-36s 1 kHz %6.2f dB  100 Hz %6.2f dB  %s\n", "Audition banda 5 (campana 1 kHz)", at1k, at100, ok ? "OK" : "FALLO");
    }

    // ---- Precisión en agudos: EQ nuevo (hibrido) vs RBJ clasico, frente al analogico ideal ----
    std::printf ("\nPrecision en agudos a %.0f Hz (error maximo vs filtro analogico, 20 Hz - 20 kHz):\n", sr);
    struct Acc { const char* name; int type; float f, g, q; };
    float worstOld = 0, worstNew = 0;
    for (auto& a : std::vector<Acc> { { "Campana +6 dB 10 kHz Q1", eq8::peak, 10000, 6, 1 }, { "Campana +6 dB 15 kHz Q1", eq8::peak, 15000, 6, 1 },
                                      { "Campana -9 dB 12 kHz Q2", eq8::peak, 12000, -9, 2 }, { "High shelf +6 dB 10 kHz", eq8::highShelf, 10000, 6, 0.71f },
                                      { "Low shelf +6 dB 8 kHz", eq8::lowShelf, 8000, 6, 0.71f }, { "High cut 12 en 12 kHz", eq8::highCut12, 12000, 0, 0.71f },
                                      { "Low cut 12 en 10 kHz Q2", eq8::lowCut12, 10000, 0, 2 } })
    {
        const auto kind = a.type == eq8::peak ? eq8::Rbj::peak : a.type == eq8::highShelf ? eq8::Rbj::highShelf
                        : a.type == eq8::lowShelf ? eq8::Rbj::lowShelf : a.type == eq8::highCut12 ? eq8::Rbj::lp : eq8::Rbj::hp;
        const auto proto = eq8::analogProto (kind, a.q, a.g);
        const float eOld = (float) eq8::designError (eq8::rbj (kind, a.f, a.q, a.g, sr), proto, a.f, sr);
        const float eNew = (float) eq8::designError (eq8::design (a.type, a.f, a.g, a.q, false, sr).s[0], proto, a.f, sr);
        worstOld = jmax (worstOld, eOld); worstNew = jmax (worstNew, eNew);
        std::printf ("  %-30s antes %5.2f dB   ahora %5.2f dB\n", a.name, eOld, eNew);
    }
    allOk &= worstNew <= worstOld;

    // ---- CPU: 8 bandas encendidas moviendose en cada bloque (peor caso) ----
    {
        proc.setCurrentProgram (0);
        set ("eqOn", 1);
        for (int b = 0; b < 8; ++b) { set (eq8::id (0, b, "On").toRawUTF8(), 1); set (eq8::id (0, b, "Gain").toRawUTF8(), 3); }
        proc.prepareToPlay (sr, prepBlock);
        AudioBuffer<float> b (jmax (2, nCh), block);
        MidiBuffer m;
        Random rnd (1);
        const int secs = 5;
        const auto t0 = Time::getMillisecondCounterHiRes();
        for (int start = 0; start < (int) sr * secs; start += block)
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < block; ++i) b.setSample (ch, i, rnd.nextFloat() * 0.2f - 0.1f);
            for (int k = 0; k < 8; ++k)
                set (eq8::id (0, k, "Freq").toRawUTF8(), 100.0f * std::pow (100.0f, rnd.nextFloat()));
            proc.processBlock (b, m);
        }
        const double ms = Time::getMillisecondCounterHiRes() - t0;
        std::printf ("\nCPU peor caso (8 bandas moviendose sin parar, plugin completo): %.1f %% de un nucleo\n", 100.0 * ms / (secs * 1000.0));
    }

    std::printf (allOk ? "\nTODO OK\n" : "\nHAY FALLOS\n");
    return allOk ? 0 : 1;
}
