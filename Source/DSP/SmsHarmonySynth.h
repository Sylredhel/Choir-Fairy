#pragma once
#include "SpectralFrameAnalyzer.h"
#include "HarmonyScaleMapper.h"
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace choirfairy2
{

/**
 * Timbre-Preserving Harmonic Reconstruction Harmonizer (v2.2).
 *
 * NOT a pitch-shifter / resampler:
 * Reconstructs each harmony voice from scratch as pure sinusoidal partials at
 * f_{h,m} = m * f_h, with partial amplitudes derived from the source's
 * True Spectral Envelope E(f) and harmonic-index relationship profile R_m:
 *
 *   A_{h,m} = (1 - timbreLock) * A_m
 *           + timbreLock * E_source(f_{h,m} / alpha_v) * R_m
 *
 * This locks vocal vowel formants (F1/F2/F3) to their physical Hz positions
 * (zero chipmunk / zero monster shift) while preserving instrument harmonic
 * signatures (odd/even ratios on clarinets/squares, pure sines, sawtooth slopes).
 *
 * Up to 3 independent harmony interval slots, each synthesized as a stereo-paired
 * choral voice (6 voices max) with independent micro-delays, organic vocal drift,
 * cosine phase-death/birth crossfading, and voiced-gated stereo breath air.
 */
class SmsHarmonySynth
{
public:
    static constexpr int kNumSlots     = 3;
    static constexpr int kSubVoices    = 2; // Stereo pair (L/R choral double) per active harmony slot
    static constexpr int kTotalVoices  = kNumSlots * kSubVoices;
    static constexpr int kDelayBufSize = 16384;
    static constexpr int kSinTableSize = 4096;
    static constexpr int kSinTableMask = kSinTableSize - 1;

    struct Params
    {
        int          keyRootPc     = 0;                  // 0=C .. 11=B
        HarmScale    scale         = HarmScale::Major;
        HarmInterval intervals[3]  = { HarmInterval::Up3, HarmInterval::Up5, HarmInterval::Off };
        double       timbreLock01  = 1.0;                // 0=raw harmonic transpose .. 1=full formant+harmonic lock
        double       spread01      = 0.70;               // 0=centered tight .. 1=wide lush choral harmony spread
        double       tiltDb        = -1.5;               // -6..+6 dB harmony brightness tilt
        double       airBlend01    = 0.35;               // 0..1 voiced-gated stereo breath halo
        double       detuneCents   = 11.0;               // Inherits Choir Fairy's detune character
        double       timingMs      = 16.0;               // Inherits Choir Fairy's micro-timing feel
        double       driftAmount01 = 0.45;               // Organic vocal pitch wander
        double       formantVar01  = 0.0;                // Extra per-singer vocal-tract spread
        int          numHarmonics  = 20;
    };

    struct Output
    {
        double harmSinesL = 0.0;
        double harmSinesR = 0.0;
        double harmAirL   = 0.0;
        double harmAirR   = 0.0;
    };

    SmsHarmonySynth()
    {
        constexpr double twoPi = 6.2831853071795864769;
        for (int i = 0; i <= kSinTableSize; ++i)
            sinTable[static_cast<size_t>(i)] = std::sin(twoPi * static_cast<double>(i) / static_cast<double>(kSinTableSize));
    }

    void prepare(double sampleRate, int hopSize)
    {
        fs = std::max(sampleRate, 8000.0);
        invFs = 1.0 / fs;
        H = std::max(64, hopSize);
        invH = 1.0 / static_cast<double>(H);

        static constexpr double f1[kTotalVoices] = { 0.31, 0.47, 0.39, 0.59, 0.44, 0.67 };
        static constexpr double f2[kTotalVoices] = { 0.93, 1.23, 1.07, 1.39, 1.15, 1.51 };
        for (int v = 0; v < kTotalVoices; ++v)
        {
            driftInc[v][0] = 6.283185307179586 * f1[v] * invFs * 8.0;
            driftInc[v][1] = 6.283185307179586 * f2[v] * invFs * 8.0;
        }

        airModInc[0] = 6.283185307179586 * 0.29 * invFs * 8.0;
        airModInc[1] = 6.283185307179586 * 0.41 * invFs * 8.0;
        slotGainAlpha = 1.0 - std::exp(-1.0 / (0.018 * fs));

        for (int v = 0; v < kTotalVoices; ++v)
            voiceDelayBuf[v].assign(static_cast<size_t>(kDelayBufSize), 0.0);
        for (int ch = 0; ch < 2; ++ch)
            airDelayBuf[ch].assign(static_cast<size_t>(kDelayBufSize), 0.0);

        reset();
    }

    void reset()
    {
        mapper.reset();
        hopSampleIdx = 0;
        ctrlCounter = 0;
        curFrameA = SpectralFrame {};
        curFrameB = SpectralFrame {};
        lastTiltDb = -999.0;
        cacheDirty = true;
        tiltGains.fill(1.0);
        vDetRatio.fill(1.0);
        airModVal[0] = 0.0;
        airModVal[1] = 0.0;

        for (int s = 0; s < kNumSlots; ++s)
        {
            slotActivePrev[s] = false;
            slotActiveCur[s]  = false;
            slotJump[s]       = false;
            slotRatioA[s]     = 1.0;
            slotRatioB[s]     = 1.0;
            slotSemisA[s]     = 0.0;
            slotSemisB[s]     = 0.0;
            slotSmoothGain[s] = 0.0;
            liveSlotFreqHz[s] = 0.0;
            liveSlotSemis[s]  = 0.0;
            liveSlotActive[s] = false;
        }
        hasPrevRatio = false;
        smoothConf   = 0.0;

        for (int v = 0; v < kTotalVoices; ++v)
        {
            driftPh[v][0] = 0.5 + 1.13 * v;
            driftPh[v][1] = 1.7 + 0.89 * v;
            std::fill(voiceDelayBuf[v].begin(), voiceDelayBuf[v].end(), 0.0);
            voiceAmpA[static_cast<size_t>(v)].fill(0.0);
            voiceAmpB[static_cast<size_t>(v)].fill(0.0);
            for (int k = 0; k < kMaxHarmonics; ++k)
            {
                const double ph = std::fmod(0.61803398875 * (k + 1) + 0.314159 * (v + 3), 1.0)
                                * static_cast<double>(kSinTableSize);
                phaseMain[v][static_cast<size_t>(k)]  = ph;
                phaseDeath[v][static_cast<size_t>(k)] = ph;
            }
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill(airDelayBuf[ch].begin(), airDelayBuf[ch].end(), 0.0);
            airModPh[ch] = 1.1 + 2.1 * ch;
        }
        delayWritePos = 0;
    }

    void beginHop(const SpectralFrame& frameA,
                  const SpectralFrame& frameB,
                  const Params& p) noexcept
    {
        curFrameA = frameA;
        curFrameB = frameB;
        hopSampleIdx = 0;
        cacheDirty = true;

        const bool aVoiced = (frameA.confidence > 0.20);
        const bool bVoiced = (frameB.confidence > 0.20);

        // Resolve scale degrees cleanly across frameA -> frameB
        const int degB = mapper.resolveInputScaleDegree(frameB.cleanF0, frameB.confidence, p.keyRootPc, p.scale);

        for (int s = 0; s < kNumSlots; ++s)
        {
            const bool activeNow = (p.intervals[s] != HarmInterval::Off);
            const double newSemis = activeNow
                ? HarmonyScaleMapper::computeIntervalSemitones(degB, p.keyRootPc, p.scale, p.intervals[s])
                : 0.0;
            const double newRatio = std::pow(2.0, newSemis / 12.0);

            if (!hasPrevRatio)
            {
                slotSemisA[s]     = newSemis;
                slotRatioA[s]     = newRatio;
                slotActivePrev[s] = activeNow;
            }
            else
            {
                slotSemisA[s]     = slotSemisB[s];
                slotRatioA[s]     = slotRatioB[s];
                slotActivePrev[s] = slotActiveCur[s];
            }

            slotSemisB[s]    = newSemis;
            slotRatioB[s]    = newRatio;
            slotActiveCur[s] = activeNow;

            bool jump = false;
            if (aVoiced && bVoiced)
            {
                const double fOld = std::max(frameA.cleanF0 * slotRatioA[s], 20.0);
                const double fNew = std::max(frameB.cleanF0 * slotRatioB[s], 20.0);
                const double diffSt = std::abs(12.0 * std::log2(fNew / fOld));
                jump = (diffSt > 0.75) || (slotActivePrev[s] != slotActiveCur[s]);
            }
            else
            {
                jump = (aVoiced != bVoiced) || (slotActivePrev[s] != slotActiveCur[s]);
            }

            slotJump[s] = jump;
            if (jump)
            {
                for (int sub = 0; sub < kSubVoices; ++sub)
                {
                    const int v = s * kSubVoices + sub;
                    phaseDeath[v] = phaseMain[v];
                }
            }

            // Telemetry for Spectrum View & Mascot
            liveSlotActive[s] = activeNow;
            liveSlotSemis[s]  = newSemis;
            liveSlotFreqHz[s] = activeNow ? (frameA.cleanF0 * slotRatioA[s]) : 0.0;
        }
        hasPrevRatio = true;
    }

    inline Output processSample(double airInL, double airInR,
                                const Params& p,
                                bool engineEnabled) noexcept
    {
        const double t = std::clamp(static_cast<double>(hopSampleIdx) * invH, 0.0, 1.0);
        if (hopSampleIdx < H)
            ++hopSampleIdx;

        // Always keep air delay line warm so enabling Harm Mix mid-phrase is 100% click-free
        const double instConf = curFrameA.confidence + t * (curFrameB.confidence - curFrameA.confidence);
        smoothConf += slotGainAlpha * (instConf - smoothConf);
        const double voicedAirGate = smoothConf * smoothConf; // Suppresses unvoiced S/T consonants on harmony air!
        airDelayBuf[0][static_cast<size_t>(delayWritePos)] = airInL * voicedAirGate;
        airDelayBuf[1][static_cast<size_t>(delayWritePos)] = airInR * voicedAirGate;

        if (!engineEnabled)
        {
            for (int v = 0; v < kTotalVoices; ++v)
                voiceDelayBuf[v][static_cast<size_t>(delayWritePos)] = 0.0;
            delayWritePos = (delayWritePos + 1) & (kDelayBufSize - 1);
            return Output {};
        }

        const int nHarm = std::clamp(p.numHarmonics, 1, kMaxHarmonics);

        // Recompute harmony spectral tilt table only on change
        if (std::abs(p.tiltDb - lastTiltDb) > 1e-4)
        {
            lastTiltDb = p.tiltDb;
            const double slope = p.tiltDb / 18.0;
            for (int k = 0; k < kMaxHarmonics; ++k)
                tiltGains[static_cast<size_t>(k)] = std::pow(10.0, (slope * std::log2(static_cast<double>(k + 1))) * 0.05);
        }

        // Rebuild reconstructed harmonic amplitude tables when hop or timbre/formant params change
        const double tLock = std::clamp(p.timbreLock01, 0.0, 1.0);
        const double fVar  = std::clamp(p.formantVar01, 0.0, 1.0);
        const double spr   = std::clamp(p.spread01,     0.0, 1.0);
        if (cacheDirty
            || std::abs(tLock - cachedTimbreLock) > 0.002
            || std::abs(fVar  - cachedFormantVar) > 0.002
            || std::abs(spr   - cachedSpread)     > 0.002
            || nHarm != cachedNHarm)
        {
            cacheDirty       = false;
            cachedTimbreLock = tLock;
            cachedFormantVar = fVar;
            cachedSpread     = spr;
            cachedNHarm      = nHarm;
            rebuildReconstructedAmps(tLock, fVar, spr, nHarm);
        }

        // Smooth per-slot on/off gains & compute loudness-preserving active slot normalization
        int activeCount = 0;
        for (int s = 0; s < kNumSlots; ++s)
        {
            const double tgt = slotActiveCur[s] ? 1.0 : 0.0;
            slotSmoothGain[s] += slotGainAlpha * (tgt - slotSmoothGain[s]);
            if (slotActiveCur[s])
                ++activeCount;
        }
        const double slotNorm = (activeCount <= 1) ? 0.72 : ((activeCount == 2) ? 0.56 : 0.46);

        // Update slow organic vocal pitch drift LFOs every 8 samples
        if ((ctrlCounter++ & 7) == 0)
        {
            const double effDetune = std::clamp(p.detuneCents * (0.45 + 0.55 * spr), 0.0, 24.0);
            static constexpr double subDetSign[kTotalVoices] = { -0.85, 0.85, -0.70, 0.70, -1.00, 1.00 };
            for (int v = 0; v < kTotalVoices; ++v)
            {
                driftPh[v][0] += driftInc[v][0];
                driftPh[v][1] += driftInc[v][1];
                if (driftPh[v][0] >= 6.283185307179586) driftPh[v][0] -= 6.283185307179586;
                if (driftPh[v][1] >= 6.283185307179586) driftPh[v][1] -= 6.283185307179586;

                const double wander = p.driftAmount01 * 9.5
                    * (0.65 * std::sin(driftPh[v][0]) + 0.35 * std::sin(driftPh[v][1]));
                vDetRatio[static_cast<size_t>(v)] = std::pow(2.0, (effDetune * subDetSign[v] + wander) / 1200.0);
            }

            for (int ch = 0; ch < 2; ++ch)
            {
                airModPh[ch] += airModInc[ch];
                if (airModPh[ch] >= 6.283185307179586) airModPh[ch] -= 6.283185307179586;
                airModVal[ch] = std::sin(airModPh[ch]);
            }
        }

        const double tableScale = static_cast<double>(kSinTableSize) * invFs;
        const double maxFreq = 0.44 * fs;
        double voiceOut[kTotalVoices] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };

        // Synthesize each active harmony slot (stereo pair of reconstructed harmonic partials)
        for (int s = 0; s < kNumSlots; ++s)
        {
            if (slotSmoothGain[s] <= 1e-4 && !slotActivePrev[s] && !slotActiveCur[s])
                continue;

            const double sGain = slotSmoothGain[s] * slotNorm;
            const bool jump = slotJump[s];
            const double fadeIn  = jump ? (0.5 - 0.5 * fastCosPi(t)) : t;
            const double fadeOut = 1.0 - fadeIn;
            const double rA = slotRatioA[s];
            const double rB = slotRatioB[s];

            for (int k = 0; k < nHarm; ++k)
            {
                const size_t ku = static_cast<size_t>(k);
                const double tGain = tiltGains[ku] * sGain;

                if (!jump)
                {
                    const double fA = curFrameA.partialFreq[ku] * rA;
                    const double fB = curFrameB.partialFreq[ku] * rB;
                    const double fBase = fA + t * (fB - fA);

                    for (int sub = 0; sub < kSubVoices; ++sub)
                    {
                        const int v = s * kSubVoices + sub;
                        const size_t vu = static_cast<size_t>(v);
                        const double aA = voiceAmpA[vu][ku];
                        const double aB = voiceAmpB[vu][ku];
                        if (aA <= 1e-6 && aB <= 1e-6)
                            continue;

                        const double amp = (aA + t * (aB - aA)) * tGain;
                        const double fV = std::min(fBase * vDetRatio[vu], maxFreq);
                        double ph = phaseMain[vu][ku] + fV * tableScale;
                        if (ph >= static_cast<double>(kSinTableSize)) ph -= static_cast<double>(kSinTableSize);
                        phaseMain[vu][ku] = ph;

                        voiceOut[v] += amp * fastSinLut(ph);
                    }
                }
                else
                {
                    const double fOld = curFrameA.partialFreq[ku] * rA;
                    const double fNew = curFrameB.partialFreq[ku] * rB;

                    for (int sub = 0; sub < kSubVoices; ++sub)
                    {
                        const int v = s * kSubVoices + sub;
                        const size_t vu = static_cast<size_t>(v);
                        const double ampOld = voiceAmpA[vu][ku] * fadeOut * tGain;
                        const double ampNew = voiceAmpB[vu][ku] * fadeIn  * tGain;
                        if (ampOld <= 1e-6 && ampNew <= 1e-6)
                            continue;

                        const double det = vDetRatio[vu];
                        double acc = 0.0;
                        if (ampOld > 1e-6)
                        {
                            const double fVO = std::min(fOld * det, maxFreq);
                            double phD = phaseDeath[vu][ku] + fVO * tableScale;
                            if (phD >= static_cast<double>(kSinTableSize)) phD -= static_cast<double>(kSinTableSize);
                            phaseDeath[vu][ku] = phD;
                            acc += ampOld * fastSinLut(phD);
                        }
                        if (ampNew > 1e-6)
                        {
                            const double fVN = std::min(fNew * det, maxFreq);
                            double phM = phaseMain[vu][ku] + fVN * tableScale;
                            if (phM >= static_cast<double>(kSinTableSize)) phM -= static_cast<double>(kSinTableSize);
                            phaseMain[vu][ku] = phM;
                            acc += ampNew * fastSinLut(phM);
                        }
                        voiceOut[v] += acc;
                    }
                }
            }
        }

        // Write each harmony voice to its own micro-delay buffer before stereo panning
        for (int v = 0; v < kTotalVoices; ++v)
            voiceDelayBuf[v][static_cast<size_t>(delayWritePos)] = voiceOut[v];

        const double baseMs   = std::clamp(p.timingMs * (0.35 + 0.90 * spr), 1.5, 42.0);
        const double maxDel   = static_cast<double>(kDelayBufSize - 4);
        const double msToSamp = 0.001 * fs;

        // Asymmetric micro-timing multipliers across the 6 choral harmony voices
        static constexpr double vTimeMult[kTotalVoices] = { 0.58, 1.04, 0.82, 1.28, 0.44, 0.92 };
        // Stereo pan positions at full spread: V1 leans left-balanced, V2 leans right-balanced, V3 wide halo
        static constexpr double vPanFull[kTotalVoices]  = { -0.78, 0.34, -0.34, 0.78, -0.96, 0.96 };

        // Smoothly crossfade companion stereo sub-voice (sub=1) with spread01 so mono (spread=0) has
        // ZERO comb-cancellation between identical-frequency sub-voices while maintaining constant power!
        const double pairNorm = 1.0 / std::sqrt(1.0 + spr * spr);
        const double subWeights[kSubVoices] = { pairNorm, spr * pairNorm };

        double sumL = 0.0, sumR = 0.0;
        for (int v = 0; v < kTotalVoices; ++v)
        {
            const int s   = v / kSubVoices;
            const int sub = v % kSubVoices;
            if (slotSmoothGain[s] <= 1e-4 && !slotActivePrev[s] && !slotActiveCur[s])
                continue;
            const double sw = subWeights[sub];
            if (sw <= 1e-5)
                continue;

            const double delSamp = std::clamp(baseMs * vTimeMult[v] * msToSamp, 1.0, maxDel);
            const double sig = readDelayLinear(voiceDelayBuf[v], delSamp) * sw;

            const double pan = vPanFull[v] * spr; // -1..+1
            const double angle = (pan + 1.0) * 0.7853981633974483; // [0 .. pi/2]
            sumL += sig * std::cos(angle);
            sumR += sig * std::sin(angle);
        }

        // Voiced-gated stereo breath halo on harmony choir
        const double modMs = 0.45 * p.driftAmount01;
        const double dAirL = std::clamp((baseMs * 0.86 + modMs * airModVal[0]) * msToSamp, 1.0, maxDel);
        const double dAirR = std::clamp((baseMs * 1.18 + modMs * airModVal[1]) * msToSamp, 1.0, maxDel);
        const double airScale = std::clamp(p.airBlend01, 0.0, 1.0) * (activeCount > 0 ? 1.0 : 0.0);

        Output out {};
        out.harmSinesL = sumL;
        out.harmSinesR = sumR;
        out.harmAirL   = readDelayLinear(airDelayBuf[0], dAirL) * airScale;
        out.harmAirR   = readDelayLinear(airDelayBuf[1], dAirR) * airScale;

        delayWritePos = (delayWritePos + 1) & (kDelayBufSize - 1);
        return out;
    }

    double getLiveSlotFreqHz(int slot) const noexcept
    {
        return liveSlotFreqHz[static_cast<size_t>(std::clamp(slot, 0, kNumSlots - 1))];
    }

    double getLiveSlotSemitones(int slot) const noexcept
    {
        return liveSlotSemis[static_cast<size_t>(std::clamp(slot, 0, kNumSlots - 1))];
    }

    bool isLiveSlotActive(int slot) const noexcept
    {
        return liveSlotActive[static_cast<size_t>(std::clamp(slot, 0, kNumSlots - 1))];
    }

private:
    void rebuildReconstructedAmps(double timbreLock01,
                                  double formantVar01,
                                  double spread01,
                                  int nHarm) noexcept
    {
        reconstructFrameVoices(curFrameA, slotRatioA, slotActivePrev, timbreLock01, formantVar01, spread01, nHarm, voiceAmpA);
        reconstructFrameVoices(curFrameB, slotRatioB, slotActiveCur,  timbreLock01, formantVar01, spread01, nHarm, voiceAmpB);
    }

    void reconstructFrameVoices(const SpectralFrame& fr,
                                const std::array<double, kNumSlots>& ratios,
                                const std::array<bool, kNumSlots>& activeFlags,
                                double timbreLock01,
                                double formantVar01,
                                double spread01,
                                int nHarm,
                                std::array<std::array<double, kMaxHarmonics>, kTotalVoices>& dest) const noexcept
    {
        if (fr.confidence < 0.20 || fr.voicedHarmRms <= 1e-7)
        {
            for (int v = 0; v < kTotalVoices; ++v)
                dest[static_cast<size_t>(v)].fill(0.0);
            return;
        }

        // Subtle distinct vocal-tract individuality across the 6 choral harmony voices
        static constexpr double vFormDir[kTotalVoices] = { -0.80, 0.72, -0.52, 0.88, -0.95, 0.62 };
        const double nyqTaperStart = 0.37 * fs;
        const double nyqTaperEnd   = 0.43 * fs;
        const double invTaperSpan  = 1.0 / std::max(nyqTaperEnd - nyqTaperStart, 1.0);
        const double srcE = fr.voicedHarmRms * fr.voicedHarmRms;

        for (int s = 0; s < kNumSlots; ++s)
        {
            const double ratio = ratios[static_cast<size_t>(s)];
            const bool active = activeFlags[static_cast<size_t>(s)];

            for (int sub = 0; sub < kSubVoices; ++sub)
            {
                const int v = s * kSubVoices + sub;
                const size_t vu = static_cast<size_t>(v);
                dest[vu].fill(0.0);
                if (!active)
                    continue;

                // Combine user Formant Var with gentle natural choral individuality scaled by spread
                const double tractShiftOct = vFormDir[v] * (formantVar01 * 0.20 + spread01 * 0.045);
                const double invAlpha = std::pow(2.0, -tractShiftOct);

                double newE = 0.0;
                for (int k = 0; k < nHarm; ++k)
                {
                    const size_t ku = static_cast<size_t>(k);
                    const double rawAmp = fr.partialAmp[ku];
                    const double relRatio = fr.harmRelRatio[ku];
                    if (rawAmp <= 1e-7 && relRatio <= 1e-7)
                        continue;

                    const double fTarget = fr.partialFreq[ku] * ratio;
                    if (fTarget >= nyqTaperEnd)
                        continue;

                    // Core Timbre-Preserving Harmonic Reconstruction Equation:
                    // Evaluate source True Spectral Envelope E(f) at shifted partial's exact physical Hz,
                    // then modulate by the source's harmonic-index relationship ratio R_k!
                    const double envAmp = fr.sampleEnvLinear(fTarget * invAlpha);
                    const double formantLockedAmp = envAmp * relRatio;

                    // Continuous blend: 0% raw harmonic transpose .. 100% full formant+harmonic lock
                    double amp = rawAmp + timbreLock01 * (formantLockedAmp - rawAmp);

                    // Smooth anti-aliasing upper Nyquist taper
                    if (fTarget > nyqTaperStart)
                    {
                        const double u = std::clamp((nyqTaperEnd - fTarget) * invTaperSpan, 0.0, 1.0);
                        amp *= u;
                    }

                    amp = std::max(0.0, amp);
                    dest[vu][ku] = amp;
                    newE += amp * amp;
                }

                // Preserve consistent musical loudness across any interval (-Oct .. +Oct)
                if (srcE > 1e-12 && newE > 1e-12)
                {
                    const double norm = std::clamp(std::sqrt(srcE / newE), 0.45, 3.0);
                    for (int k = 0; k < nHarm; ++k)
                        dest[vu][static_cast<size_t>(k)] *= norm;
                }
            }
        }
    }

    inline double fastSinLut(double phaseNorm) const noexcept
    {
        const int i0 = static_cast<int>(phaseNorm) & kSinTableMask;
        const double frac = phaseNorm - std::floor(phaseNorm);
        return sinTable[static_cast<size_t>(i0)] + frac * (sinTable[static_cast<size_t>(i0 + 1)] - sinTable[static_cast<size_t>(i0)]);
    }

    inline double fastCosPi(double t01) const noexcept
    {
        return fastSinLut((0.25 + 0.5 * t01) * static_cast<double>(kSinTableSize));
    }

    inline double readDelayLinear(const std::vector<double>& buf, double delaySamp) const noexcept
    {
        const double readPos = static_cast<double>(delayWritePos) - delaySamp;
        const int i0 = static_cast<int>(std::floor(readPos));
        const double frac = readPos - static_cast<double>(i0);
        const int idx0 = i0 & (kDelayBufSize - 1);
        const int idx1 = (i0 + 1) & (kDelayBufSize - 1);
        return buf[static_cast<size_t>(idx0)] + frac * (buf[static_cast<size_t>(idx1)] - buf[static_cast<size_t>(idx0)]);
    }

    double fs = 48000.0;
    double invFs = 1.0 / 48000.0;
    int H = 512;
    double invH = 1.0 / 512.0;

    HarmonyScaleMapper mapper;
    int hopSampleIdx = 0;
    int ctrlCounter = 0;
    double slotGainAlpha = 0.0012;
    double smoothConf = 0.0;

    SpectralFrame curFrameA, curFrameB;
    bool hasPrevRatio = false;
    std::array<bool,   kNumSlots> slotActivePrev {};
    std::array<bool,   kNumSlots> slotActiveCur  {};
    std::array<bool,   kNumSlots> slotJump       {};
    std::array<double, kNumSlots> slotRatioA     {};
    std::array<double, kNumSlots> slotRatioB     {};
    std::array<double, kNumSlots> slotSemisA     {};
    std::array<double, kNumSlots> slotSemisB     {};
    std::array<double, kNumSlots> slotSmoothGain {};

    std::array<double, kNumSlots> liveSlotFreqHz {};
    std::array<double, kNumSlots> liveSlotSemis  {};
    std::array<bool,   kNumSlots> liveSlotActive {};

    std::array<double, kSinTableSize + 1> sinTable {};
    std::array<double, kMaxHarmonics> tiltGains {};
    double lastTiltDb = -999.0;
    bool   cacheDirty = true;
    double cachedTimbreLock = -999.0;
    double cachedFormantVar = -999.0;
    double cachedSpread     = -999.0;
    int    cachedNHarm      = -1;

    std::array<std::array<double, kMaxHarmonics>, kTotalVoices> voiceAmpA {};
    std::array<std::array<double, kMaxHarmonics>, kTotalVoices> voiceAmpB {};
    std::array<std::array<double, kMaxHarmonics>, kTotalVoices> phaseMain {};
    std::array<std::array<double, kMaxHarmonics>, kTotalVoices> phaseDeath {};
    std::array<double, kTotalVoices> vDetRatio {};

    double driftPh[kTotalVoices][2] {};
    double driftInc[kTotalVoices][2] {};
    double airModPh[2] {};
    double airModInc[2] {};
    double airModVal[2] {};

    std::vector<double> voiceDelayBuf[kTotalVoices];
    std::vector<double> airDelayBuf[2];
    int delayWritePos = 0;
};

} // namespace choirfairy2
