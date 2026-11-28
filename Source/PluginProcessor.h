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
    std::atomic<float> pCutoff{1800.0f}, pReso{0.42f}, pMode{0.0f}, pLfoDepth{0.45f};
    std::atomic<float> pLfoDiv{3.0f}, pLfoShape{0.0f}, pFreqShift{0.0f}, pZapComb{0.20f};
    std::atomic<float> pGateMix{0.0f}, pDrive{0.22f}, pDelayMix{0.22f}, pDryWet{0.55f};

    double sr = 44100.0;
    double lfoPh = 0.0, shVal = 0.5, randSeed = 0.3719, shiftPh = 0.0, gatePh = 0.0, gateEnv = 1.0;
    double smCut = 1800.0, smRes = 0.42, smZap = 0.20, smDrv = 0.22, smDly = 0.22, smMix = 0.55, smFsh = 0.0;
    double svfLpL = 0.0, svfBpL = 0.0, svfLpR = 0.0, svfBpR = 0.0;
    double ap1L = 0.0, ap2L = 0.0, ap3L = 0.0, ap4L = 0.0, ap1R = 0.0, ap2R = 0.0, ap3R = 0.0, ap4R = 0.0;

    std::vector<double> combL, combR, pingL, pingR;
    int combIdx = 0, pingIdx = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShamanPsyMorphFXProcessor)
};
