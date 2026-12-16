#include <functional>
#include <typeinfo>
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
        if (argc > 4 && String (argv[4]) == "order")
            proc.setOrder ({ BassRackProcessor::fxEq, BassRackProcessor::fxClip, BassRackProcessor::fxDrive, BassRackProcessor::fxFormant,
                             BassRackProcessor::fxOtt, BassRackProcessor::fxDisperser, BassRackProcessor::fxReverb, BassRackProcessor::fxLimiter });
        MessageManager::getInstance()->runDispatchLoopUntil (700); // deja correr el timer de la interfaz
        {
            // Costo de dibujar la interfaz completa (lo que hace el timer a 30 fps en el peor caso)
            const auto t0 = Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 30; ++k) ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            std::printf ("dibujo completo: %.1f ms por cuadro\n", (Time::getMillisecondCounterHiRes() - t0) / 30.0);
            // Costo de cada grafico que el timer redibuja 30 veces por segundo
            std::function<void (Component*)> walk = [&] (Component* c)
            {
                const bool isGraph = dynamic_cast<ui::Display*> (c) != nullptr || dynamic_cast<ui::EqGraph*> (c) != nullptr
                                     || dynamic_cast<ui::BandBar*> (c) != nullptr || dynamic_cast<ui::OutputMeter*> (c) != nullptr;
                if (isGraph && c->isVisible() && c->getWidth() > 0)
                {
                    const auto t1 = Time::getMillisecondCounterHiRes();
                    for (int k = 0; k < 30; ++k) c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f);
                    String nm = typeid (*c).name();
                    std::printf ("  %-40s %6.2f ms\n", nm.fromLastOccurrenceOf ("ui", false, false).toRawUTF8(), (Time::getMillisecondCounterHiRes() - t1) / 30.0);
                }
                for (auto* ch : c->getChildren()) walk (ch);
            };
            walk (ed.get());
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        File out (argv[2]);
        out.deleteFile();
        FileOutputStream os (out);
        PNGImageFormat().writeImageToStream (img, os);
        std::printf ("snapshot %dx%d\n", img.getWidth(), img.getHeight());
        return 0;
    }

    if (argc > 1 && String (argv[1]) == "--artifacts")
    {
        const double fs = 48000.0;
        auto setP = [&proc] (const String& pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };

        // Procesa un tono; "during" se llama en cada bloque (para mover perillas o encender/apagar)
        auto render = [&] (std::function<void()> setup, double f0, float amp, double seconds,
                           std::function<void (int block)> during) -> std::vector<float>
        {
            proc.setCurrentProgram (0);
            setup();
            proc.prepareToPlay (fs, 256);
            AudioBuffer<float> b (4, 256);
            MidiBuffer m;
            std::vector<float> y;
            const int blocks = (int) (fs * seconds / 256);
            for (int k = 0; k < blocks; ++k)
            {
                if (during) during (k);
                for (int i = 0; i < 256; ++i)
                {
                    const float x = amp * (float) std::sin (2.0 * MathConstants<double>::pi * f0 * (k * 256 + i) / fs);
                    for (int ch = 0; ch < 4; ++ch) b.setSample (ch, i, ch < 2 ? x : 0.0f);
                }
                proc.processBlock (b, m);
                for (int i = 0; i < 256; ++i) y.push_back (b.getSample (0, i));
            }
            return y;
        };
        // Energía en armónicos (distorsión "musical") y fuera de armónicos (suciedad: modulación, ruido, clics)
        auto analyse = [&] (const std::vector<float>& y, double f0, double& thdDb, double& dirtDb)
        {
            const int N = 1 << 16;
            dsp::FFT fft (16);
            std::vector<float> d ((size_t) N * 2, 0.0f);
            dsp::WindowingFunction<float> w ((size_t) N, dsp::WindowingFunction<float>::blackmanHarris);
            std::copy (y.end() - N, y.end(), d.begin());
            w.multiplyWithWindowingTable (d.data(), (size_t) N);
            fft.performFrequencyOnlyForwardTransform (d.data());
            double fund = 0, harm = 0, other = 0;
            for (int k = 2; k < N / 2; ++k)
            {
                const double f = k * fs / N, e = (double) d[(size_t) k] * d[(size_t) k];
                const double r = f / f0, dist = std::abs (r - std::round (r)) * f0;
                if (f < 15.0) continue;
                if (dist < 4.0 * fs / N) (std::round (r) == 1.0 ? fund : harm) += e;
                else other += e;
            }
            thdDb = 10 * std::log10 (harm / fund + 1e-30);
            dirtDb = 10 * std::log10 (other / fund + 1e-30);
        };
        auto clickDb = [&] (const std::vector<float>& y, double f0) -> double
        {
            // Pasa-altos en 8 kHz: un tono de 55 Hz limpio casi no deja nada; un clic sí
            dsp::IIR::Filter<float> hp;
            *hp.coefficients = *dsp::IIR::Coefficients<float>::makeHighPass (fs, 8000.0f, 0.7f);
            float pk = 0;
            for (size_t i = 0; i < y.size(); ++i)
            {
                const float v = std::abs (hp.processSample (y[i])); // el filtro corre desde el inicio (sin salto propio)
                if (i > (size_t) fs / 2) pk = jmax (pk, v);
            }
            ignoreUnused (f0);
            return Decibels::gainToDecibels (pk, -150.0f);
        };

        struct Case { const char* name; std::function<void()> setup; };
        std::vector<Case> steady {
            { "Init (referencia)", [] {} },
            { "Split + sub mono", [&] { setP ("splitOn", 1); } },
            { "OTT depth 40%", [&] { setP ("ottOn", 1); setP ("ottDepth", 40); } },
            { "OTT depth 100%", [&] { setP ("ottOn", 1); setP ("ottDepth", 100); } },
            { "EQ campana +6 dB 1k", [&] { setP ("eqOn", 1); setP ("eqA5Gain", 6); } },
            { "Dispersor 16 etapas", [&] { setP ("dspOn", 1); setP ("dspAmount", 16); } },
            { "Formant mix 60%", [&] { setP ("fmtOn", 1); } },
            { "Reverb mix 25%", [&] { setP ("rvbOn", 1); } },
            { "Limiter +6 dB", [&] { setP ("limOn", 1); setP ("limDrive", 6); } },
            { "Limiter limitando 4 dB", [&] { setP ("limOn", 1); setP ("limDrive", 14); } },
            { "Clipper suave +3 dB", [&] { setP ("clipOn", 1); setP ("clipDrive", 3); } },
            { "Drive Tubo 6 dB", [&] { setP ("drvOn", 1); setP ("drvAmount", 6); } },
        };
        std::printf ("TONO ESTABLE (55 Hz y 1 kHz a -10 dBFS)  -> distorsion armonica | suciedad (no armonica)\n");
        for (auto& c : steady)
            for (double f0 : { 55.0, 1000.0 })
            {
                double thd, dirt;
                analyse (render (c.setup, f0, 0.316f, 3.0, nullptr), f0, thd, dirt);
                std::printf ("  %-26s %5.0f Hz  armonicos %7.1f dB | suciedad %7.1f dB\n", c.name, f0, thd, dirt);
            }

        std::printf ("\nReferencia sin efectos (55 Hz): clic pico %6.1f dBFS\n", clickDb (render ([] {}, 55.0, 0.316f, 3.0, nullptr), 55.0));
        std::printf ("\nMOVER PERILLAS (55 Hz, barrido continuo durante 3 s) -> suciedad\n");
        struct Sweep { const char* name; std::function<void()> setup; const char* pid; float a, b; };
        for (auto& sw : std::vector<Sweep> {
                 { "Entrada (Global)", [] {}, "inGain", -6, 6 },
                 { "Drive amount", [&] { setP ("drvOn", 1); }, "drvAmount", 0, 24 },
                 { "Drive mix", [&] { setP ("drvOn", 1); setP ("drvAmount", 12); }, "drvMix", 0, 100 },
                 { "OTT depth", [&] { setP ("ottOn", 1); }, "ottDepth", 0, 100 },
                 { "Clipper drive", [&] { setP ("clipOn", 1); }, "clipDrive", 0, 12 },
                 { "Limiter ganancia", [&] { setP ("limOn", 1); }, "limDrive", 0, 12 },
                 { "Reverb dry/wet", [&] { setP ("rvbOn", 1); }, "rvbMix", 0, 100 },
                 { "EQ ganancia banda", [&] { setP ("eqOn", 1); }, "eqA5Gain", -12, 12 },
                 { "Formant vocal", [&] { setP ("fmtOn", 1); }, "fmtVowel", 0, 4 } })
        {
            const int blocks = (int) (fs * 3.0 / 256);
            double thdS, dirtS, thdM, dirtM;
            analyse (render ([&] { sw.setup(); setP (sw.pid, sw.a); }, 55.0, 0.316f, 3.0, nullptr), 55.0, thdS, dirtS);
            auto y = render (sw.setup, 55.0, 0.316f, 3.0, [&] (int k)
            {
                const float t = (float) k / (float) blocks;
                const float tri = t < 0.5f ? t * 2.0f : 2.0f - t * 2.0f;
                setP (sw.pid, sw.a + (sw.b - sw.a) * tri);
            });
            std::printf ("  %-22s clic pico %6.1f dBFS\n", sw.name, clickDb (y, 55.0));
        }

        std::printf ("\nENCENDER / APAGAR cada 0.25 s (55 Hz) -> clic\n");
        for (auto* id : { "drvOn", "ottOn", "fmtOn", "dspOn", "rvbOn", "eqOn", "clipOn", "limOn", "splitOn", "drvMb" })
        {
            auto y = render ([&] { setP ("drvAmount", 6); setP ("eqA5Gain", 6); setP ("drvOn", String (id) == "drvMb" ? 1.0f : 0.0f); setP ("drvB1", 0); }, 55.0, 0.316f, 3.0,
                             [&] (int k) { if (k % 47 == 0) setP (id, (k / 47) % 2 ? 1.0f : 0.0f); });
            std::printf ("  %-10s clic pico %6.1f dBFS\n", id, clickDb (y, 55.0));
        }

        if (std::getenv ("EQDBG"))
        {
            struct V { const char* name; std::function<void()> f; };
            for (auto& v : std::vector<V> { { "eq ganancia 0", [&] { setP ("eqA5Gain", 0); } },
                                             { "eq +6 (igual al test)", [&] { setP ("eqA5Gain", 6); } },
                                             { "eq +6 con HQ", [&] { setP ("eqA5Gain", 6); setP ("eqOversample", 1); } } })
            {
                auto y = render ([&] { v.f(); }, 55.0, 0.316f, 3.0, [&] (int k) { if (k % 47 == 0) setP ("eqOn", (k / 47) % 2 ? 1.0f : 0.0f); });
                std::printf ("  DBG %-24s clic pico %6.1f dBFS\n", v.name, clickDb (y, 55.0));
            }
            struct T2 { const char* name; const char* id; std::function<void()> f; };
            for (auto& v : std::vector<T2> { { "drive 0 dB", "drvOn", [&] { setP ("drvAmount", 0); setP ("drvType", 0); } },
                                              { "clip drive 0, techo 0", "clipOn", [&] { setP ("clipDrive", 0); setP ("clipCeiling", 0); } },
                                              { "ott depth 0", "ottOn", [&] { setP ("ottDepth", 0); } },
                                              { "reverb mix 0", "rvbOn", [&] { setP ("rvbMix", 0); } },
                                              { "disp 0", "dspOn", [&] {} } })
            {
                auto yy = render ([&] { v.f(); }, 55.0, 0.316f, 3.0, [&] (int k) { if (k % 47 == 0) setP (v.id, (k / 47) % 2 ? 1.0f : 0.0f); });
                std::printf ("  DBG %-24s clic pico %6.1f dBFS\n", v.name, clickDb (yy, 55.0));
            }
            auto y = render ([&] { setP ("eqA5Gain", 6); setP ("eqOn", 1); }, 55.0, 0.316f, 3.0, nullptr);
            std::printf ("  DBG eq fijo encendido       clic pico %6.1f dBFS\n", clickDb (y, 55.0));
        }

        std::printf ("\nLFO (55 Hz, profundidad 100%%) -> clic por forma\n");
        for (int shape = 0; shape < 6; ++shape)
        {
            auto y = render ([&] { setP ("lfoOn", 1); setP ("lfoDepth", 100); setP ("lfoShape", (float) shape); }, 55.0, 0.316f, 3.0, nullptr);
            static const char* names[] { "Sidechain", "Seno", "Cuadrada", "Sierra baja", "Sierra sube", "Escalones" };
            std::printf ("  %-12s clic pico %6.1f dBFS\n", names[shape], clickDb (y, 55.0));
        }
        return 0;
    }

    if (argc > 1 && String (argv[1]) == "--alias")
    {
        // Aliasing del Drive: tono de 4.1 kHz, Duro +30 dB. Se mide la energía que NO cae en armónicos de 4.1 kHz.
        const double fs = 48000.0, f0 = 4100.0;
        auto setP = [&proc] (const char* pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        for (int type : { 1, 2 })
        {
            proc.setCurrentProgram (0);
            setP ("drvOn", 1); setP ("drvType", (float) type); setP ("drvAmount", 30); setP ("drvTone", 20000);
            proc.prepareToPlay (fs, 512);
            const int N = 1 << 15;
            std::vector<float> y;
            AudioBuffer<float> b (4, 512);
            MidiBuffer m;
            for (int start = 0; (int) y.size() < N + 8192; start += 512)
            {
                for (int i = 0; i < 512; ++i)
                    for (int ch = 0; ch < 4; ++ch)
                        b.setSample (ch, i, ch < 2 ? 0.5f * (float) std::sin (2.0 * MathConstants<double>::pi * f0 * (start + i) / fs) : 0.0f);
                proc.processBlock (b, m);
                for (int i = 0; i < 512; ++i) y.push_back (b.getSample (0, i));
            }
            dsp::FFT fft (15);
            std::vector<float> d ((size_t) N * 2, 0.0f);
            dsp::WindowingFunction<float> w ((size_t) N, dsp::WindowingFunction<float>::blackmanHarris);
            std::copy (y.begin() + 8192, y.begin() + 8192 + N, d.begin());
            w.multiplyWithWindowingTable (d.data(), (size_t) N);
            fft.performFrequencyOnlyForwardTransform (d.data());
            double harm = 0, alias = 0;
            for (int k = 1; k < N / 2; ++k)
            {
                const double f = k * fs / N, e = (double) d[(size_t) k] * d[(size_t) k];
                const double r = f / f0;
                const bool isHarm = std::abs (r - std::round (r)) * f0 < 60.0;
                (isHarm ? harm : alias) += e;
            }
            std::printf ("  Drive %s: aliasing %.1f dB por debajo de la senal\n", type == 1 ? "Duro" : "Plegado", 10 * std::log10 (harm / alias));
        }
        return 0;
    }

    if (argc > 1 && String (argv[1]) == "--perf")
    {
        // Consumo de CPU por módulo (10 s de audio estéreo a 48 kHz, bloques de 256)
        const double fs = 48000.0;
        auto setP = [&proc] (const String& pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto timeIt = [&] (std::function<void()> setup) -> double
        {
            proc.setCurrentProgram (0);
            setup();
            proc.prepareToPlay (fs, 256);
            AudioBuffer<float> b (4, 256);
            MidiBuffer m;
            Random r (5);
            for (int ch = 0; ch < 4; ++ch)
                for (int i = 0; i < 256; ++i) b.setSample (ch, i, r.nextFloat() * 0.4f - 0.2f);
            AudioBuffer<float> src (b);
            const auto t0 = Time::getMillisecondCounterHiRes();
            const int blocks = (int) (fs * 10 / 256);
            for (int k = 0; k < blocks; ++k) { b.makeCopyOf (src, true); proc.processBlock (b, m); }
            return 100.0 * (Time::getMillisecondCounterHiRes() - t0) / 10000.0;
        };
        struct Case { const char* name; std::function<void()> setup; };
        std::vector<Case> cases {
            { "Todo apagado (base)", [] {} },
            { "Split + sub", [&] { setP ("splitOn", 1); } },
            { "LFO", [&] { setP ("lfoOn", 1); } },
            { "Drive", [&] { setP ("drvOn", 1); } },
            { "Drive MB (graves off)", [&] { setP ("drvOn", 1); setP ("drvMb", 1); setP ("drvB1", 0); } },
            { "Formant", [&] { setP ("fmtOn", 1); } },
            { "OTT", [&] { setP ("ottOn", 1); } },
            { "Dispersor (8 etapas)", [&] { setP ("dspOn", 1); } },
            { "Reverb (Alta)", [&] { setP ("rvbOn", 1); } },
            { "EQ encendido (valores por defecto)", [&] { setP ("eqOn", 1); } },
            { "EQ con HQ", [&] { setP ("eqOn", 1); setP ("eqOversample", 1); } },
            { "Clipper", [&] { setP ("clipOn", 1); } },
            { "Limiter", [&] { setP ("limOn", 1); } },
            { "TODO encendido", [&] { for (auto* id : { "splitOn", "lfoOn", "drvOn", "fmtOn", "ottOn", "dspOn", "rvbOn", "eqOn", "clipOn", "limOn" }) setP (id, 1); } },
        };
        const double base = timeIt ([] {});
        for (auto& c : cases)
        {
            const double t = timeIt (c.setup);
            std::printf ("  %-36s %5.2f %% de un nucleo  (modulo: %+5.2f %%)\n", c.name, t, t - base);
        }
        return 0;
    }

    if (argc > 1 && String (argv[1]) == "--reverb")
    {
        const double fs = 48000.0;
        auto setP = [&proc] (const char* pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto run = [&] (std::function<void()> setup, int seconds, std::function<float (int)> input) -> std::vector<float>
        {
            proc.setCurrentProgram (0);
            setP ("rvbOn", 1); setP ("rvbMix", 100); setP ("rvbLoCut", 20); setP ("rvbHiCut", 20000);
            setup();
            proc.prepareToPlay (fs, 512);
            AudioBuffer<float> b (4, 512);
            MidiBuffer m;
            std::vector<float> out;
            for (int start = 0; start < (int) fs * seconds; start += 512)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float x = input (start + i);
                    for (int ch = 0; ch < 4; ++ch) b.setSample (ch, i, ch < 2 ? x : 0.0f);
                }
                proc.processBlock (b, m);
                for (int i = 0; i < 512; ++i) out.push_back (0.5f * (b.getSample (0, i) + b.getSample (1, i)));
            }
            return out;
        };
        auto t60 = [&] (const std::vector<float>& y) -> double
        {
            std::vector<double> edc (y.size());
            double acc = 0;
            for (size_t i = y.size(); i-- > 0;) { acc += (double) y[i] * y[i]; edc[i] = acc; }
            const double e0 = edc[0];
            int i5 = -1, i35 = -1;
            for (size_t i = 0; i < edc.size(); ++i)
            {
                const double db = 10 * std::log10 (edc[i] / e0 + 1e-30);
                if (i5 < 0 && db <= -5) i5 = (int) i;
                if (i35 < 0 && db <= -35) { i35 = (int) i; break; }
            }
            if (i5 < 0 || i35 < 0) return -1;
            return 60.0 / (30.0 / ((i35 - i5) / fs));
        };
        bool ok = true;
        std::printf ("Decay (RT60) medido con un impulso:\n");
        for (int dens = 0; dens < 3; ++dens)
            for (float d : { 1.0f, 2.5f, 6.0f })
            {
                auto y = run ([&] { setP ("rvbDecay", d); setP ("rvbDensity", (float) dens); setP ("rvbHsGain", 0); setP ("rvbLsGain", 0); },
                              (int) std::ceil (d * 1.6f) + 1, [] (int i) { return i == 0 ? 0.5f : 0.0f; });
                const double t = t60 (y);
                const bool good = t > d * 0.8 && t < d * 1.2;
                ok &= good;
                std::printf ("  Density %d  Decay %4.1f s -> medido %5.2f s  %s\n", dens, d, t, good ? "OK" : "FALLO");
            }
        // Freeze: la cola no debe caer
        {
            auto y = run ([&] { setP ("rvbDecay", 2.0f); setP ("rvbFreeze", 1); setP ("rvbCut", 1); },
                          4, [fs] (int i) { return i < (int) (fs * 0.5) ? 0.2f * std::sin ((float) i * 0.05f) : 0.0f; });
            auto rmsAt = [&] (double t0) { double a = 0; for (int i = 0; i < 4800; ++i) { const float v = y[(size_t) (t0 * fs) + (size_t) i]; a += v * v; } return 10 * std::log10 (a / 4800 + 1e-30); };
            const double drop = rmsAt (1.0) - rmsAt (3.5);
            const bool good = std::abs (drop) < 3.0;
            ok &= good;
            std::printf ("  Freeze + Cut: caida entre 1 s y 3.5 s = %.2f dB  %s\n", drop, good ? "OK" : "FALLO");
        }
        // Estabilidad con ruido fuerte y decay largo
        {
            Random r (3);
            float peak = 0; bool nan = false;
            auto y = run ([&] { setP ("rvbDecay", 20); setP ("rvbSize", 100); setP ("rvbChorus", 100); setP ("rvbSpin", 100); }, 6,
                          [&r] (int) { return r.nextFloat() * 1.6f - 0.8f; });
            for (float v : y) { if (! std::isfinite (v)) nan = true; peak = jmax (peak, std::abs (v)); }
            const bool good = ! nan && peak < 8.0f;
            ok &= good;
            std::printf ("  Ruido fuerte, Decay 20 s, Size 100%%: pico %.2f, %s  %s\n", peak, nan ? "NaN" : "sin NaN", good ? "OK" : "FALLO");
        }
        // CPU
        {
            const auto t0 = Time::getMillisecondCounterHiRes();
            run ([&] { setP ("rvbDensity", 2); }, 10, [] (int i) { return (i % 9000) < 200 ? 0.3f : 0.0f; });
            const double ms = Time::getMillisecondCounterHiRes() - t0;
            std::printf ("  CPU reverb Density Alta (plugin completo): %.1f %% de un nucleo\n", 100.0 * ms / 10000.0);
        }
        std::printf (ok ? "REVERB OK\n" : "REVERB CON FALLOS\n");
        return ok ? 0 : 1;
    }

    if (argc > 1 && String (argv[1]) == "--ott")
    {
        // Bajo en corcheas a 140 BPM con caída (golpe fuerte, cola suave) por el OTT al 100 %
        const double fs = 48000.0;
        proc.prepareToPlay (fs, 512);
        const double eighth = 60.0 / 140.0 / 2.0;
        const int total = (int) (fs * 4.0);
        auto setP = [&proc] (const char* pid, float v) { auto* p = proc.apvts.getParameter (pid); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        for (float peakDb : { -18.0f, -6.0f })
            for (float depth : { 0.0f, 50.0f, 100.0f })
            {
                proc.setCurrentProgram (0);
                setP ("ottOn", depth > 0 ? 1.0f : 0.0f);
                setP ("ottDepth", depth);
                proc.prepareToPlay (fs, 512);
                AudioBuffer<float> b (4, 512);
                MidiBuffer m;
                double hitSq = 0, tailSq = 0, inSq = 0, outSq = 0, inHi = 0, outHi = 0, inMid = 0, outMid = 0;
                long hitN = 0, tailN = 0;
                dsp::IIR::Filter<float> hpIn, hpOut, bpIn, bpOut;
                *hpIn.coefficients = *dsp::IIR::Coefficients<float>::makeHighPass (fs, 2500.0f);
                *hpOut.coefficients = *dsp::IIR::Coefficients<float>::makeHighPass (fs, 2500.0f);
                *bpIn.coefficients = *dsp::IIR::Coefficients<float>::makeBandPass (fs, 600.0f, 0.5f);
                *bpOut.coefficients = *dsp::IIR::Coefficients<float>::makeBandPass (fs, 600.0f, 0.5f);
                std::vector<float> inHist ((size_t) total + 4096, 0.0f);
                for (int start = 0; start < total; start += 512)
                {
                    float in[512];
                    for (int i = 0; i < 512; ++i)
                    {
                        const double t = (start + i) / fs, tn = std::fmod (t, eighth);
                        double saw = 0;
                        for (int h = 1; h * 55.0 < 12000.0; ++h) saw += std::sin (2.0 * MathConstants<double>::pi * 55.0 * h * t) / h;
                        in[i] = (float) (Decibels::decibelsToGain ((double) peakDb) * 0.55 * saw * std::exp (-tn / 0.06));
                        inHist[(size_t) (start + i)] = in[i];
                        for (int ch = 0; ch < 4; ++ch) b.setSample (ch, i, ch < 2 ? in[i] : 0.0f);
                    }
                    proc.processBlock (b, m);
                    for (int i = 0; i < 512; ++i)
                    {
                        const int idx = start + i - proc.getLatencySamples();
                        if (idx < (int) fs) continue;
                        const double tn = std::fmod (idx / fs, eighth);
                        const double y = b.getSample (0, i);
                        const float xi = inHist[(size_t) idx];
                        outSq += y * y; inSq += (double) xi * xi;
                        const float hiI = hpIn.processSample (xi), hiO = hpOut.processSample ((float) y);
                        const float mdI = bpIn.processSample (xi), mdO = bpOut.processSample ((float) y);
                        inHi += hiI * hiI; outHi += hiO * hiO; inMid += mdI * mdI; outMid += mdO * mdO;
                        if (tn < 0.03) { hitSq += y * y; ++hitN; }
                        else if (tn > eighth - 0.06) { tailSq += y * y; ++tailN; }
                    }
                }
                const double hit = 10 * std::log10 (hitSq / hitN), tail = 10 * std::log10 (tailSq / tailN);
                std::printf ("pico %+5.1f dBFS  depth %3.0f%%  -> total %+5.1f dB | medios (600 Hz) %+5.1f dB | agudos (>2.5k) %+5.1f dB | golpe vs cola %4.1f dB\n",
                             peakDb, depth, 10 * std::log10 (outSq / inSq), 10 * std::log10 (outMid / inMid), 10 * std::log10 (outHi / inHi), hit - tail);
            }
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

    // ---- Orden de la cadena: Clipper despues del EQ vs antes ----
    {
        auto peakWith = [&] (bool clipFirst)
        {
            proc.setCurrentProgram (0);
            set ("eqOn", 1); set ("eqAdaptQ", 0); set ("eqA5Gain", 12); set ("clipOn", 1);
            auto o = proc.getOrder();
            if (clipFirst)
            {
                // mover el Clipper (6) antes del EQ (5)
                std::array<int, BassRackProcessor::fxCount> n2 {};
                int k = 0;
                for (int v : o) if (v == BassRackProcessor::fxClip) {} else { if (v == BassRackProcessor::fxEq) n2[(size_t) k++] = BassRackProcessor::fxClip; n2[(size_t) k++] = v; }
                proc.setOrder (n2);
            }
            proc.prepareToPlay (sr, prepBlock);
            AudioBuffer<float> b (jmax (2, nCh), block);
            MidiBuffer m;
            float pk = 0;
            long idx = 0;
            for (int start = 0; start < (int) sr; start += block)
            {
                for (int i = 0; i < block; ++i, ++idx)
                    for (int ch = 0; ch < b.getNumChannels(); ++ch)
                        b.setSample (ch, i, ch < 2 ? 0.5f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * idx / sr) : 0.0f);
                proc.processBlock (b, m);
                if (start > (int) sr / 2)
                    for (int i = 0; i < block; ++i) pk = jmax (pk, std::abs (b.getSample (0, i)));
            }
            return Decibels::gainToDecibels (pk);
        };
        const float after = peakWith (false), before = peakWith (true);
        const bool ok = after < 0.0f && before > 3.0f;
        allOk &= ok;
        std::printf ("\nOrden: EQ +12 dB -> Clipper: pico %+.2f dB | Clipper -> EQ +12 dB: pico %+.2f dB  %s\n", after, before, ok ? "OK" : "FALLO");
        proc.resetOrder();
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
