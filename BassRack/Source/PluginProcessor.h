#pragma once

#include "BassDsp.h"
#include "EqEight.h"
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
    double getTailLengthSeconds() const override { return 0.0; }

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

    // Medidores para la interfaz
    std::atomic<float> outPeak { 0.0f }, limiterGr { 0.0f }, lfoDisplay { 1.0f };
    std::array<std::atomic<float>, 3> ottGr {};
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

    std::vector<FactoryPreset> presets;
    int currentPreset = 0;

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
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> subDelay { 8192 }, dryDelay { 8192 };
    eq8::Processor eqEight;
    std::unique_ptr<eq8::ParamRefs> eqRefs;

    double lfoPhase = 0.0;
    float scEnv = 0.0f, scLp = 0.0f;
    juce::SmoothedValue<float> inGainSm, outGainSm, mixSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassRackProcessor)
};
