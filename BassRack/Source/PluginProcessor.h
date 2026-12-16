#pragma once

#include "BassDsp.h"
#include "EqEight.h"
#include "Reverb.h"
#include <atomic>

struct FactoryPreset
{
    juce::String name;
    juce::String description;
    std::vector<std::pair<juce::String, float>> values; // valores reales (no normalizados)
};

class BassRackProcessor : public juce::AudioProcessor
{
public:
    BassRackProcessor();
    ~BassRackProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; } // cola de la reverb

    int getNumPrograms() override { return (int) presets.size(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    const std::vector<FactoryPreset>& getPresets() const { return presets; }

    juce::AudioProcessorValueTreeState apvts;

    // Orden de la cadena de efectos (reordenable arrastrando los paneles)
    enum Fx { fxDrive = 0, fxFormant, fxOtt, fxDisperser, fxReverb, fxEq, fxClip, fxLimiter, fxCount };
    void setOrder (const std::array<int, fxCount>& order);
    std::array<int, fxCount> getOrder() const;
    void resetOrder();
    std::atomic<int> orderVersion { 0 };

    // Medidores para la interfaz
    std::atomic<float> outPeak { 0.0f }, limiterGr { 0.0f }, lfoDisplay { 1.0f };
    std::array<std::atomic<float>, 3> ottGr {};
    std::atomic<float> uiScale { 0.0f }; // tamaño de la ventana elegido por el usuario (0 = automático)
    std::atomic<int> eqAudition { -1 }; // set * 8 + banda mientras se mantiene presionado un punto con Audition
    std::atomic<float> lfoPhaseDisp { 0.0f }, vowelDisp { 0.0f }, peakL { 0.0f }, peakR { 0.0f };

    // Señal de salida (mono) para el analizador de espectro de la interfaz
    static constexpr int scopeSize = 16384;
    std::array<float, scopeSize> scopeData {};
    juce::AbstractFifo scopeFifo { scopeSize };
    double getSampleRateForDisplay() const { return sr; }

    // Salida del EQ (mono) para el analizador detrás de la curva del EQ
    std::array<float, scopeSize> eqScopeData {};
    juce::AbstractFifo eqScopeFifo { scopeSize };

private:
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    bool on (const char* id) const { return p (id) > 0.5f; }
    void computeLfo (int numSamples, const juce::AudioBuffer<float>* sidechain);

    // Multibanda por módulo (Drive, Formant, OTT, Dispersor, Clipper)
    enum MbModule { mbDrive = 0, mbFormant, mbOtt, mbDisperser, mbClip, mbReverb, mbCount };
    struct Multiband
    {
        std::atomic<float>* mb = nullptr, * x1 = nullptr, * x2 = nullptr;
        std::array<std::atomic<float>*, 3> band {};
        bassdsp::Crossover3 xo;
        bassdsp::BypassDelay restDelay;
        int latency = 0;
        // Configuración en uso: cambia solo con el efecto en silencio (fundido), para no hacer clics
        bool appliedMb = false;
        std::array<bool, 3> appliedOn { true, true, true };
        bool dirty() const
        {
            return (mb->load() > 0.5f) != appliedMb || (band[0]->load() > 0.5f) != appliedOn[0]
                || (band[1]->load() > 0.5f) != appliedOn[1] || (band[2]->load() > 0.5f) != appliedOn[2];
        }
        void apply()
        {
            appliedMb = mb->load() > 0.5f;
            for (int b = 0; b < 3; ++b) appliedOn[(size_t) b] = band[(size_t) b]->load() > 0.5f;
        }
    };
    std::array<Multiband, mbCount> mbs;

    // Procesa "fx" solo sobre las bandas encendidas; si MB está apagado o las 3 bandas están
    // encendidas, el efecto actúa sobre toda la señal (sin filtros extra).
    template <typename Fn>
    void runMultiband (int idx, juce::dsp::AudioBlock<float>& block, Fn&& fx)
    {
        auto& m = mbs[(size_t) idx];
        const bool on3[3] { m.appliedOn[0], m.appliedOn[1], m.appliedOn[2] };
        if (! m.appliedMb || (on3[0] && on3[1] && on3[2]))
        {
            fx (block);
            return;
        }
        auto sel = m.xo.split (block, m.x1->load(), m.x2->load(), on3);
        fx (sel);
        if (m.latency > 0)
            m.restDelay.process (block); // bandas apagadas: limpias pero alineadas con el efecto
        block.add (sel);
    }

    // Fundidos de 10 ms al encender / apagar cada efecto (sin clics)
    std::array<float, fxCount> fade {};
    std::array<bool, fxCount> primed {};
    float splitFade = 0.0f, lfoSmooth = 1.0f;
    int appliedStages = 8;
    juce::AudioBuffer<float> fxTmp;
    bassdsp::BypassDelay eqDryDelay;
    juce::SmoothedValue<float> lfoDepthSm;

    std::vector<FactoryPreset> presets;
    int currentPreset = 0;
    std::array<std::atomic<int>, fxCount> fxOrder {};
    juce::String orderToString() const;
    void setOrderFromString (const juce::String&);

    double sr = 44100.0;
    int maxBlock = 512, numCh = 2;

    juce::AudioBuffer<float> midBuf, subBuf, dryBuf;
    std::vector<float> lfoVal, vowelVal;

    std::array<juce::dsp::LinkwitzRileyFilter<float>, 1> split;
    bassdsp::Drive drive;
    bassdsp::Formant formant;
    bassdsp::Ott ott;
    bassdsp::Disperser disperser;
    bassdsp::Clipper clipper;
    bassdsp::Limiter limiter;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay { 8192 };
    eq8::Processor eqEight;
    rvb::Reverb reverb;
    rvb::Params readReverb() const;
    std::unique_ptr<eq8::ParamRefs> eqRefs;

    double lfoPhase = 0.0;
    float scEnv = 0.0f, scLp = 0.0f;
    juce::SmoothedValue<float> inGainSm, outGainSm, mixSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassRackProcessor)
};
