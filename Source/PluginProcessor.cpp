#include "PluginProcessor.h"
#include "PluginEditor.h"

ShamanPsyMorphFXProcessor::ShamanPsyMorphFXProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

void ShamanPsyMorphFXProcessor::prepareToPlay(double sampleRate, int) {
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    combL.assign(4800, 0.0); combR.assign(4800, 0.0);
    pingL.assign(48000, 0.0); pingR.assign(48000, 0.0);
    combIdx = pingIdx = 0;
    svfLpL = svfBpL = svfLpR = svfBpR = 0.0;
    ap1L = ap2L = ap3L = ap4L = ap1R = ap2R = ap3R = ap4R = 0.0;
}

void ShamanPsyMorphFXProcessor::releaseResources() {}

bool ShamanPsyMorphFXProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ShamanPsyMorphFXProcessor::setParamsFromJson(const juce::String& jsonStr) {
    auto v = juce::JSON::parse(jsonStr);
    if (!v.isObject()) return;
    pCutoff.store((float)v.getProperty("cut", 900.0));
    pReso.store((float)v.getProperty("reso", 92.0) * 0.01f);
    pMode.store((float)v.getProperty("mode", 0.0));
    pLfoDepth.store((float)v.getProperty("lfo", 85.0) * 0.01f);
    pLfoDiv.store((float)v.getProperty("rate", 4.0));
    pLfoShape.store((float)v.getProperty("shape", 4.0));
    pFreqShift.store((float)v.getProperty("fsh", 0.0));
    pZapComb.store((float)v.getProperty("zap", 25.0) * 0.01f);
    pGateMix.store((float)v.getProperty("gate", 0.0) * 0.01f);
    pDrive.store((float)v.getProperty("drv", 55.0) * 0.01f);
    pDelayMix.store((float)v.getProperty("dly", 25.0) * 0.01f);
    pDryWet.store((float)v.getProperty("mix", 90.0) * 0.01f);
}

void ShamanPsyMorphFXProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || combL.empty()) return;
    auto* L = buffer.getWritePointer(0);
    auto* R = buffer.getWritePointer(1);

    double bpm = 140.0;
    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            if (pos->getBpm().hasValue() && *pos->getBpm() > 20.0) bpm = *pos->getBpm();
        }
    }

    const double bps = bpm / 60.0;
    const double mults[6] = { 0.25, 0.5, 1.0, 2.0, 4.0, 6.0 };
    const int divIdx = juce::jlimit(0, 5, (int)std::round(pLfoDiv.load()));
    const double mult = mults[divIdx];
    const int shape = (int)std::round(pLfoShape.load());
    const int mode = (int)std::round(pMode.load());
    const double cutHz = pCutoff.load(), reso = pReso.load(), lfoD = pLfoDepth.load();
    const double fShift = pFreqShift.load(), zap = pZapComb.load(), gateMix = pGateMix.load();
    const double drive = pDrive.load(), dlyMix = pDelayMix.load(), dryWet = pDryWet.load();
    const double drv = 1.0 + drive * 11.0;
    const double gSm = 1.0 - std::exp(-1.0 / (0.002 * sr));
    const double pi2 = 6.283185307179586;

    for (int i = 0; i < n; ++i) {
        double inL = L[i], inR = R[i];
        double prevPh = lfoPh;
        lfoPh = std::fmod(lfoPh + (bps * mult) / sr, 1.0);
        if (lfoPh < prevPh) {
            randSeed = std::fmod(randSeed * 1.6180339 + 0.3719, 1.0);
            shVal = randSeed;
        }
        double lfoVal = 0.5 + 0.5 * std::sin(lfoPh * pi2);
        if (shape == 1) lfoVal = lfoPh;
        else if (shape == 2) lfoVal = 1.0 - lfoPh;
        else if (shape == 3) lfoVal = 1.0 - std::abs(lfoPh * 2.0 - 1.0);
        else if (shape >= 4) lfoVal = shVal;

        double wL = std::sin(inL * drv * 0.65) * 0.45 + std::tanh(inL * drv) * 0.75;
        double wR = std::sin(inR * drv * 0.65) * 0.45 + std::tanh(inR * drv) * 0.75;
        double dL = inL * (1.0 - drive) + wL * drive;
        double dR = inR * (1.0 - drive) + wR * drive;

        shiftPh = std::fmod(shiftPh + fShift / sr + 1.0, 1.0);
        double sCos = std::cos(shiftPh * pi2), sSin = std::sin(shiftPh * pi2);
        double shMix = juce::jlimit(0.0, 1.0, std::abs(fShift) / 35.0) * 0.7;
        double fsL = dL * (1.0 - shMix) + (dL * sCos - dR * sSin) * shMix;
        double fsR = dR * (1.0 - shMix) + (dR * sCos + dL * sSin) * shMix;

        double modHz = juce::jlimit(35.0, sr * 0.42, cutHz * std::pow(2.0, (lfoVal - 0.5) * 4.5 * lfoD));
        double f = 2.0 * std::sin(3.14159265358979 * modHz / sr);
        double q = juce::jlimit(0.04, 1.0, 1.0 - reso * 0.96);

        double hpL = fsL - svfLpL - q * svfBpL;
        svfBpL = juce::jlimit(-4.0, 4.0, svfBpL + f * hpL);
        svfLpL = juce::jlimit(-4.0, 4.0, svfLpL + f * svfBpL);
        double ntL = hpL + svfLpL;

        double hpR = fsR - svfLpR - q * svfBpR;
        svfBpR = juce::jlimit(-4.0, 4.0, svfBpR + f * hpR);
        svfLpR = juce::jlimit(-4.0, 4.0, svfLpR + f * svfBpR);
        double ntR = hpR + svfLpR;

        double fltL = (mode == 1) ? svfBpL : ((mode == 2) ? hpL : ((mode >= 3) ? ntL : svfLpL));
        double fltR = (mode == 1) ? svfBpR : ((mode == 2) ? hpR : ((mode >= 3) ? ntR : svfLpR));

        double apc = 0.72 * zap;
        double z1L = -apc * fltL + ap1L; ap1L = fltL + apc * z1L;
        double z2L = -apc * z1L  + ap2L; ap2L = z1L  + apc * z2L;
        double z3L = -apc * z2L  + ap3L; ap3L = z2L  + apc * z3L;
        double z4L = -apc * z3L  + ap4L; ap4L = z3L  + apc * z4L;
        double z1R = -apc * fltR + ap1R; ap1R = fltR + apc * z1R;
        double z2R = -apc * z1R  + ap2R; ap2R = z1R  + apc * z2R;
        double z3R = -apc * z2R  + ap3R; ap3R = z2R  + apc * z3R;
        double z4R = -apc * z3R  + ap4R; ap4R = z3R  + apc * z4R;
        double zpL = fltL * (1.0 - zap * 0.65) + z4L * (zap * 0.65);
        double zpR = fltR * (1.0 - zap * 0.65) + z4R * (zap * 0.65);

        int dSampsL = juce::jlimit(4, 4400, (int)((1.2 + lfoVal * 14.0) * 0.001 * sr));
        int dSampsR = juce::jlimit(4, 4400, (int)((1.7 + (1.0 - lfoVal) * 14.0) * 0.001 * sr));
        double cReadL = combL[(size_t)((combIdx - dSampsL + 4800) % 4800)];
        double cReadR = combR[(size_t)((combIdx - dSampsR + 4800) % 4800)];
        combL[(size_t)combIdx] = std::tanh(zpL + cReadL * 0.78);
        combR[(size_t)combIdx] = std::tanh(zpR + cReadR * 0.78);
        combIdx = (combIdx + 1) % 4800;
        double cmL = zpL * (1.0 - zap * 0.65) + cReadL * (zap * 0.65);
        double cmR = zpR * (1.0 - zap * 0.65) + cReadR * (zap * 0.65);

        gatePh = std::fmod(gatePh + (bps * mult) / sr, 1.0);
        double rawG = (gatePh < 0.55) ? 1.0 : 0.0;
        gateEnv += gSm * (rawG - gateEnv);
        double gGain = (1.0 - gateMix) + gateMix * gateEnv;
        double gtL = cmL * gGain, gtR = cmR * gGain;

        int pSamps = juce::jlimit(64, 47000, (int)((0.75 / bps) * sr));
        double pReadL = pingL[(size_t)((pingIdx - pSamps + 48000) % 48000)];
        double pReadR = pingR[(size_t)((pingIdx - pSamps + 48000) % 48000)];
        pingL[(size_t)pingIdx] = std::tanh(gtL + pReadR * 0.45);
        pingR[(size_t)pingIdx] = std::tanh(gtR + pReadL * 0.45);
        pingIdx = (pingIdx + 1) % 48000;

        double wetL = gtL + pReadL * dlyMix;
        double wetR = gtR + pReadR * dlyMix;
        L[i] = (float)juce::jlimit(-1.5, 1.5, inL * (1.0 - dryWet) + wetL * dryWet);
        R[i] = (float)juce::jlimit(-1.5, 1.5, inR * (1.0 - dryWet) + wetR * dryWet);
    }
}

juce::AudioProcessorEditor* ShamanPsyMorphFXProcessor::createEditor() { return new ShamanPsyMorphFXEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShamanPsyMorphFXProcessor(); }
