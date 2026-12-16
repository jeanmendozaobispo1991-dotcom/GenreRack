#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
const StringArray kDriveTypes { "Tubo (suave)", "Duro", "Plegado (fold)", "Rectificado", "Bitcrush" };
const StringArray kRates { "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/4D", "1/8D" };
const double kRateBeats[] { 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 1.5, 0.75 };
const StringArray kShapes { "Sidechain", "Seno", "Cuadrada", "Sierra baja", "Sierra sube", "Escalones" };
const StringArray kTargets { "Todo", "Solo sub", "Solo mids" };
const StringArray kSources { "LFO (tempo)", "Sidechain externo" };

std::unique_ptr<AudioParameterFloat> fp (const String& id, const String& name, float mn, float mx, float def,
                                         const String& unit, int decimals = 1, float centre = -1.0f, float step = 0.0f)
{
    NormalisableRange<float> r (mn, mx, step);
    if (centre > mn && centre < mx)
        r.setSkewForCentre (centre);
    auto attr = AudioParameterFloatAttributes().withStringFromValueFunction (
        [unit, decimals] (float v, int) { if (std::abs (v) < 0.05f) v = 0.0f; return String (v, decimals) + unit; });
    return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, attr);
}

std::unique_ptr<AudioParameterBool> bp (const String& id, const String& name, bool def)
{
    return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
}

std::unique_ptr<AudioParameterChoice> cp (const String& id, const String& name, const StringArray& c, int def)
{
    return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def);
}
} // namespace

AudioProcessorValueTreeState::ParameterLayout BassRackProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    // Global
    l.add (fp ("inGain", "Entrada", -24, 24, 0, " dB"));
    l.add (fp ("outGain", "Salida", -24, 24, 0, " dB"));
    l.add (fp ("mix", "Mix global", 0, 100, 100, " %", 0));
    // 1. Split sub / mids
    l.add (bp ("splitOn", "Split activo", false));
    l.add (fp ("splitFreq", "Cruce sub", 40, 300, 120, " Hz", 0, 120));
    l.add (fp ("subGain", "Sub nivel", -24, 12, 0, " dB"));
    l.add (fp ("subDrive", "Sub saturacion", 0, 100, 0, " %", 0));
    l.add (bp ("subMono", "Sub mono", true));
    // 2. Drive
    l.add (bp ("drvOn", "Drive activo", false));
    l.add (cp ("drvType", "Drive tipo", kDriveTypes, 0));
    l.add (fp ("drvAmount", "Drive", 0, 48, 12, " dB"));
    l.add (fp ("drvBias", "Asimetria", 0, 100, 0, " %", 0));
    l.add (fp ("drvTone", "Tono", 500, 20000, 16000, " Hz", 0, 4000));
    l.add (fp ("drvMix", "Drive mix", 0, 100, 100, " %", 0));
    // 3. Formant
    l.add (bp ("fmtOn", "Formant activo", false));
    {
        auto attr = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            static const char* letters[] { "A", "E", "I", "O", "U" };
            return String (letters[jlimit (0, 4, roundToInt (v))]) + " (" + String (v, 2) + ")";
        });
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fmtVowel", 1 }, "Vocal",
                                                      NormalisableRange<float> (0, 4), 0.0f, attr));
    }
    l.add (fp ("fmtShift", "Formant shift", -12, 12, 0, " st"));
    l.add (fp ("fmtRes", "Formant reso", 0, 100, 50, " %", 0));
    l.add (fp ("fmtMix", "Formant mix", 0, 100, 60, " %", 0));
    // 4. OTT-style
    l.add (bp ("ottOn", "OTT activo", false));
    l.add (fp ("ottDepth", "OTT depth", 0, 100, 40, " %", 0));
    l.add (fp ("ottTime", "OTT tiempo", 10, 1000, 100, " %", 0, 100));
    l.add (fp ("ottUp", "OTT arriba", 0, 100, 100, " %", 0));
    l.add (fp ("ottDown", "OTT abajo", 0, 100, 100, " %", 0));
    l.add (fp ("ottOut", "OTT salida", -12, 12, 0, " dB"));
    // 5. Disperser
    l.add (bp ("dspOn", "Dispersor activo", false));
    l.add (fp ("dspAmount", "Etapas", 0, 32, 8, "", 0, -1.0f, 1.0f));
    l.add (fp ("dspFreq", "Dispersor freq", 40, 8000, 300, " Hz", 0, 600));
    l.add (fp ("dspPinch", "Pinch", 0.2f, 10.0f, 1.0f, "", 2, 1.5f));
    // 6. LFO / Duck
    l.add (bp ("lfoOn", "LFO activo", false));
    l.add (cp ("lfoSource", "Fuente", kSources, 0));
    l.add (cp ("lfoRate", "Ritmo", kRates, 3));
    l.add (cp ("lfoShape", "Forma", kShapes, 0));
    l.add (cp ("lfoTarget", "Destino", kTargets, 0));
    l.add (fp ("lfoDepth", "Profundidad", 0, 100, 70, " %", 0));
    l.add (fp ("lfoPhase", "Fase", 0, 360, 0, " deg", 0));
    l.add (fp ("lfoFormant", "LFO a vocal", 0, 100, 0, " %", 0));
    l.add (fp ("duckSens", "SC umbral", -60, 0, -24, " dB"));
    l.add (fp ("duckRelease", "SC release", 10, 600, 120, " ms", 0, 120));
    // Reverb (funciones del Reverb de Ableton)
    l.add (bp ("rvbOn", "Reverb activa", false));
    l.add (fp ("rvbDecay", "Decay", 0.2f, 20.0f, 2.2f, " s", 2, 2.0f));
    l.add (fp ("rvbSize", "Size", 0, 100, 55, " %", 0));
    l.add (fp ("rvbPredelay", "Predelay", 0, 250, 12, " ms", 1, 30));
    l.add (fp ("rvbMix", "Reverb Dry/Wet", 0, 100, 25, " %", 0));
    l.add (fp ("rvbWidth", "Stereo", 0, 120, 100, " deg", 0));
    l.add (fp ("rvbLoCut", "Reverb Lo Cut", 20, 2000, 150, " Hz", 0, 200));
    l.add (fp ("rvbHiCut", "Reverb Hi Cut", 1000, 20000, 9000, " Hz", 0, 5000));
    l.add (fp ("rvbHsFreq", "Hi shelf freq", 1000, 16000, 4500, " Hz", 0, 4000));
    l.add (fp ("rvbHsGain", "Hi shelf", -6, 0, -1.5f, " dB"));
    l.add (fp ("rvbLsFreq", "Lo shelf freq", 50, 1000, 250, " Hz", 0, 250));
    l.add (fp ("rvbLsGain", "Lo shelf", -6, 0, -0.5f, " dB"));
    l.add (fp ("rvbReflect", "Reflect", -30, 6, 0, " dB"));
    l.add (fp ("rvbDiffuse", "Diffuse", -30, 6, 0, " dB"));
    l.add (fp ("rvbShape", "Shape", 0, 100, 50, " %", 0));
    l.add (fp ("rvbSpin", "Spin", 0, 100, 15, " %", 0));
    l.add (fp ("rvbSpinRate", "Spin rate", 0.05f, 5.0f, 0.4f, " Hz", 2, 0.6f));
    l.add (fp ("rvbDiff", "Diffusion", 0, 100, 70, " %", 0));
    l.add (fp ("rvbScale", "Scale", 0, 100, 50, " %", 0));
    l.add (fp ("rvbChorus", "Chorus", 0, 100, 10, " %", 0));
    l.add (fp ("rvbChorusRate", "Chorus rate", 0.05f, 5.0f, 0.6f, " Hz", 2, 0.6f));
    l.add (cp ("rvbDensity", "Density", StringArray { "Baja (4)", "Media (8)", "Alta (16)" }, 2));
    l.add (bp ("rvbFreeze", "Freeze", false));
    l.add (bp ("rvbFlat", "Flat", false));
    l.add (bp ("rvbCut", "Cut", false));

    // Multibanda por módulo: botón MB, dos cruces móviles y graves / medios / altos encendidos por defecto
    for (auto [pre, name] : { std::pair<const char*, const char*> { "drv", "Drive" }, { "fmt", "Formant" }, { "ott", "OTT" },
                              { "dsp", "Dispersor" }, { "clip", "Clipper" }, { "rvb", "Reverb" } })
    {
        const String pr (pre), nm (name);
        l.add (bp (pr + "Mb", nm + " multibanda", false));
        l.add (fp (pr + "X1", nm + " cruce graves", 30, 2000, 200, " Hz", 0, 200));
        l.add (fp (pr + "X2", nm + " cruce agudos", 300, 16000, 2500, " Hz", 0, 2500));
        l.add (bp (pr + "B1", nm + " graves", true));
        l.add (bp (pr + "B2", nm + " medios", true));
        l.add (bp (pr + "B3", nm + " altos", true));
    }

    // 7. EQ (flujo de trabajo del EQ Eight de Ableton)
    eq8::addParams (l);
    // 8. Clipper
    l.add (bp ("clipOn", "Clipper activo", false));
    l.add (fp ("clipDrive", "Clip drive", 0, 24, 0, " dB"));
    l.add (fp ("clipCeiling", "Clip techo", -12, 0, -0.3f, " dB"));
    l.add (fp ("clipSoft", "Suavidad", 0, 100, 30, " %", 0));
    // 9. Limiter
    l.add (bp ("limOn", "Limiter activo", false));
    l.add (fp ("limDrive", "Lim ganancia", 0, 24, 0, " dB"));
    l.add (fp ("limRelease", "Lim release", 1, 500, 60, " ms", 0, 60));
    l.add (fp ("limCeiling", "Lim techo", -6, 0, -0.3f, " dB"));
    return l;
}

//==============================================================================
static std::vector<FactoryPreset> makePresetList();

// Con el orden libre, el Split ya no protege el sub de forma automática:
// en los presets que lo usaban, Drive / Formant / OTT / Dispersor pasan a MB con los graves apagados.
static std::vector<FactoryPreset> makePresets()
{
    auto list = makePresetList();
    for (auto& pr : list)
    {
        auto get = [&pr] (const char* id, float def) { for (auto& [k, v] : pr.values) if (k == id) return v; return def; };
        if (get ("splitOn", 0) < 0.5f) continue;
        const float xf = get ("splitFreq", 120.0f);
        for (auto* m : { "drv", "fmt", "ott", "dsp" })
            if (get ((String (m) + "On").toRawUTF8(), 0) > 0.5f && get ((String (m) + "Mb").toRawUTF8(), 0) < 0.5f)
            {
                pr.values.push_back ({ String (m) + "Mb", 1.0f });
                pr.values.push_back ({ String (m) + "B1", 0.0f });
                pr.values.push_back ({ String (m) + "X1", xf });
            }
    }
    return list;
}

static std::vector<FactoryPreset> makePresetList()
{
    return {
        { "Init (todo apagado)", "Punto de partida neutro.", {} },
        { "Brostep Growl 2011",
          "Distorsion fuerte + compresion arriba/abajo agresiva: el sonido de drop de 2010-2012 (Trash/Ohmicide + OTT).",
          { { "splitOn", 1 }, { "splitFreq", 110 }, { "drvOn", 1 }, { "drvType", 0 }, { "drvAmount", 26 },
            { "drvBias", 25 }, { "drvTone", 11000 }, { "ottOn", 1 }, { "ottDepth", 75 }, { "ottTime", 60 },
            { "clipOn", 1 }, { "clipDrive", 3 }, { "clipSoft", 25 }, { "limOn", 1 }, { "limDrive", 2 } } },
        { "Bajo que habla (formantes)",
          "Distorsion dura + filtro de vocales movido por el LFO a 1/8: el bajo 'vocal' estilo Skrillex.",
          { { "splitOn", 1 }, { "drvOn", 1 }, { "drvType", 1 }, { "drvAmount", 18 }, { "fmtOn", 1 },
            { "fmtVowel", 0 }, { "fmtRes", 65 }, { "fmtMix", 85 }, { "lfoOn", 1 }, { "lfoRate", 4 },
            { "lfoShape", 1 }, { "lfoDepth", 0 }, { "lfoTarget", 2 }, { "lfoFormant", 100 },
            { "ottOn", 1 }, { "ottDepth", 45 }, { "clipOn", 1 }, { "clipDrive", 2 } } },
        { "Neuro Midrange",
          "Sub separado, medios plegados, OTT, dispersor y EQ para domar resonancias (proceso Noisia / Calyx & Teebee).",
          { { "splitOn", 1 }, { "splitFreq", 150 }, { "drvOn", 1 }, { "drvType", 2 }, { "drvAmount", 20 },
            { "drvBias", 30 }, { "drvTone", 9000 }, { "ottOn", 1 }, { "ottDepth", 55 }, { "ottTime", 40 },
            { "dspOn", 1 }, { "dspAmount", 12 }, { "dspFreq", 450 }, { "dspPinch", 1.5f }, { "eqOn", 1 },
            { "eqA1On", 1 }, { "eqA1Freq", 30 }, { "eqA6Freq", 3200 }, { "eqA6Gain", -4 }, { "eqA6Q", 4 }, { "clipOn", 1 }, { "clipDrive", 2 },
            { "clipSoft", 40 }, { "limOn", 1 } } },
        { "Riddim Wub",
          "Wobble de volumen a 1/8 solo en los medios, con algo de vocal: base para riddim / dubstep moderno.",
          { { "splitOn", 1 }, { "splitFreq", 100 }, { "drvOn", 1 }, { "drvType", 1 }, { "drvAmount", 30 },
            { "fmtOn", 1 }, { "fmtVowel", 3 }, { "fmtRes", 40 }, { "fmtMix", 50 }, { "lfoOn", 1 }, { "lfoRate", 4 },
            { "lfoShape", 1 }, { "lfoDepth", 85 }, { "lfoTarget", 2 }, { "lfoFormant", 40 }, { "ottOn", 1 },
            { "ottDepth", 60 }, { "clipOn", 1 }, { "clipDrive", 4 }, { "limOn", 1 } } },
        { "Sidechain clasico 1/4",
          "Bombeo a negras sincronizado al tempo (estilo LFO Tool).",
          { { "lfoOn", 1 }, { "lfoRate", 3 }, { "lfoShape", 0 }, { "lfoDepth", 80 }, { "lfoTarget", 0 } } },
        { "Kick duck solo sub (SC externo)",
          "Manda el kick a la entrada sidechain: solo el sub se aparta, los medios siguen sonando.",
          { { "splitOn", 1 }, { "splitFreq", 120 }, { "lfoOn", 1 }, { "lfoSource", 1 }, { "lfoTarget", 1 },
            { "lfoDepth", 100 }, { "duckSens", -30 }, { "duckRelease", 90 } } },
        { "Disperser punch",
          "Rotacion de fase en graves para dar golpe y peso sin subir picos, con saturacion leve.",
          { { "dspOn", 1 }, { "dspAmount", 24 }, { "dspFreq", 180 }, { "dspPinch", 0.8f }, { "drvOn", 1 },
            { "drvType", 0 }, { "drvAmount", 6 }, { "clipOn", 1 }, { "clipDrive", 2 } } },
        { "Bus de drop fuerte",
          "Para el bus de bajos del drop: OTT ligero, clipper y limitador para volumen tipo -7 LUFS.",
          { { "ottOn", 1 }, { "ottDepth", 25 }, { "clipOn", 1 }, { "clipDrive", 6 }, { "clipSoft", 20 },
            { "clipCeiling", -0.5f }, { "limOn", 1 }, { "limDrive", 3 }, { "limRelease", 40 } } },
        { "Drop multibanda (MB)",
          "Drive y OTT solo en medios y altos (graves limpios) y dispersor solo en los graves para dar golpe.",
          { { "drvOn", 1 }, { "drvType", 1 }, { "drvAmount", 26 }, { "drvMb", 1 }, { "drvB1", 0 }, { "drvX1", 180 },
            { "ottOn", 1 }, { "ottDepth", 55 }, { "ottMb", 1 }, { "ottB1", 0 }, { "ottX1", 180 },
            { "dspOn", 1 }, { "dspAmount", 16 }, { "dspFreq", 120 }, { "dspMb", 1 }, { "dspB2", 0 }, { "dspB3", 0 }, { "dspX1", 180 },
            { "clipOn", 1 }, { "clipDrive", 3 }, { "limOn", 1 } } },
        { "Espacio sin ensuciar el sub",
          "Reverb solo en medios y altos (MB con graves apagados): espacio y brillo sin barro en el sub.",
          { { "drvOn", 1 }, { "drvType", 0 }, { "drvAmount", 14 }, { "ottOn", 1 }, { "ottDepth", 35 },
            { "rvbOn", 1 }, { "rvbDecay", 2.8f }, { "rvbSize", 70 }, { "rvbPredelay", 20 }, { "rvbMix", 28 },
            { "rvbMb", 1 }, { "rvbB1", 0 }, { "rvbX1", 220 }, { "clipOn", 1 }, { "clipDrive", 2 } } },
        { "Sub limpio + mids sucios",
          "La regla de oro: sub mono con saturacion suave y toda la agresividad en los medios.",
          { { "splitOn", 1 }, { "splitFreq", 100 }, { "subMono", 1 }, { "subDrive", 15 }, { "drvOn", 1 },
            { "drvType", 3 }, { "drvAmount", 24 }, { "drvTone", 12000 }, { "ottOn", 1 }, { "ottDepth", 50 },
            { "clipOn", 1 }, { "clipDrive", 2 } } },
    };
}

BassRackProcessor::BassRackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "BassRack", createLayout()),
      presets (makePresets())
{
    for (auto& g : ottGr) g.store (0.0f);
    eqRefs = std::make_unique<eq8::ParamRefs> (apvts);
    resetOrder();
    const char* prefixes[mbCount] { "drv", "fmt", "ott", "dsp", "clip", "rvb" };
    for (int i = 0; i < mbCount; ++i)
    {
        const String pr (prefixes[i]);
        auto& m = mbs[(size_t) i];
        m.mb = apvts.getRawParameterValue (pr + "Mb");
        m.x1 = apvts.getRawParameterValue (pr + "X1");
        m.x2 = apvts.getRawParameterValue (pr + "X2");
        for (int b = 0; b < 3; ++b)
            m.band[(size_t) b] = apvts.getRawParameterValue (pr + "B" + String (b + 1));
    }
}

bool BassRackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != out)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != AudioChannelSet::mono() && sc != AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void BassRackProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = jmax (16, samplesPerBlock);
    numCh = jlimit (1, 2, getMainBusNumOutputChannels());

    midBuf.setSize (2, maxBlock);
    subBuf.setSize (2, maxBlock);
    dryBuf.setSize (2, maxBlock);
    lfoVal.assign ((size_t) maxBlock, 1.0f);
    vowelVal.assign ((size_t) maxBlock, 0.0f);

    dsp::ProcessSpec spec { sampleRate, (uint32) maxBlock, 2 };
    split[0].prepare (spec);
    split[0].reset();
    drive.prepare (sampleRate, maxBlock, 2);
    formant.prepare (sampleRate);
    ott.prepare (sampleRate, maxBlock, 2);
    disperser.prepare (sampleRate);
    clipper.prepare (maxBlock, 2);
    clipper.setSampleRate (sampleRate);
    eqEight.prepare (sampleRate, maxBlock);
    eqDryDelay.prepare (eqEight.latency());
    fxTmp.setSize (2, maxBlock);
    // Al arrancar, los efectos que ya están encendidos empiezan encendidos (sin fundido)
    {
        static const char* onIds[fxCount] { "drvOn", "fmtOn", "ottOn", "dspOn", "rvbOn", "eqOn", "clipOn", "limOn" };
        for (int f = 0; f < fxCount; ++f)
        {
            const bool isOn = p (onIds[f]) > 0.5f;
            fade[(size_t) f] = isOn ? 1.0f : 0.0f;
            primed[(size_t) f] = isOn;
        }
    }
    splitFade = p ("splitOn") > 0.5f ? 1.0f : 0.0f;
    lfoSmooth = 1.0f;
    lfoDepthSm.reset (sampleRate, 0.02);
    lfoDepthSm.setCurrentAndTargetValue (p ("lfoDepth") / 100.0f);
    appliedStages = (int) p ("dspAmount");
    for (auto& m : mbs) if (m.mb != nullptr) m.apply();
    reverb.prepare (sampleRate);
    limiter.prepare (sampleRate, 2);
    for (int i = 0; i < mbCount; ++i)
    {
        auto& m = mbs[(size_t) i];
        m.latency = i == mbDrive ? drive.latency() : (i == mbClip ? clipper.latency() : 0);
        m.xo.prepare (sampleRate, maxBlock);
        m.restDelay.prepare (m.latency);
    }

    const int total = drive.latency() + eqEight.latency() + clipper.latency() + limiter.latency();
    dryDelay.prepare (spec);
    dryDelay.setDelay ((float) total);
    setLatencySamples (total);

    for (auto* s : { &inGainSm, &outGainSm, &mixSm })
        s->reset (sampleRate, 0.03);
    inGainSm.setCurrentAndTargetValue (bassdsp::dbToGain (p ("inGain")));
    outGainSm.setCurrentAndTargetValue (bassdsp::dbToGain (p ("outGain")));
    mixSm.setCurrentAndTargetValue (p ("mix") / 100.0f);
    scEnv = scLp = 0;
}

//==============================================================================
void BassRackProcessor::computeLfo (int n, const AudioBuffer<float>* sc)
{
    // Bordes suavizados (~1.5 ms): las formas con saltos (Sidechain, Cuadrada, Sierras, Escalones)
    // y el encendido / apagado del LFO no hacen clic
    const float smC = 1.0f - std::exp (-1.0f / (0.0015f * (float) sr));
    auto smoothAll = [&]
    {
        for (int i = 0; i < n; ++i)
        {
            lfoSmooth += smC * (lfoVal[(size_t) i] - lfoSmooth);
            lfoVal[(size_t) i] = lfoSmooth;
        }
    };
    if (! on ("lfoOn"))
    {
        std::fill (lfoVal.begin(), lfoVal.begin() + n, 1.0f);
        smoothAll();
        return;
    }

    if ((int) p ("lfoSource") == 1)
    {
        // Sidechain externo: seguidor de envolvente de los graves del kick
        const float thr = p ("duckSens");
        const float att = 1.0f - std::exp (-1.0f / (0.001f * (float) sr));
        const float rel = 1.0f - std::exp (-1.0f / (p ("duckRelease") * 0.001f * (float) sr));
        const float lpC = 1.0f - std::exp (-2.0f * bassdsp::kPi * 150.0f / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            float x = 0;
            if (sc != nullptr && sc->getNumChannels() > 0)
            {
                for (int ch = 0; ch < sc->getNumChannels(); ++ch)
                    x += sc->getSample (ch, i);
                x /= (float) sc->getNumChannels();
            }
            scLp += lpC * (x - scLp);
            const float a = std::abs (scLp);
            scEnv += (a > scEnv ? att : rel) * (a - scEnv);
            const float amt = jlimit (0.0f, 1.0f, (bassdsp::gainToDb (scEnv) - thr) / 12.0f);
            lfoVal[(size_t) i] = 1.0f - amt;
        }
        smoothAll();
        lfoDisplay.store (lfoVal[(size_t) n - 1]);
        return;
    }

    const int rateIdx = jlimit (0, (int) std::size (kRateBeats) - 1, (int) p ("lfoRate"));
    const double beats = kRateBeats[rateIdx];
    double bpm = 140.0;
    bool synced = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying())
                if (auto ppq = pos->getPpqPosition())
                {
                    lfoPhase = *ppq / beats;
                    synced = true;
                }
        }
    ignoreUnused (synced);
    const double inc = bpm / 60.0 / sr / beats;
    const double off = p ("lfoPhase") / 360.0;
    const int shape = (int) p ("lfoShape");

    for (int i = 0; i < n; ++i)
    {
        double ph = lfoPhase + off;
        ph -= std::floor (ph);
        const float t = (float) ph;
        const float v = bassdsp::lfoShape (shape, t);
        lfoVal[(size_t) i] = v;
        lfoPhase += inc;
    }
    lfoPhase -= std::floor (lfoPhase);
    smoothAll();
    lfoDisplay.store (lfoVal[(size_t) n - 1]);
    lfoPhaseDisp.store ((float) (lfoPhase + off - std::floor (lfoPhase + off)));
}

void BassRackProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    auto io = getBusBuffer (buffer, true, 0);
    const int nch = jmin (2, io.getNumChannels());
    const int total = buffer.getNumSamples();
    if (nch == 0 || total == 0)
        return;

    AudioBuffer<float> scFull;
    const bool hasSc = getBusCount (true) > 1 && getBus (true, 1)->isEnabled()
                       && getBus (true, 1)->getNumberOfChannels() > 0;
    if (hasSc)
        scFull = getBusBuffer (buffer, true, 1);

    inGainSm.setTargetValue (bassdsp::dbToGain (p ("inGain")));
    outGainSm.setTargetValue (bassdsp::dbToGain (p ("outGain")));
    mixSm.setTargetValue (p ("mix") / 100.0f);

    float blockPeak = 0, pkL = 0, pkR = 0;

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = jmin (maxBlock, total - start);
        AudioBuffer<float> chunk (io.getArrayOfWritePointers(), nch, start, n);
        AudioBuffer<float> scChunk;
        if (hasSc)
            scChunk = AudioBuffer<float> (scFull.getArrayOfWritePointers(), scFull.getNumChannels(), start, n);

        // Entrada + copia seca
        for (int i = 0; i < n; ++i)
        {
            const float g = inGainSm.getNextValue();
            for (int ch = 0; ch < nch; ++ch)
                chunk.getWritePointer (ch)[i] *= g;
        }
        for (int ch = 0; ch < nch; ++ch)
            dryBuf.copyFrom (ch, 0, chunk, ch, 0, n);

        computeLfo (n, hasSc ? &scChunk : nullptr);

        // 1. Split sub / mids (con fundido al encender / apagar)
        const bool splitOn = on ("splitOn");
        const float sStep = (float) n / (0.01f * (float) sr);
        const float sA0 = splitFade;
        const float sA1 = splitOn ? jmin (1.0f, sA0 + sStep) : jmax (0.0f, sA0 - sStep);
        splitFade = sA1;
        const bool splitActive = sA0 > 0.0f || sA1 > 0.0f;
        if (splitActive)
        {
            if (sA0 <= 0.0f) split[0].reset();
            split[0].setCutoffFrequency (p ("splitFreq"));
            for (int ch = 0; ch < nch; ++ch)
            {
                const float* x = chunk.getReadPointer (ch);
                float* lo = subBuf.getWritePointer (ch);
                float* hi = midBuf.getWritePointer (ch);
                for (int i = 0; i < n; ++i)
                    split[0].processSample (ch, x[i], lo[i], hi[i]);
            }
            // Sub: mono + saturación suave + nivel
            const float subG = bassdsp::dbToGain (p ("subGain"));
            const float subSat = p ("subDrive") / 100.0f;
            const bool mono = on ("subMono");
            const float satG = 1.0f + subSat * 5.0f;
            const float satNorm = 1.0f / std::tanh (satG);
            for (int i = 0; i < n; ++i)
            {
                float s0 = subBuf.getSample (0, i);
                float s1 = nch > 1 ? subBuf.getSample (1, i) : s0;
                if (mono && nch > 1) s0 = s1 = 0.5f * (s0 + s1);
                if (subSat > 0.0f)
                {
                    s0 = std::tanh (s0 * satG) * satNorm;
                    s1 = std::tanh (s1 * satG) * satNorm;
                }
                subBuf.setSample (0, i, s0 * subG);
                if (nch > 1) subBuf.setSample (1, i, s1 * subG);
            }
        }

        // LFO / sidechain al juntar sub + mids (puede afectar todo, solo sub o solo mids)
        const bool lfoOn = on ("lfoOn");
        lfoDepthSm.setTargetValue (p ("lfoDepth") / 100.0f);
        const int target = (int) p ("lfoTarget");
        for (int i = 0; i < n; ++i)
        {
            const float depth = lfoDepthSm.getNextValue();
            const float g = 1.0f - depth * (1.0f - lfoVal[(size_t) i]); // lfoVal = 1 con el LFO apagado (suavizado)
            const float gm = (target == 1) ? 1.0f : g;
            const float gs = (target == 2) ? 1.0f : g;
            const float a = splitActive ? sA0 + (sA1 - sA0) * (float) (i + 1) / (float) n : 0.0f;
            for (int ch = 0; ch < nch; ++ch)
            {
                const float direct = chunk.getSample (ch, i) * g;
                if (a <= 0.0f)
                    chunk.setSample (ch, i, direct);
                else
                {
                    const float viaSplit = midBuf.getSample (ch, i) * gm + subBuf.getSample (ch, i) * gs;
                    chunk.setSample (ch, i, direct + a * (viaSplit - direct));
                }
            }
        }

        dsp::AudioBlock<float> outBlock (chunk.getArrayOfWritePointers(), (size_t) nch, (size_t) n);

        // Cadena de 8 efectos en el orden que elija el usuario.
        // Cada efecto entra y sale con un fundido de 10 ms (sin clics). Los cambios de MB / bandas
        // y de etapas del dispersor se aplican con el efecto en silencio (sale, cambia, vuelve a entrar).
        auto stage = [&] (int fx, bool wantOn, int mbIdx, auto&& wet, auto&& dry, auto&& onReset, bool feedDryAlways)
        {
            bool dirty = mbIdx >= 0 && mbs[(size_t) mbIdx].dirty();
            if (fx == fxDisperser) dirty = dirty || appliedStages != (int) p ("dspAmount");
            float& a = fade[(size_t) fx];
            if (dirty && (a <= 0.0f || ! wantOn))
            {
                if (mbIdx >= 0) mbs[(size_t) mbIdx].apply();
                if (fx == fxDisperser) appliedStages = (int) p ("dspAmount");
                dirty = false;
            }
            const float targetA = (wantOn && ! dirty) ? 1.0f : 0.0f;
            const float step = (float) n / (0.01f * (float) sr);
            const float a0 = a, a1 = targetA > a0 ? jmin (targetA, a0 + step) : jmax (targetA, a0 - step);
            a = a1;
            dsp::AudioBlock<float> tmp (fxTmp.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
            if (a0 >= 1.0f && a1 >= 1.0f)
            {
                if (feedDryAlways) { tmp.copyFrom (outBlock); dry (tmp); }
                wet (outBlock);
                return;
            }
            if (a0 <= 0.0f && a1 <= 0.0f) { primed[(size_t) fx] = false; dry (outBlock); return; }
            if (a0 <= 0.0f && ! primed[(size_t) fx])
            {
                // Primer bloque al encender: el efecto procesa en silencio una copia para llenar sus filtros
                // (sin transitorio de arranque) y el fundido empieza en el bloque siguiente
                onReset();
                tmp.copyFrom (outBlock);
                wet (tmp);
                dry (outBlock);
                primed[(size_t) fx] = true;
                a = 0.0f;
                return;
            }
            tmp.copyFrom (outBlock);
            wet (outBlock);
            dry (tmp);
            for (int ch = 0; ch < nch; ++ch)
            {
                float* w = outBlock.getChannelPointer ((size_t) ch);
                const float* d = tmp.getChannelPointer ((size_t) ch);
                for (int i = 0; i < n; ++i)
                {
                    const float k = a0 + (a1 - a0) * (float) (i + 1) / (float) n;
                    w[i] = d[i] + k * (w[i] - d[i]);
                }
            }
        };
        auto none = [] (dsp::AudioBlock<float>&) {};
        auto noReset = [] {};

        for (int slot = 0; slot < fxCount; ++slot)
        {
            switch (fxOrder[(size_t) slot].load())
            {
                case fxDrive:
                    stage (fxDrive, on ("drvOn"), mbDrive,
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               runMultiband (mbDrive, b, [&] (dsp::AudioBlock<float>& x)
                               {
                                   drive.process (x, true, (int) p ("drvType"), p ("drvAmount"), p ("drvBias") / 100.0f, p ("drvTone"), p ("drvMix") / 100.0f);
                               });
                           },
                           [&] (dsp::AudioBlock<float>& b) { drive.process (b, false, 0, 0, 0, 20000, 0); }, // solo retardo (latencia constante)
                           [&] { drive.resetWet(); }, false);
                    break;

                case fxFormant:
                {
                    const float base = p ("fmtVowel");
                    const float mod = lfoOn ? p ("lfoFormant") / 100.0f * 4.0f : 0.0f;
                    stage (fxFormant, on ("fmtOn"), mbFormant,
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               for (int i = 0; i < n; ++i)
                                   vowelVal[(size_t) i] = base + mod * lfoVal[(size_t) i];
                               runMultiband (mbFormant, b, [&] (dsp::AudioBlock<float>& x)
                               {
                                   formant.process (x, vowelVal.data(), p ("fmtRes") / 100.0f, p ("fmtShift"), p ("fmtMix") / 100.0f);
                               });
                               vowelDisp.store (jlimit (0.0f, 4.0f, vowelVal[(size_t) n - 1]));
                           }, none, [&] { formant.reset(); }, false);
                    break;
                }

                case fxOtt:
                    stage (fxOtt, on ("ottOn"), mbOtt,
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               runMultiband (mbOtt, b, [&] (dsp::AudioBlock<float>& x)
                               {
                                   ott.process (x, p ("ottDepth") / 100.0f, p ("ottTime"), p ("ottUp") / 100.0f, p ("ottDown") / 100.0f, p ("ottOut"));
                               });
                           }, none, [&] { ott.reset(); }, false);
                    for (int b = 0; b < 3; ++b)
                        ottGr[(size_t) b].store (fade[fxOtt] > 0.0f ? ott.getBandGainDb (b) : 0.0f);
                    break;

                case fxDisperser:
                    stage (fxDisperser, on ("dspOn"), mbDisperser,
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               runMultiband (mbDisperser, b, [&] (dsp::AudioBlock<float>& x)
                               {
                                   disperser.process (x, appliedStages, p ("dspFreq"), p ("dspPinch"));
                               });
                           }, none, [&] { disperser.reset(); }, false);
                    break;

                case fxReverb:
                {
                    const auto rp = readReverb();
                    stage (fxReverb, on ("rvbOn"), mbReverb,
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               runMultiband (mbReverb, b, [&] (dsp::AudioBlock<float>& x) { reverb.process (x, rp); });
                           }, none, [&] { reverb.reset(); }, false);
                    break;
                }

                case fxEq:
                {
                    auto eqp = eqRefs->read();
                    eqp.on = true;
                    stage (fxEq, on ("eqOn"), -1,
                           [&] (dsp::AudioBlock<float>& b) { eqEight.process (b, eqp, eqAudition.load()); },
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               if (fade[fxEq] <= 0.0f) eqEight.keepWarm (b, eqp.oversample);
                               eqDryDelay.process (b); // misma latencia que el EQ
                           },
                           [&] { eqEight.resetFilters (&eqDryDelay); }, true); // la línea de retardo del EQ retoma donde va la señal
                    int s1, b1, s2, b2;
                    eqScopeFifo.prepareToWrite (n, s1, b1, s2, b2);
                    auto monoAt = [&] (int i) { return nch > 1 ? 0.5f * (chunk.getSample (0, i) + chunk.getSample (1, i)) : chunk.getSample (0, i); };
                    for (int i = 0; i < b1; ++i) eqScopeData[(size_t) (s1 + i)] = monoAt (i);
                    for (int i = 0; i < b2; ++i) eqScopeData[(size_t) (s2 + i)] = monoAt (b1 + i);
                    eqScopeFifo.finishedWrite (b1 + b2);
                    break;
                }

                case fxClip:
                    stage (fxClip, on ("clipOn"), mbClip,
                           [&] (dsp::AudioBlock<float>& b)
                           {
                               runMultiband (mbClip, b, [&] (dsp::AudioBlock<float>& x)
                               {
                                   clipper.process (x, true, p ("clipDrive"), p ("clipCeiling"), p ("clipSoft") / 100.0f);
                               });
                           },
                           [&] (dsp::AudioBlock<float>& b) { clipper.process (b, false, 0, 0, 0); },
                           [&] { clipper.resetWet(); }, false);
                    break;

                case fxLimiter:
                {
                    // El limitador hace su propio fundido (comparte su línea de retardo con el camino apagado)
                    float& a = fade[fxLimiter];
                    const float step = (float) n / (0.01f * (float) sr);
                    const float a0 = a, a1 = on ("limOn") ? jmin (1.0f, a0 + step) : jmax (0.0f, a0 - step);
                    a = a1;
                    limiter.process (outBlock, a0, a1, p ("limDrive"), p ("limRelease"), p ("limCeiling"));
                    break;
                }

                default: break;
            }
        }
        ignoreUnused (noReset);

        // Salida + mezcla global con la señal seca alineada
        for (int i = 0; i < n; ++i)
        {
            const float og = outGainSm.getNextValue();
            const float m = mixSm.getNextValue();
            for (int ch = 0; ch < nch; ++ch)
            {
                dryDelay.pushSample (ch, dryBuf.getSample (ch, i));
                const float dry = dryDelay.popSample (ch);
                const float wet = chunk.getSample (ch, i) * og;
                const float y = dry + m * (wet - dry);
                chunk.setSample (ch, i, y);
                blockPeak = jmax (blockPeak, std::abs (y));
                (ch == 0 ? pkL : pkR) = jmax (ch == 0 ? pkL : pkR, std::abs (y));
            }
        }

        // Copia mono al analizador (si la interfaz no lee, simplemente se descarta)
        int s1, b1, s2, b2;
        scopeFifo.prepareToWrite (n, s1, b1, s2, b2);
        auto monoAt = [&] (int i) { return nch > 1 ? 0.5f * (chunk.getSample (0, i) + chunk.getSample (1, i)) : chunk.getSample (0, i); };
        for (int i = 0; i < b1; ++i) scopeData[(size_t) (s1 + i)] = monoAt (i);
        for (int i = 0; i < b2; ++i) scopeData[(size_t) (s2 + i)] = monoAt (b1 + i);
        scopeFifo.finishedWrite (b1 + b2);
    }
    if (nch == 1) pkR = pkL;
    peakL.store (jmax (pkL, peakL.load() * 0.9f));
    peakR.store (jmax (pkR, peakR.load() * 0.9f));

    for (int ch = nch; ch < buffer.getNumChannels(); ++ch)
        if (ch < io.getNumChannels())
            io.clear (ch, 0, total);

    outPeak.store (jmax (blockPeak, outPeak.load() * 0.92f));
    limiterGr.store (bassdsp::gainToDb (limiter.takeMinGain()));
}

void BassRackProcessor::resetOrder()
{
    for (int i = 0; i < fxCount; ++i)
        fxOrder[(size_t) i].store (i);
    orderVersion.fetch_add (1);
}

void BassRackProcessor::setOrder (const std::array<int, fxCount>& o)
{
    // Solo se acepta un orden válido (cada efecto una vez)
    std::array<bool, fxCount> seen {};
    for (int v : o)
    {
        if (v < 0 || v >= fxCount || seen[(size_t) v]) return;
        seen[(size_t) v] = true;
    }
    for (int i = 0; i < fxCount; ++i)
        fxOrder[(size_t) i].store (o[(size_t) i]);
    orderVersion.fetch_add (1);
}

std::array<int, BassRackProcessor::fxCount> BassRackProcessor::getOrder() const
{
    std::array<int, fxCount> o {};
    for (int i = 0; i < fxCount; ++i)
        o[(size_t) i] = fxOrder[(size_t) i].load();
    return o;
}

String BassRackProcessor::orderToString() const
{
    StringArray a;
    for (int v : getOrder()) a.add (String (v));
    return a.joinIntoString (",");
}

void BassRackProcessor::setOrderFromString (const String& s)
{
    auto parts = StringArray::fromTokens (s, ",", "");
    if (parts.size() != fxCount) { resetOrder(); return; }
    std::array<int, fxCount> o {};
    for (int i = 0; i < fxCount; ++i) o[(size_t) i] = parts[i].getIntValue();
    setOrder (o);
}

rvb::Params BassRackProcessor::readReverb() const
{
    rvb::Params r;
    r.freeze = on ("rvbFreeze"); r.flat = on ("rvbFlat"); r.cut = on ("rvbCut");
    r.density = (int) p ("rvbDensity");
    r.decay = p ("rvbDecay"); r.size = p ("rvbSize") / 100.0f; r.predelayMs = p ("rvbPredelay");
    r.mix = p ("rvbMix") / 100.0f; r.widthDeg = p ("rvbWidth");
    r.loCut = p ("rvbLoCut"); r.hiCut = p ("rvbHiCut");
    r.hsFreq = p ("rvbHsFreq"); r.hsGainDb = p ("rvbHsGain"); r.lsFreq = p ("rvbLsFreq"); r.lsGainDb = p ("rvbLsGain");
    r.reflectDb = p ("rvbReflect"); r.diffuseDb = p ("rvbDiffuse"); r.shape = p ("rvbShape") / 100.0f;
    r.spin = p ("rvbSpin") / 100.0f; r.spinRate = p ("rvbSpinRate");
    r.diffusion = p ("rvbDiff") / 100.0f; r.scale = p ("rvbScale") / 100.0f;
    r.chorus = p ("rvbChorus") / 100.0f; r.chorusRate = p ("rvbChorusRate");
    return r;
}

//==============================================================================
void BassRackProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= (int) presets.size())
        return;
    currentPreset = index;
    resetOrder();
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, value] : presets[(size_t) index].values)
        if (auto* r = apvts.getParameter (id))
            r->setValueNotifyingHost (r->convertTo0to1 (value));
}

const String BassRackProcessor::getProgramName (int index)
{
    return isPositiveAndBelow (index, (int) presets.size()) ? presets[(size_t) index].name : String();
}

void BassRackProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    state.setProperty ("uiScale", (double) uiScale.load(), nullptr);
    state.setProperty ("order", orderToString(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void BassRackProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = ValueTree::fromXml (*xml);
            currentPreset = (int) vt.getProperty ("preset", 0);
            uiScale.store ((float) (double) vt.getProperty ("uiScale", 0.0));
            setOrderFromString (vt.getProperty ("order", "").toString());
            apvts.replaceState (vt);
        }
}

AudioProcessorEditor* BassRackProcessor::createEditor() { return new BassRackEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BassRackProcessor(); }
