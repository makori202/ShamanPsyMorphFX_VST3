#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>
#include <cmath>

class ShamanPsyMorphFXProcessor : public juce::AudioProcessor {
public:
    ShamanPsyMorphFXProcessor();
    ~ShamanPsyMorphFXProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    void setParamsFromJson(const juce::String& jsonStr);

private:
    std::atomic<float> pCutoff{900.0f}, pReso{0.92f}, pMode{0.0f}, pLfoDepth{0.85f};
    std::atomic<float> pLfoDiv{4.0f}, pLfoShape{4.0f}, pFreqShift{0.0f}, pZapComb{0.25f};
    std::atomic<float> pGateMix{0.0f}, pDrive{0.55f}, pDelayMix{0.25f}, pDryWet{0.90f};

    double sr = 44100.0;
    double lfoPh=0, shVal=0.5, randSeed=0.3719, shiftPh=0, gatePh=0, gateEnv=1.0;
    double svfLpL=0, svfBpL=0, svfLpR=0, svfBpR=0;
    double ap1L=0, ap2L=0, ap3L=0, ap4L=0, ap1R=0, ap2R=0, ap3R=0, ap4R=0;

    std::vector<double> combL, combR, pingL, pingR;
    int combIdx = 0, pingIdx = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShamanPsyMorphFXProcessor)
};
