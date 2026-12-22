#pragma once
#include "FftRadix2.h"
#include "TptSvf.h"
#include "SpectralFrameAnalyzer.h"
#include "SmsChoirSynth.h"
#include "SmsHarmonySynth.h"
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>

namespace choirfairy2
{

enum class AuditionMode : int
{
    Normal    = 0, // Dry Low-Cut Center + Stereo Choir Doubles + Harmony + Air
    WetOnly   = 1, // Stereo Choir Doubles + Harmony + Timing-Offset Air ONLY
    SinesOnly = 2, // 20-Harmonic SMS Sine Choir & Harmony ONLY
    AirOnly   = 3  // Linear-Phase Timing-Offset Original Air ONLY
};

struct EngineParams
{
    // Pitch Range
    double minF0Hz = 75.0;
    double maxF0Hz = 680.0;

    // Surgical Pitch-Tracking Low-Cut
    LowCutSlope     lowCutSlope    = LowCutSlope::dB48;
    FilterPhaseMode lowCutPhase    = FilterPhaseMode::LinearPhase;
    double          lowCutOffsetSt = -3.0;  // -12 .. 0 semitones below f0
    double          lowCutFloorHz  = 60.0;  // Resting cutoff when unvoiced

    // 20-Harmonic SMS Stereo Choir Doubler
    int    numHarmonics   = 20;    // 4 .. 20
    bool   fourVoiceChoir = false; // false = 2-Voice Tight, true = 4-Voice Ensemble
    double detuneCents    = 11.0;  // 0 .. 35 cents
    double timingMs       = 16.0;  // 2 .. 35 ms asymmetric Haas offset
    double driftAmount    = 0.45;  // 0 .. 1 organic vocal pitch wander
    double airBlend       = 0.85;  // 0 .. 1.5 high-band original stereo air
    double tiltDb         = -1.5;  // -6 .. +6 dB harmonic brightness tilt
    double formantVar     = 0.0;   // 0 .. 1 vocal-tract formant spread (0 = clone doubler, 1 = multi-singer choir)
    double stereoWidth    = 1.15;  // 0 .. 1.5 M/S width on wet doubles
    double doublerMix     = 0.45;  // 0 .. 1 wet blend

    // Timbre-Preserving Harmonic Reconstruction Harmonizer (v2.2)
    int          harmKeyRootPc    = 0;
    HarmScale    harmScale        = HarmScale::Major;
    HarmInterval harmIntervals[3] = { HarmInterval::Up3, HarmInterval::Up5, HarmInterval::Off };
    double       harmMix          = 0.0;   // 0 .. 1 harmony chord stack level
    double       harmTimbreLock   = 1.0;   // 0 .. 1 spectral-envelope + harmonic-relationship fidelity
    double       harmSpread       = 0.70;  // 0 .. 1 stereo spread & choral individuality
    double       harmTiltDb       = -1.5;  // -6 .. +6 dB harmony tonal tilt
    double       harmAirBlend     = 0.35;  // 0 .. 1 voiced-gated stereo breath halo
    bool         harmSolo         = false; // Audition pure reconstructed harmony choir

    // Utility
    AuditionMode audition = AuditionMode::Normal;
    double outputGainLin  = 1.0;
    bool   bypass         = false;
};

/**
 * Choir Fairy v2.2.0 (HQ 1-Hop Lookahead + Harmonic Reconstruction Edition) Core Stereo Engine.
 *
 * Total engine latency = EXACTLY N + H samples
 *   (4608 @ 44.1/48 kHz = 96.0 ms; 9216 @ 88.2/96 kHz = 96.0 ms; 18432 @ 176.4/192 kHz = 96.0 ms).
 * 1-hop WOLA lookahead runs non-causal pitch & amplitude glitch cleaning BEFORE WOLA masking,
 * keeping Linear-Phase Low-Cut, Air Crossover, 4-voice SMS Choir, and 3-slot Harmonic-Reconstruction
 * Harmonizer in exact zero-lag alignment.
 */
class ChoirFairyV2Engine
{
public:
    static constexpr int kQueueSize = 16;

    void prepare(double sampleRate)
    {
        fs = std::max(sampleRate, 8000.0);
        N = (fs > 128000.0) ? 16384 : ((fs > 64000.0) ? 8192 : 4096);
        H = N / 8;
        ringLen  = 2 * N;
        ringMask = ringLen - 1;
        numBins  = N / 2 + 1;
        olaNorm  = (2.0 * static_cast<double>(H)) / static_cast<double>(N);

        fft.prepare(N);
        analyzer.prepare(fs, N);
        smsSynth.prepare(fs, H);
        harmSynth.prepare(fs, H);
        minPhaseLowCut.prepare(fs);

        sqrtHann.resize(static_cast<size_t>(N));
        constexpr double twoPi = 6.2831853071795864769;
        for (int i = 0; i < N; ++i)
        {
            const double hann = 0.5 * (1.0 - std::cos(twoPi * static_cast<double>(i) / static_cast<double>(N)));
            sqrtHann[static_cast<size_t>(i)] = std::sqrt(std::max(0.0, hann));
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            inRing[ch].assign(static_cast<size_t>(N), 0.0);
            rawDelayRing[ch].assign(static_cast<size_t>(ringLen), 0.0);
            olaDryRing[ch].assign(static_cast<size_t>(ringLen), 0.0);
            olaAirRing[ch].assign(static_cast<size_t>(ringLen), 0.0);
            specRe[ch].assign(static_cast<size_t>(N), 0.0);
            specIm[ch].assign(static_cast<size_t>(N), 0.0);
            prevSpecRe[ch].assign(static_cast<size_t>(N), 0.0);
            prevSpecIm[ch].assign(static_cast<size_t>(N), 0.0);
            hannRe[ch].assign(static_cast<size_t>(N), 0.0);
            hannIm[ch].assign(static_cast<size_t>(N), 0.0);
            timeScratch[ch].assign(static_cast<size_t>(N), 0.0);
        }

        fftScratchRe.assign(static_cast<size_t>(N), 0.0);
        fftScratchIm.assign(static_cast<size_t>(N), 0.0);
        maskLc.assign(static_cast<size_t>(numBins), 1.0);
        maskAir.assign(static_cast<size_t>(numBins), 0.0);
        maskAirTotal.assign(static_cast<size_t>(numBins), 0.0);

        minPhaseCutAlpha = 1.0 - std::exp(-1.0 / (0.005 * fs));
        modeFadeAlpha    = 1.0 - std::exp(-1.0 / (0.012 * fs));

        reset();
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill(inRing[ch].begin(),       inRing[ch].end(),       0.0);
            std::fill(rawDelayRing[ch].begin(), rawDelayRing[ch].end(), 0.0);
            std::fill(olaDryRing[ch].begin(),   olaDryRing[ch].end(),   0.0);
            std::fill(olaAirRing[ch].begin(),   olaAirRing[ch].end(),   0.0);
            std::fill(prevSpecRe[ch].begin(),   prevSpecRe[ch].end(),   0.0);
            std::fill(prevSpecIm[ch].begin(),   prevSpecIm[ch].end(),   0.0);
        }

        inPos = 0;
        rawPos = 0;
        outPos = 0;
        hopCounter = 0;
        frameWriteIdx = 0;
        for (auto& f : frameQueue)
            f = SpectralFrame {};

        smsSynth.reset();
        harmSynth.reset();
        minPhaseLowCut.reset();

        smoothLinearLcHz    = 60.0;
        smoothLinearAirHz   = 3600.0;
        smoothMinPhaseLcHz  = 60.0;
        smoothMinPhaseLcLog = std::log(60.0);
        hopLcLogCur         = std::log(60.0);
        hopLcLogStep        = 0.0;

        modeStateInit   = false;
        wasFullBypass   = false;
        bypassMix       = 0.0;
        minPhaseMix     = 0.0;
        harmSoloMix     = 0.0;
        audNormW        = 1.0;
        audWetW         = 0.0;
        audSinesW       = 0.0;
        audAirW         = 0.0;
        lastDelayedMono = 0.0;

        lastValidF0    = 180.0;
        liveF0         = 180.0;
        liveConf       = 0.0;
        liveLowCutHz   = 60.0;
        liveAirXoverHz = 3600.0;
        liveHarmAmps.fill(0.0);
        liveHarmSlotFreq.fill(0.0);
        liveHarmSlotSemis.fill(0.0);
        liveHarmSlotActive.fill(false);
    }

    int getLatencySamples() const noexcept { return N + H; }
    double getLastDelayedMono() const noexcept { return lastDelayedMono; }

    inline void processStereoSample(double& left, double& right, const EngineParams& p) noexcept
    {
        if (!std::isfinite(left))  left  = 0.0;
        if (!std::isfinite(right)) right = 0.0;

        // 1. Read exact (N + H)-sample latency-aligned raw audio and WOLA Linear-Phase outputs
        const int rawReadIdx = (rawPos - (N + H)) & ringMask;
        const double delayedRawL = rawDelayRing[0][static_cast<size_t>(rawReadIdx)];
        const double delayedRawR = rawDelayRing[1][static_cast<size_t>(rawReadIdx)];
        lastDelayedMono = 0.5 * (delayedRawL + delayedRawR);

        const double wolaDryL = olaDryRing[0][static_cast<size_t>(outPos)];
        const double wolaDryR = olaDryRing[1][static_cast<size_t>(outPos)];
        const double wolaAirL = olaAirRing[0][static_cast<size_t>(outPos)];
        const double wolaAirR = olaAirRing[1][static_cast<size_t>(outPos)];

        olaDryRing[0][static_cast<size_t>(outPos)] = 0.0;
        olaDryRing[1][static_cast<size_t>(outPos)] = 0.0;
        olaAirRing[0][static_cast<size_t>(outPos)] = 0.0;
        olaAirRing[1][static_cast<size_t>(outPos)] = 0.0;

        // 2. Synthesize 1 sample of Lookahead SMS Choir & Harmonic-Reconstruction Harmonizer BEFORE advancing hop!
        const auto sOut = smsSynth.processSample(
            wolaAirL, wolaAirR,
            p.numHarmonics, p.fourVoiceChoir,
            p.detuneCents, p.timingMs, p.driftAmount, p.tiltDb, p.airBlend, p.formantVar
        );

        const auto hp = makeHarmParams(p);
        const bool harmRun = (p.harmMix > 1e-4) || p.harmSolo || (harmSoloMix > 1e-4);
        const auto hOut = harmSynth.processSample(wolaAirL, wolaAirR, hp, harmRun);

        // 3. Push current incoming sample into analysis & raw delay rings
        inRing[0][static_cast<size_t>(inPos)]        = left;
        inRing[1][static_cast<size_t>(inPos)]        = right;
        rawDelayRing[0][static_cast<size_t>(rawPos)] = left;
        rawDelayRing[1][static_cast<size_t>(rawPos)] = right;

        inPos  = (inPos  + 1) & (N - 1);
        rawPos = (rawPos + 1) & ringMask;
        outPos = (outPos + 1) & ringMask;

        // 4. Every H samples, run WOLA analysis + 1-hop non-causal lookahead SMS frame dispatch!
        if (++hopCounter >= H)
        {
            hopCounter = 0;
            processHop(p);
        }

        // Click-free mode crossfade weights
        const double tgtBypass   = p.bypass ? 1.0 : 0.0;
        const double tgtMinPhase = (p.lowCutPhase == FilterPhaseMode::MinPhase) ? 1.0 : 0.0;
        const double tgtHarmSolo = p.harmSolo ? 1.0 : 0.0;
        const double tgtNorm     = (p.audition == AuditionMode::Normal) ? 1.0 : 0.0;
        const double tgtWet      = (p.audition == AuditionMode::WetOnly) ? 1.0 : 0.0;
        const double tgtSines    = (p.audition == AuditionMode::SinesOnly) ? 1.0 : 0.0;
        const double tgtAir      = (p.audition == AuditionMode::AirOnly) ? 1.0 : 0.0;

        if (!modeStateInit)
        {
            bypassMix     = tgtBypass;
            minPhaseMix   = tgtMinPhase;
            harmSoloMix   = tgtHarmSolo;
            audNormW      = tgtNorm;
            audWetW       = tgtWet;
            audSinesW     = tgtSines;
            audAirW       = tgtAir;
            modeStateInit = true;
        }
        else
        {
            bypassMix   += modeFadeAlpha * (tgtBypass   - bypassMix);
            minPhaseMix += modeFadeAlpha * (tgtMinPhase - minPhaseMix);
            harmSoloMix += modeFadeAlpha * (tgtHarmSolo - harmSoloMix);
            audNormW    += modeFadeAlpha * (tgtNorm     - audNormW);
            audWetW     += modeFadeAlpha * (tgtWet      - audWetW);
            audSinesW   += modeFadeAlpha * (tgtSines    - audSinesW);
            audAirW     += modeFadeAlpha * (tgtAir      - audAirW);
        }

        // Hop-interpolated Min-Phase Low-Cut cutoff (skip exp when pure LinearPhase)
        hopLcLogCur += hopLcLogStep;
        if (minPhaseMix > 1e-5)
        {
            smoothMinPhaseLcLog += minPhaseCutAlpha * (hopLcLogCur - smoothMinPhaseLcLog);
            smoothMinPhaseLcHz = std::exp(smoothMinPhaseLcLog);
        }
        else
        {
            smoothMinPhaseLcLog = hopLcLogCur;
            smoothMinPhaseLcHz  = liveLowCutHz;
        }

        // True latency-compensated click-free bypass
        if (bypassMix >= 0.9999)
        {
            if (!wasFullBypass)
            {
                minPhaseLowCut.reset();
                wasFullBypass = true;
            }
            left  = delayedRawL;
            right = delayedRawR;
            return;
        }
        wasFullBypass = false;

        // 5. Select Linear-Phase WOLA Low-Cut OR Lookahead-Guided Min-Phase Low-Cut (click-free blend!)
        double cleanDryL = wolaDryL;
        double cleanDryR = wolaDryR;
        if (minPhaseMix > 1e-5)
        {
            double mpL = delayedRawL;
            double mpR = delayedRawR;
            minPhaseLowCut.processStereoSample(mpL, mpR, p.lowCutSlope, smoothMinPhaseLcHz);
            cleanDryL = wolaDryL * (1.0 - minPhaseMix) + mpL * minPhaseMix;
            cleanDryR = wolaDryR * (1.0 - minPhaseMix) + mpR * minPhaseMix;
        }
        else
        {
            minPhaseLowCut.reset();
        }

        // Apply M/S Stereo Width identically to Doubler Sines and Air so SinesOnly + AirOnly == WetOnly!
        const double width = std::clamp(p.stereoWidth, 0.0, 1.5);
        const double sMid  = 0.5 * (sOut.wetSinesL + sOut.wetSinesR);
        const double sSide = 0.5 * (sOut.wetSinesL - sOut.wetSinesR) * width;
        const double sinesWL = sMid + sSide;
        const double sinesWR = sMid - sSide;

        const double aMid  = 0.5 * (sOut.wetAirL + sOut.wetAirR);
        const double aSide = 0.5 * (sOut.wetAirL - sOut.wetAirR) * width;
        const double airWL = aMid + aSide;
        const double airWR = aMid - aSide;

        const double doublerWetL = sinesWL + airWL;
        const double doublerWetR = sinesWR + airWR;

        const double harmWetL = hOut.harmSinesL + hOut.harmAirL;
        const double harmWetR = hOut.harmSinesR + hOut.harmAirR;

        // 6. Click-free Audition Routing, Harmony Solo & Balanced Dry/Doubler/Harmony Mix
        const double mix     = std::clamp(p.doublerMix, 0.0, 1.0);
        const double hMix    = std::clamp(p.harmMix,    0.0, 1.0);
        const double dryGain = std::max(0.28, 1.0 - 0.35 * mix - 0.18 * hMix);
        const double wetGain = 0.92 * mix;
        const double hGain   = 1.08 * hMix;

        const double normL = dryGain * cleanDryL + wetGain * doublerWetL + hGain * harmWetL;
        const double normR = dryGain * cleanDryR + wetGain * doublerWetR + hGain * harmWetR;

        const double audWetL   = doublerWetL + hGain * harmWetL;
        const double audWetR   = doublerWetR + hGain * harmWetR;
        const double audSinesL = sinesWL + hGain * hOut.harmSinesL;
        const double audSinesR = sinesWR + hGain * hOut.harmSinesR;
        const double audAirL   = airWL + hGain * hOut.harmAirL;
        const double audAirR   = airWR + hGain * hOut.harmAirR;

        const double mainOutL = audNormW * normL + audWetW * audWetL + audSinesW * audSinesL + audAirW * audAirL;
        const double mainOutR = audNormW * normR + audWetW * audWetR + audSinesW * audSinesR + audAirW * audAirR;

        // Harmony Solo audition path (respects SinesOnly / AirOnly sub-auditions too!)
        const double soloL = (audSinesW * hOut.harmSinesL + audAirW * hOut.harmAirL + (audNormW + audWetW) * harmWetL) * 1.12;
        const double soloR = (audSinesW * hOut.harmSinesR + audAirW * hOut.harmAirR + (audNormW + audWetW) * harmWetR) * 1.12;

        const double outL = (mainOutL * (1.0 - harmSoloMix) + soloL * harmSoloMix) * p.outputGainLin;
        const double outR = (mainOutR * (1.0 - harmSoloMix) + soloR * harmSoloMix) * p.outputGainLin;

        left  = outL * (1.0 - bypassMix) + delayedRawL * bypassMix;
        right = outR * (1.0 - bypassMix) + delayedRawR * bypassMix;
    }

    double getTrackedF0() const noexcept        { return liveF0; }
    double getConfidence() const noexcept       { return liveConf; }
    double getLowCutCutoffHz() const noexcept   { return liveLowCutHz; }
    double getAirXoverHz() const noexcept       { return liveAirXoverHz; }
    double getHarmonicAmp(int k) const noexcept
    {
        return liveHarmAmps[static_cast<size_t>(std::clamp(k, 0, kMaxHarmonics - 1))];
    }
    double getHarmSlotFreqHz(int s) const noexcept
    {
        return liveHarmSlotFreq[static_cast<size_t>(std::clamp(s, 0, SmsHarmonySynth::kNumSlots - 1))];
    }
    double getHarmSlotSemitones(int s) const noexcept
    {
        return liveHarmSlotSemis[static_cast<size_t>(std::clamp(s, 0, SmsHarmonySynth::kNumSlots - 1))];
    }
    bool isHarmSlotActive(int s) const noexcept
    {
        return liveHarmSlotActive[static_cast<size_t>(std::clamp(s, 0, SmsHarmonySynth::kNumSlots - 1))];
    }

private:
    static SmsHarmonySynth::Params makeHarmParams(const EngineParams& p) noexcept
    {
        SmsHarmonySynth::Params hp;
        hp.keyRootPc     = p.harmKeyRootPc;
        hp.scale         = p.harmScale;
        hp.intervals[0]  = p.harmIntervals[0];
        hp.intervals[1]  = p.harmIntervals[1];
        hp.intervals[2]  = p.harmIntervals[2];
        hp.timbreLock01  = p.harmTimbreLock;
        hp.spread01      = p.harmSpread;
        hp.tiltDb        = p.harmTiltDb;
        hp.airBlend01    = p.harmAirBlend;
        hp.detuneCents   = p.detuneCents;
        hp.timingMs      = p.timingMs;
        hp.driftAmount01 = p.driftAmount;
        hp.formantVar01  = p.formantVar;
        hp.numHarmonics  = p.numHarmonics;
        return hp;
    }

    void processHop(const EngineParams& p) noexcept
    {
        // A. Pack Stereo sqrt-Hann WOLA input -> 1 complex FFT!
        for (int i = 0; i < N; ++i)
        {
            const int rIdx = (inPos + i) & (N - 1);
            const double w = sqrtHann[static_cast<size_t>(i)];
            const double l = inRing[0][static_cast<size_t>(rIdx)];
            const double r = inRing[1][static_cast<size_t>(rIdx)];

            fftScratchRe[static_cast<size_t>(i)] = l * w;
            fftScratchIm[static_cast<size_t>(i)] = r * w;
            timeScratch[0][static_cast<size_t>(i)] = l;
            timeScratch[1][static_cast<size_t>(i)] = r;
        }
        fft.forward(fftScratchRe.data(), fftScratchIm.data());
        unpackPackedStereoSpectrum(fftScratchRe.data(), fftScratchIm.data(),
                                   specRe[0].data(), specIm[0].data(),
                                   specRe[1].data(), specIm[1].data());

        // B. Pack Stereo Hann Analysis input -> 1 complex FFT (total ONLY 2 forward FFTs!)
        for (int i = 0; i < N; ++i)
        {
            const double w2 = sqrtHann[static_cast<size_t>(i)] * sqrtHann[static_cast<size_t>(i)];
            fftScratchRe[static_cast<size_t>(i)] = timeScratch[0][static_cast<size_t>(i)] * w2;
            fftScratchIm[static_cast<size_t>(i)] = timeScratch[1][static_cast<size_t>(i)] * w2;
        }
        fft.forward(fftScratchRe.data(), fftScratchIm.data());
        unpackPackedStereoSpectrum(fftScratchRe.data(), fftScratchIm.data(),
                                   hannRe[0].data(), hannIm[0].data(),
                                   hannRe[1].data(), hannIm[1].data());

        // C. Analyze centered stereo frame q[0] (5 hops ahead of playback!)
        SpectralFrame newFrame {};
        newFrame.rawF0   = lastValidF0;
        newFrame.cleanF0 = lastValidF0;
        analyzer.analyzeFrame(timeScratch[0].data(), timeScratch[1].data(),
                              hannRe[0].data(), hannIm[0].data(),
                              hannRe[1].data(), hannIm[1].data(),
                              p.minF0Hz, p.maxF0Hz, p.numHarmonics, newFrame);
        if (newFrame.confidence >= 0.20)
            lastValidF0 = newFrame.rawF0;

        // Push raw analyzed frame into lookahead queue at q[0]
        frameWriteIdx = (frameWriteIdx + 1) & (kQueueSize - 1);
        frameQueue[static_cast<size_t>(frameWriteIdx)] = newFrame;

        auto getQ = [&](int offsetFromLatest) -> SpectralFrame&
        {
            return frameQueue[static_cast<size_t>((frameWriteIdx + offsetFromLatest) & (kQueueSize - 1))];
        };

        // D. 1-Hop Lookahead Non-Causal Pitch + Amplitude + Envelope Glitch Cleaning on q[-1] BEFORE WOLA!
        SpectralFrame& wolaFrame = getQ(-1);
        cleanFramePitchNonCausal(getQ(-2), wolaFrame, getQ(0));

        // Recompute target Low-Cut & Air Crossover from glitch-cleaned cleanF0!
        const double floorHz  = std::clamp(p.lowCutFloorHz, 18.0, 400.0);
        const double c        = std::clamp(wolaFrame.confidence, 0.0, 1.0);
        const double voicedLc = std::clamp(wolaFrame.cleanF0 * std::pow(2.0, p.lowCutOffsetSt / 12.0),
                                           floorHz, 1400.0);
        wolaFrame.lowCutHz = std::exp((1.0 - c) * std::log(floorHz) + c * std::log(voicedLc));

        const double airMax      = std::min(14500.0, 0.42 * fs);
        const double voicedAir   = std::clamp((static_cast<double>(p.numHarmonics) + 0.5) * wolaFrame.cleanF0,
                                              350.0, airMax);
        const double unvoicedAir = 1400.0;
        wolaFrame.airXoverHz = std::exp((1.0 - c) * std::log(unvoicedAir) + c * std::log(voicedAir));

        // E. Smooth WOLA spectral filter frequencies gently per hop
        smoothLinearLcHz  = std::exp(0.60 * std::log(std::max(smoothLinearLcHz, 15.0))
                                   + 0.40 * std::log(std::max(wolaFrame.lowCutHz, 15.0)));
        smoothLinearAirHz = std::exp(0.65 * std::log(std::max(smoothLinearAirHz, 200.0))
                                   + 0.35 * std::log(std::max(wolaFrame.airXoverHz, 200.0)));

        // F. Build Zero-Phase Magnitude Masks & apply to 1-hop delayed prevSpecRe/Im (aligned to q[-1]!)
        buildLinearPhaseMasks(p.lowCutSlope, smoothLinearLcHz, smoothLinearAirHz);

        applyStereoMaskAndIfft(prevSpecRe[0].data(), prevSpecIm[0].data(),
                               prevSpecRe[1].data(), prevSpecIm[1].data(),
                               maskLc.data(), olaDryRing[0].data(), olaDryRing[1].data());

        for (int b = 0; b < numBins; ++b)
            maskAirTotal[static_cast<size_t>(b)] = maskLc[static_cast<size_t>(b)] * maskAir[static_cast<size_t>(b)];
        applyStereoMaskAndIfft(prevSpecRe[0].data(), prevSpecIm[0].data(),
                               prevSpecRe[1].data(), prevSpecIm[1].data(),
                               maskAirTotal.data(), olaAirRing[0].data(), olaAirRing[1].data());

        // O(1) swap current spectrum into prevSpec for next hop
        for (int ch = 0; ch < 2; ++ch)
        {
            prevSpecRe[ch].swap(specRe[ch]);
            prevSpecIm[ch].swap(specIm[ch]);
        }

        // G. Exact Zero-Lag SMS Doubler + Harmonizer Hop Dispatch aligned to (N + H) playback time: q[-5] -> q[-4]
        const SpectralFrame& playStart = getQ(-5);
        const SpectralFrame& playEnd   = getQ(-4);

        smsSynth.beginHop(playStart, playEnd);
        harmSynth.beginHop(playStart, playEnd, makeHarmParams(p));

        // Prepare sample-accurate log-interpolated Min-Phase Low-Cut target across this hop
        const double startLog = std::log(std::max(playStart.lowCutHz, 15.0));
        const double endLog   = std::log(std::max(playEnd.lowCutHz, 15.0));
        hopLcLogCur  = startLog;
        hopLcLogStep = (endLog - startLog) / static_cast<double>(H);

        // Publish exact playback-synchronized telemetry to GUI
        liveF0         = playStart.cleanF0;
        liveConf       = playStart.confidence;
        liveLowCutHz   = playStart.lowCutHz;
        liveAirXoverHz = playStart.airXoverHz;
        liveHarmAmps   = playStart.partialAmp;
        for (int s = 0; s < SmsHarmonySynth::kNumSlots; ++s)
        {
            const size_t su = static_cast<size_t>(s);
            liveHarmSlotFreq[su]   = harmSynth.getLiveSlotFreqHz(s);
            liveHarmSlotSemis[su]  = harmSynth.getLiveSlotSemitones(s);
            liveHarmSlotActive[su] = harmSynth.isLiveSlotActive(s);
        }
    }

    void unpackPackedStereoSpectrum(const double* zRe, const double* zIm,
                                    double* lRe, double* lIm,
                                    double* rRe, double* rIm) const noexcept
    {
        const int nyq = N / 2;
        lRe[0] = zRe[0]; lIm[0] = 0.0;
        rRe[0] = zIm[0]; rIm[0] = 0.0;
        lRe[nyq] = zRe[nyq]; lIm[nyq] = 0.0;
        rRe[nyq] = zIm[nyq]; rIm[nyq] = 0.0;

        for (int b = 1; b < nyq; ++b)
        {
            const int m = N - b;
            const double zrP = zRe[b], ziP = zIm[b];
            const double zrM = zRe[m], ziM = zIm[m];

            lRe[b] = 0.5 * (zrP + zrM);
            lIm[b] = 0.5 * (ziP - ziM);
            rRe[b] = 0.5 * (ziP + ziM);
            rIm[b] = 0.5 * (zrM - zrP);
        }
    }

    /**
     * Centered 3-frame non-causal pitch, amplitude & spectral-envelope glitch filter:
     * Wipes out isolated single-hop glitches BEFORE WOLA, Doubler & Harmonizer!
     */
    static void cleanFramePitchNonCausal(const SpectralFrame& prev,
                                         SpectralFrame& curr,
                                         const SpectralFrame& next) noexcept
    {
        if (curr.confidence < 0.20)
            return;

        const bool prevOk = (prev.confidence > 0.25);
        const bool nextOk = (next.confidence > 0.25);

        if (prevOk && nextOk)
        {
            const double dPrevNext = std::abs(12.0 * std::log2(next.rawF0 / std::max(prev.cleanF0, 20.0)));
            const double dPrevCurr = std::abs(12.0 * std::log2(curr.rawF0 / std::max(prev.cleanF0, 20.0)));
            if (dPrevNext < 1.2 && dPrevCurr > 1.5)
            {
                const double fixedF0 = 0.5 * (prev.cleanF0 + next.rawF0);
                curr.cleanF0 = fixedF0;
                curr.voicedHarmRms = 0.5 * (prev.voicedHarmRms + next.voicedHarmRms);
                for (int k = 0; k < kMaxHarmonics; ++k)
                {
                    const size_t ku = static_cast<size_t>(k);
                    curr.partialFreq[ku]  = fixedF0 * static_cast<double>(k + 1);
                    curr.partialAmp[ku]   = 0.5 * (prev.partialAmp[ku] + next.partialAmp[ku]);
                    curr.harmRelRatio[ku] = 0.5 * (prev.harmRelRatio[ku] + next.harmRelRatio[ku]);
                }
                for (int i = 0; i < kEnvBins; ++i)
                {
                    const size_t iu = static_cast<size_t>(i);
                    curr.envLog[iu] = 0.5 * (prev.envLog[iu] + next.envLog[iu]);
                }
                return;
            }
        }
        curr.cleanF0 = curr.rawF0;
    }

    void buildLinearPhaseMasks(LowCutSlope slope, double fcLc, double fcAir) noexcept
    {
        const double binHz = fs / static_cast<double>(N);
        const int slopeIdx = static_cast<int>(slope);

        maskLc[0]  = (slopeIdx > 0) ? 0.0 : 1.0;
        maskAir[0] = 0.0;

        static constexpr int orders[6] = { 2, 4, 6, 8, 12, 16 };
        const bool isBrickwall = (slope == LowCutSlope::Brickwall);
        const int lcOrder = (slopeIdx >= 1 && slopeIdx <= 6) ? orders[slopeIdx - 1] : 16;

        for (int b = 1; b < numBins; ++b)
        {
            const double f = static_cast<double>(b) * binHz;

            if (slopeIdx == 0)
            {
                maskLc[static_cast<size_t>(b)] = 1.0;
            }
            else if (isBrickwall)
            {
                const double trans = std::max(1.5 * binHz, fcLc * 0.06);
                const double u = std::clamp((f - (fcLc - trans)) / (2.0 * trans), 0.0, 1.0);
                maskLc[static_cast<size_t>(b)] = 0.5 - 0.5 * std::cos(3.14159265358979323846 * u);
            }
            else
            {
                const double ratio = fcLc / f;
                const double logR  = std::log10(std::max(ratio, 1e-6));
                const double exp2n = static_cast<double>(2 * lcOrder) * logR;
                const double powTerm = (exp2n > 12.0) ? 1e12 : std::pow(10.0, exp2n);
                maskLc[static_cast<size_t>(b)] = 1.0 / std::sqrt(1.0 + powTerm);
            }

            const double rAir = fcAir / f;
            const double rAir8 = std::min(1e12, std::pow(rAir, 8.0));
            maskAir[static_cast<size_t>(b)] = 1.0 / std::sqrt(1.0 + rAir8);
        }
    }

    void applyStereoMaskAndIfft(const double* srcReL, const double* srcImL,
                                const double* srcReR, const double* srcImR,
                                const double* realMask,
                                double* olaDestL, double* olaDestR) noexcept
    {
        const int nyq = N / 2;
        fftScratchRe[0] = srcReL[0] * realMask[0];
        fftScratchIm[0] = srcReR[0] * realMask[0];
        fftScratchRe[static_cast<size_t>(nyq)] = srcReL[nyq] * realMask[nyq];
        fftScratchIm[static_cast<size_t>(nyq)] = srcReR[nyq] * realMask[nyq];

        for (int b = 1; b < nyq; ++b)
        {
            const size_t bu = static_cast<size_t>(b);
            const size_t mu = static_cast<size_t>(N - b);
            const double m  = realMask[b];
            const double lr = srcReL[b] * m;
            const double li = srcImL[b] * m;
            const double rr = srcReR[b] * m;
            const double ri = srcImR[b] * m;

            fftScratchRe[bu] = lr - ri;
            fftScratchIm[bu] = li + rr;
            fftScratchRe[mu] = lr + ri;
            fftScratchIm[mu] = rr - li;
        }

        fft.inverse(fftScratchRe.data(), fftScratchIm.data());

        for (int i = 0; i < N; ++i)
        {
            const double ws = sqrtHann[static_cast<size_t>(i)] * olaNorm;
            const int dstIdx = (outPos + i) & ringMask;
            olaDestL[dstIdx] += fftScratchRe[static_cast<size_t>(i)] * ws;
            olaDestR[dstIdx] += fftScratchIm[static_cast<size_t>(i)] * ws;
        }
    }

    double fs = 48000.0;
    int N = 4096;
    int H = 512;
    int ringLen = 8192;
    int ringMask = 8191;
    int numBins = 2049;
    double olaNorm = 0.25;

    FftRadix2 fft;
    SpectralFrameAnalyzer analyzer;
    SmsChoirSynth smsSynth;
    SmsHarmonySynth harmSynth;
    MinPhaseLowCut minPhaseLowCut;

    std::vector<double> sqrtHann;
    std::vector<double> inRing[2];
    std::vector<double> rawDelayRing[2];
    std::vector<double> olaDryRing[2];
    std::vector<double> olaAirRing[2];
    std::vector<double> specRe[2], specIm[2];
    std::vector<double> prevSpecRe[2], prevSpecIm[2];
    std::vector<double> hannRe[2], hannIm[2];
    std::vector<double> timeScratch[2];

    std::vector<double> fftScratchRe, fftScratchIm;
    std::vector<double> maskLc, maskAir, maskAirTotal;

    int inPos = 0;
    int rawPos = 0;
    int outPos = 0;
    int hopCounter = 0;

    std::array<SpectralFrame, kQueueSize> frameQueue {};
    int frameWriteIdx = 0;

    double smoothLinearLcHz    = 60.0;
    double smoothLinearAirHz   = 3600.0;
    double smoothMinPhaseLcHz  = 60.0;
    double smoothMinPhaseLcLog = 4.094345;
    double hopLcLogCur         = 4.094345;
    double hopLcLogStep        = 0.0;
    double minPhaseCutAlpha    = 0.004;
    double modeFadeAlpha       = 0.0017;

    bool   modeStateInit   = false;
    bool   wasFullBypass   = false;
    double bypassMix       = 0.0;
    double minPhaseMix     = 0.0;
    double harmSoloMix     = 0.0;
    double audNormW        = 1.0;
    double audWetW         = 0.0;
    double audSinesW       = 0.0;
    double audAirW         = 0.0;
    double lastDelayedMono = 0.0;

    double lastValidF0    = 180.0;
    double liveF0         = 180.0;
    double liveConf       = 0.0;
    double liveLowCutHz   = 60.0;
    double liveAirXoverHz = 3600.0;
    std::array<double, kMaxHarmonics> liveHarmAmps {};
    std::array<double, SmsHarmonySynth::kNumSlots> liveHarmSlotFreq {};
    std::array<double, SmsHarmonySynth::kNumSlots> liveHarmSlotSemis {};
    std::array<bool,   SmsHarmonySynth::kNumSlots> liveHarmSlotActive {};
};

} // namespace choirfairy2
