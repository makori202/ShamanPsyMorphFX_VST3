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
    smCut = pCutoff.load(); smRes = pReso.load(); smZap = pZapComb.load();
    smDrv = pDrive.load(); smDly = pDelayMix.load(); smMix = pDryWet.load(); smFsh = pFreqShift.load();
}

void ShamanPsyMorphFXProcessor::releaseResources() {}

bool ShamanPsyMorphFXProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ShamanPsyMorphFXProcessor::setParamsFromJson(const juce::String& jsonStr) {
    auto v = juce::JSON::parse(jsonStr);
    if (!v.isObject()) return;
    pCutoff.store(juce::jlimit(80.0f, 14000.0f, (float)v.getProperty("cut", 1800.0)));
    pReso.store(juce::jlimit(0.0f, 0.90f, (float)v.getProperty("reso", 42.0) * 0.01f));
    pMode.store((float)v.getProperty("mode", 0.0));
    pLfoDepth.store(juce::jlimit(0.0f, 1.0f, (float)v.getProperty("lfo", 45.0) * 0.01f));
    pLfoDiv.store((float)v.getProperty("rate", 3.0));
    pLfoShape.store((float)v.getProperty("shape", 0.0));
    pFreqShift.store(juce::jlimit(-250.0f, 250.0f, (float)v.getProperty("fsh", 0.0)));
    pZapComb.store(juce::jlimit(0.0f, 1.0f, (float)v.getProperty("zap", 20.0) * 0.01f));
    pGateMix.store(juce::jlimit(0.0f, 1.0f, (float)v.getProperty("gate", 0.0) * 0.01f));
    pDrive.store(juce::jlimit(0.0f, 1.0f, (float)v.getProperty("drv", 22.0) * 0.01f));
    pDelayMix.store(juce::jlimit(0.0f, 1.0f, (float)v.getProperty("dly", 22.0) * 0.01f));
    pDryWet.store(juce::jlimit(0.0f, 1.0f, (float)v.getProperty("mix", 55.0) * 0.01f));
}

static inline double readFrac(const std::vector<double>& buf, int writeIdx, double delaySamps) {
    const int sz = (int)buf.size();
    double rPos = (double)writeIdx - delaySamps;
    while (rPos < 0.0) rPos += (double)sz;
    int i0 = ((int)rPos) % sz;
    int i1 = (i0 + 1) % sz;
    double frac = rPos - std::floor(rPos);
    return buf[(size_t)i0] * (1.0 - frac) + buf[(size_t)i1] * frac;
}

void ShamanPsyMorphFXProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || combL.empty()) return;
    auto* L = buffer.getWritePointer(0);
    auto* R = buffer.getWritePointer(1);

    double bpm = 142.0;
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
    const double tCut = pCutoff.load(), tRes = pReso.load(), lfoD = pLfoDepth.load();
    const double tFsh = pFreqShift.load(), tZap = pZapComb.load(), gateMix = pGateMix.load();
    const double tDrv = pDrive.load(), tDly = pDelayMix.load(), tMix = pDryWet.load();

    const double pSm = 1.0 - std::exp(-1.0 / (0.015 * sr)); // 15ms silky XY smoothing
    const double gSm = 1.0 - std::exp(-1.0 / (0.008 * sr)); // 8ms click-free gate
    const double pi2 = 6.283185307179586;

    for (int i = 0; i < n; ++i) {
        double inL = L[i], inR = R[i];

        smCut += pSm * (tCut - smCut);
        smRes += pSm * (tRes - smRes);
        smZap += pSm * (tZap - smZap);
        smDrv += pSm * (tDrv - smDrv);
        smDly += pSm * (tDly - smDly);
        smMix += pSm * (tMix - smMix);
        smFsh += pSm * (tFsh - smFsh);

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

        // 1. Gain-compensated musical analog drive (no harsh speaker blowup)
        const double drvGain = 1.0 + smDrv * 4.5;
        const double normDrv = 1.0 / std::tanh(drvGain);
        double dL = inL * (1.0 - smDrv) + (std::tanh(inL * drvGain) * normDrv) * smDrv;
        double dR = inR * (1.0 - smDrv) + (std::tanh(inR * drvGain) * normDrv) * smDrv;

        // 2. Smooth Stereo Frequency Shifter
        shiftPh = std::fmod(shiftPh + smFsh / sr + 1.0, 1.0);
        double sCos = std::cos(shiftPh * pi2), sSin = std::sin(shiftPh * pi2);
        double shMix = juce::jlimit(0.0, 0.72, std::abs(smFsh) / 45.0);
        double fsL = dL * (1.0 - shMix) + (dL * sCos - dR * sSin) * shMix;
        double fsR = dR * (1.0 - shMix) + (dR * sCos + dL * sSin) * shMix;

        // 3. Controlled resonant SVF with resonance level compensation
        double modHz = juce::jlimit(45.0, sr * 0.38, smCut * std::pow(2.0, (lfoVal - 0.5) * 3.2 * lfoD));
        double f = 2.0 * std::sin(3.14159265358979 * modHz / sr);
        double q = juce::jlimit(0.18, 1.0, 1.0 - smRes * 0.80);
        double resComp = 1.0 / (1.0 + smRes * 0.65);

        double hpL = fsL - svfLpL - q * svfBpL;
        svfBpL = juce::jlimit(-2.0, 2.0, svfBpL + f * hpL);
        svfLpL = juce::jlimit(-2.0, 2.0, svfLpL + f * svfBpL);
        double ntL = hpL + svfLpL;

        double hpR = fsR - svfLpR - q * svfBpR;
        svfBpR = juce::jlimit(-2.0, 2.0, svfBpR + f * hpR);
        svfLpR = juce::jlimit(-2.0, 2.0, svfLpR + f * svfBpR);
        double ntR = hpR + svfLpR;

        double fltL = ((mode == 1) ? svfBpL : ((mode == 2) ? hpL : ((mode >= 3) ? ntL : svfLpL))) * resComp;
        double fltR = ((mode == 1) ? svfBpR : ((mode == 2) ? hpR : ((mode >= 3) ? ntR : svfLpR))) * resComp;

        // 4. Smooth All-Pass Phaser + Fractional-Interpolated Laser Comb (zero zipper noise!)
        double apc = 0.62 * smZap;
        double z1L = -apc * fltL + ap1L; ap1L = fltL + apc * z1L;
        double z2L = -apc * z1L  + ap2L; ap2L = z1L  + apc * z2L;
        double z3L = -apc * z2L  + ap3L; ap3L = z2L  + apc * z3L;
        double z4L = -apc * z3L  + ap4L; ap4L = z3L  + apc * z4L;
        double z1R = -apc * fltR + ap1R; ap1R = fltR + apc * z1R;
        double z2R = -apc * z1R  + ap2R; ap2R = z1R  + apc * z2R;
        double z3R = -apc * z2R  + ap3R; ap3R = z2R  + apc * z3R;
        double z4R = -apc * z3R  + ap4R; ap4R = z3R  + apc * z4R;
        double zpL = fltL * (1.0 - smZap * 0.5) + z4L * (smZap * 0.5);
        double zpR = fltR * (1.0 - smZap * 0.5) + z4R * (smZap * 0.5);

        double dSampsL = juce::jlimit(6.0, 4200.0, (1.8 + lfoVal * 11.0) * 0.001 * sr);
        double dSampsR = juce::jlimit(6.0, 4200.0, (2.3 + (1.0 - lfoVal) * 11.0) * 0.001 * sr);
        double cReadL = readFrac(combL, combIdx, dSampsL);
        double cReadR = readFrac(combR, combIdx, dSampsR);
        double combFb = smZap * 0.58;
        combL[(size_t)combIdx] = std::tanh(zpL + cReadL * combFb);
        combR[(size_t)combIdx] = std::tanh(zpR + cReadR * combFb);
        combIdx = (combIdx + 1) % 4800;
        double cmL = zpL * (1.0 - smZap * 0.48) + cReadL * (smZap * 0.48);
        double cmR = zpR * (1.0 - smZap * 0.48) + cReadR * (smZap * 0.48);

        // 5. Smooth Rhythmic Gate
        gatePh = std::fmod(gatePh + (bps * mult) / sr, 1.0);
        double rawG = (gatePh < 0.55) ? 1.0 : 0.0;
        gateEnv += gSm * (rawG - gateEnv);
        double gGain = (1.0 - gateMix) + gateMix * gateEnv;
        double gtL = cmL * gGain, gtR = cmR * gGain;

        // 6. Clean Ping-Pong Delay + Safe Soft Limiter
        int pSamps = juce::jlimit(64, 47000, (int)((0.75 / bps) * sr));
        double pReadL = pingL[(size_t)((pingIdx - pSamps + 48000) % 48000)];
        double pReadR = pingR[(size_t)((pingIdx - pSamps + 48000) % 48000)];
        pingL[(size_t)pingIdx] = std::tanh(gtL + pReadR * 0.38);
        pingR[(size_t)pingIdx] = std::tanh(gtR + pReadL * 0.38);
        pingIdx = (pingIdx + 1) % 48000;

        double wetL = gtL + pReadL * (smDly * 0.55);
        double wetR = gtR + pReadR * (smDly * 0.55);
        double outL = inL * (1.0 - smMix) + wetL * smMix;
        double outR = inR * (1.0 - smMix) + wetR * smMix;
        L[i] = (float)(std::tanh(outL * 0.92) * 0.96);
        R[i] = (float)(std::tanh(outR * 0.92) * 0.96);
    }
}

juce::AudioProcessorEditor* ShamanPsyMorphFXProcessor::createEditor() { return new ShamanPsyMorphFXEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShamanPsyMorphFXProcessor(); }
