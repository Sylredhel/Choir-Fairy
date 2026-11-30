#pragma once
#include "SpectralFrameAnalyzer.h"
#include <array>
#include <cmath>
#include <algorithm>

namespace choirfairy2
{

/**
 * High-speed Lookahead McAulay-Quatieri SMS 2/4-Voice Stereo Choir Synthesizer (v2.1).
 *
 * Features:
 *   - 4 independent per-voice micro-delay lines BEFORE stereo panning (zero unintended Haas self-copying!)
 *   - Continuous Formant Variance (0% = clone studio doubler .. 100% = distinct multi-singer vocal tract timbres)
 *   - 4096-entry linear-interpolated sine LUT (THD < -135 dB) & hop-cached tilt/formant gains
 */
class SmsChoirSynth
{
public:
    static constexpr int kMaxVoices    = 4;
    static constexpr int kDelayBufSize = 16384; // Supports up to 85 ms @ 192 kHz with zero clamping
    static constexpr int kSinTableSize = 4096;
    static constexpr int kSinTableMask = kSinTableSize - 1;

    struct Output
    {
        double wetSinesL;
        double wetSinesR;
        double wetAirL;
        double wetAirR;
    };

    SmsChoirSynth()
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

        // 4 independent slow organic vocal pitch-drift LFO pairs (Hz), updated every 8 samples
        static constexpr double f1[4] = { 0.37, 0.51, 0.43, 0.63 };
        static constexpr double f2[4] = { 1.09, 1.31, 0.97, 1.47 };
        for (int v = 0; v < kMaxVoices; ++v)
        {
            driftInc[v][0] = 6.283185307179586 * f1[v] * invFs * 8.0;
            driftInc[v][1] = 6.283185307179586 * f2[v] * invFs * 8.0;
        }

        airModInc[0] = 6.283185307179586 * 0.33 * invFs * 8.0;
        airModInc[1] = 6.283185307179586 * 0.47 * invFs * 8.0;
        voiceBlendAlpha = 1.0 - std::exp(-1.0 / (0.015 * fs));

        reset();
    }

    void reset()
    {
        hopSampleIdx = 0;
        ctrlCounter = 0;
        isJumpHop = false;
        voiceBlendInit = false;
        fourVoiceBlend = 0.0;
        curFrameA = SpectralFrame {};
        curFrameB = SpectralFrame {};
        lastTiltDb = -999.0;
        cachedFormantVar = -999.0;
        cachedFormantNHarm = -1;
        tiltGains.fill(1.0);
        vDetRatio.fill(1.0);
        airModVal[0] = 0.0;
        airModVal[1] = 0.0;

        for (int v = 0; v < kMaxVoices; ++v)
        {
            driftPh[v][0] = 0.7 + 1.6 * v;
            driftPh[v][1] = 1.9 + 1.1 * v;
            voiceDelayBuf[v].fill(0.0);
            voiceAmpA[static_cast<size_t>(v)].fill(0.0);
            voiceAmpB[static_cast<size_t>(v)].fill(0.0);
            for (int k = 0; k < kMaxHarmonics; ++k)
            {
                const double ph = std::fmod(0.61803398875 * (k + 1) + 0.271828 * (v + 1), 1.0)
                                * static_cast<double>(kSinTableSize);
                phaseMain[v][static_cast<size_t>(k)]  = ph;
                phaseDeath[v][static_cast<size_t>(k)] = ph;
            }
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            airDelayBuf[ch].fill(0.0);
            airModPh[ch] = 0.4 + 2.3 * ch;
        }
        delayWritePos = 0;
    }

    void beginHop(const SpectralFrame& frameA, const SpectralFrame& frameB) noexcept
    {
        curFrameA = frameA;
        curFrameB = frameB;
        hopSampleIdx = 0;
        // Force formant envelope refresh on new frame pair
        cachedFormantVar = -999.0;

        const bool aVoiced = (frameA.confidence > 0.20);
        const bool bVoiced = (frameB.confidence > 0.20);
        if (aVoiced && bVoiced)
        {
            const double diffSemis = std::abs(12.0 * std::log2(
                std::max(frameB.cleanF0, 20.0) / std::max(frameA.cleanF0, 20.0)));
            isJumpHop = (diffSemis > 0.75);
        }
        else
        {
            isJumpHop = (aVoiced != bVoiced);
        }

        if (isJumpHop)
            phaseDeath = phaseMain;
    }

    inline Output processSample(double airInL, double airInR,
                                int numHarmonics,
                                bool fourVoiceChoir,
                                double detuneCents,
                                double timingMs,
                                double driftAmount01,
                                double tiltDb,
                                double airBlend,
                                double formantVar01) noexcept
    {
        const double t = std::clamp(static_cast<double>(hopSampleIdx) * invH, 0.0, 1.0);
        if (hopSampleIdx < H)
            ++hopSampleIdx;

        const int nHarm = std::clamp(numHarmonics, 1, kMaxHarmonics);

        // Smooth 15 ms crossfade for 2-VOICE <-> 4-VOICE switching (zero clicks or delay jumps!)
        const double tgtFour = fourVoiceChoir ? 1.0 : 0.0;
        if (!voiceBlendInit)
        {
            fourVoiceBlend = tgtFour;
            voiceBlendInit = true;
        }
        else
        {
            fourVoiceBlend += voiceBlendAlpha * (tgtFour - fourVoiceBlend);
        }
        const int numVoices = (fourVoiceBlend > 1e-4) ? 4 : 2;

        // Recompute harmonic tilt table only when tiltDb changes
        if (std::abs(tiltDb - lastTiltDb) > 1e-4)
        {
            lastTiltDb = tiltDb;
            const double slope = tiltDb / 18.0;
            for (int k = 0; k < kMaxHarmonics; ++k)
                tiltGains[static_cast<size_t>(k)] = std::pow(10.0, (slope * std::log2(static_cast<double>(k + 1))) * 0.05);
        }

        // Recompute per-voice formant-shifted spectral envelopes when hop or formantVar changes
        const double fVar = std::clamp(formantVar01, 0.0, 1.0);
        if (std::abs(fVar - cachedFormantVar) > 0.002 || nHarm != cachedFormantNHarm)
        {
            cachedFormantVar   = fVar;
            cachedFormantNHarm = nHarm;
            buildVoiceFormantTable(curFrameA, fVar, nHarm, voiceAmpA);
            buildVoiceFormantTable(curFrameB, fVar, nHarm, voiceAmpB);
        }

        static constexpr double vDetScale[4] = { -1.0,  1.0, -0.42,  0.46 };
        static constexpr double vGainL[4]    = {  1.0,  0.0,  0.80,  0.28 };
        static constexpr double vGainR[4]    = {  0.0,  1.0,  0.28,  0.80 };
        const double voiceNorm = 1.0 + fourVoiceBlend * (0.58 - 1.0);

        // Update slow LFO pitch-drift ratios & air chorus mod every 8 samples (6 kHz control rate!)
        if ((ctrlCounter++ & 7) == 0)
        {
            for (int v = 0; v < kMaxVoices; ++v)
            {
                driftPh[v][0] += driftInc[v][0];
                driftPh[v][1] += driftInc[v][1];
                if (driftPh[v][0] >= 6.283185307179586) driftPh[v][0] -= 6.283185307179586;
                if (driftPh[v][1] >= 6.283185307179586) driftPh[v][1] -= 6.283185307179586;

                const double wander = driftAmount01 * 12.5
                    * (0.65 * std::sin(driftPh[v][0]) + 0.35 * std::sin(driftPh[v][1]));
                vDetRatio[static_cast<size_t>(v)] = std::pow(2.0, (detuneCents * vDetScale[v] + wander) / 1200.0);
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
        const double fadeIn  = isJumpHop ? (0.5 - 0.5 * fastCosPi(t)) : t;
        const double fadeOut = 1.0 - fadeIn;

        double voiceOut[kMaxVoices] = { 0.0, 0.0, 0.0, 0.0 };

        for (int k = 0; k < nHarm; ++k)
        {
            const size_t ku = static_cast<size_t>(k);
            const double tGain = tiltGains[ku] * voiceNorm;

            if (!isJumpHop)
            {
                const double fBase = curFrameA.partialFreq[ku] + t * (curFrameB.partialFreq[ku] - curFrameA.partialFreq[ku]);

                for (int v = 0; v < numVoices; ++v)
                {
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
                const double fOld = curFrameA.partialFreq[ku];
                const double fNew = curFrameB.partialFreq[ku];

                for (int v = 0; v < numVoices; ++v)
                {
                    const size_t vu = static_cast<size_t>(v);
                    const double ampOld = voiceAmpA[vu][ku] * fadeOut * tGain;
                    const double ampNew = voiceAmpB[vu][ku] * fadeIn  * tGain;
                    if (ampOld <= 1e-6 && ampNew <= 1e-6)
                        continue;

                    const double ratio = vDetRatio[vu];
                    double s = 0.0;
                    if (ampOld > 1e-6)
                    {
                        const double fVO = std::min(fOld * ratio, maxFreq);
                        double phD = phaseDeath[vu][ku] + fVO * tableScale;
                        if (phD >= static_cast<double>(kSinTableSize)) phD -= static_cast<double>(kSinTableSize);
                        phaseDeath[vu][ku] = phD;
                        s += ampOld * fastSinLut(phD);
                    }
                    if (ampNew > 1e-6)
                    {
                        const double fVN = std::min(fNew * ratio, maxFreq);
                        double phM = phaseMain[vu][ku] + fVN * tableScale;
                        if (phM >= static_cast<double>(kSinTableSize)) phM -= static_cast<double>(kSinTableSize);
                        phaseMain[vu][ku] = phM;
                        s += ampNew * fastSinLut(phM);
                    }
                    voiceOut[v] += s;
                }
            }
        }

        // Write each voice into its OWN independent micro-delay buffer BEFORE stereo panning!
        for (int v = 0; v < kMaxVoices; ++v)
            voiceDelayBuf[v][static_cast<size_t>(delayWritePos)] = voiceOut[v];

        airDelayBuf[0][static_cast<size_t>(delayWritePos)] = airInL;
        airDelayBuf[1][static_cast<size_t>(delayWritePos)] = airInR;

        const double baseMs = std::clamp(timingMs, 0.5, 42.0);
        const double maxDel = static_cast<double>(kDelayBufSize - 4);
        const double msToSamp = 0.001 * fs;

        const double modMs = 0.50 * driftAmount01;
        const double dAirL1 = std::clamp((baseMs * 0.76 + modMs * airModVal[0]) * msToSamp, 1.0, maxDel);
        const double dAirR1 = std::clamp((baseMs * 1.22 + modMs * airModVal[1]) * msToSamp, 1.0, maxDel);

        // Unified per-voice micro-delay multipliers across 2-Voice & 4-Voice (zero delay jump on switch!)
        static constexpr double vTimeMult[4] = { 0.76, 1.22, 0.42, 0.64 };
        const double dV0 = std::clamp(baseMs * vTimeMult[0] * msToSamp, 1.0, maxDel);
        const double dV1 = std::clamp(baseMs * vTimeMult[1] * msToSamp, 1.0, maxDel);

        Output out {};
        double sL = readDelayLinear(voiceDelayBuf[0], dV0);
        double sR = readDelayLinear(voiceDelayBuf[1], dV1);

        if (fourVoiceBlend > 1e-4)
        {
            const double dV2 = std::clamp(baseMs * vTimeMult[2] * msToSamp, 1.0, maxDel);
            const double dV3 = std::clamp(baseMs * vTimeMult[3] * msToSamp, 1.0, maxDel);
            const double v2 = readDelayLinear(voiceDelayBuf[2], dV2) * fourVoiceBlend;
            const double v3 = readDelayLinear(voiceDelayBuf[3], dV3) * fourVoiceBlend;
            sL += v2 * vGainL[2] + v3 * vGainL[3];
            sR += v2 * vGainR[2] + v3 * vGainR[3];
        }
        out.wetSinesL = sL;
        out.wetSinesR = sR;

        const double airTap1L = readDelayLinear(airDelayBuf[0], dAirL1);
        const double airTap1R = readDelayLinear(airDelayBuf[1], dAirR1);
        double airTap2L = 0.0, airTap2R = 0.0;
        if (fourVoiceBlend > 1e-4)
        {
            const double dAirL2 = std::clamp((baseMs * 0.44 - modMs * 0.7 * airModVal[1]) * msToSamp, 1.0, maxDel);
            const double dAirR2 = std::clamp((baseMs * 0.62 + modMs * 0.7 * airModVal[0]) * msToSamp, 1.0, maxDel);
            airTap2L = readDelayLinear(airDelayBuf[0], dAirL2);
            airTap2R = readDelayLinear(airDelayBuf[1], dAirR2);
        }
        const double airW1 = 1.0 + fourVoiceBlend * (0.64 - 1.0);
        const double airW2 = 0.44 * fourVoiceBlend;
        out.wetAirL = (airW1 * airTap1L + airW2 * airTap2L) * airBlend;
        out.wetAirR = (airW1 * airTap1R + airW2 * airTap2R) * airBlend;

        delayWritePos = (delayWritePos + 1) & (kDelayBufSize - 1);
        return out;
    }

private:
    static void buildVoiceFormantTable(const SpectralFrame& fr,
                                       double formantVar01,
                                       int nHarm,
                                       std::array<std::array<double, kMaxHarmonics>, kMaxVoices>& dest) noexcept
    {
        if (formantVar01 <= 1e-4)
        {
            for (int v = 0; v < kMaxVoices; ++v)
                dest[static_cast<size_t>(v)] = fr.partialAmp;
            return;
        }

        // Per-voice vocal-tract length shift directions (warmer/deeper vs brighter/higher formants)
        static constexpr double vFormDir[4] = { -1.0, 0.92, -0.45, 0.52 };

        double origE = 0.0;
        for (int k = 0; k < nHarm; ++k)
        {
            const double a = fr.partialAmp[static_cast<size_t>(k)];
            origE += a * a;
        }

        const int maxIdx = std::max(0, nHarm - 1);
        for (int v = 0; v < kMaxVoices; ++v)
        {
            const size_t vu = static_cast<size_t>(v);
            dest[vu].fill(0.0);

            const double alpha = std::pow(2.0, vFormDir[v] * formantVar01 * 0.24);
            const double invAlpha = 1.0 / alpha;

            double newE = 0.0;
            for (int k = 0; k < nHarm; ++k)
            {
                // Resample vocal-tract spectral envelope E(f) at f_src = ((k + 1) * f0) / alpha
                const double idxSrc = static_cast<double>(k + 1) * invAlpha - 1.0;
                double val = 0.0;
                if (idxSrc <= 0.0)
                {
                    val = fr.partialAmp[0];
                }
                else if (idxSrc >= static_cast<double>(maxIdx))
                {
                    const double over = idxSrc - static_cast<double>(maxIdx);
                    val = fr.partialAmp[static_cast<size_t>(maxIdx)] * std::max(0.0, 1.0 - 0.35 * over);
                }
                else
                {
                    const int i0 = static_cast<int>(idxSrc);
                    const double frac = idxSrc - static_cast<double>(i0);
                    val = fr.partialAmp[static_cast<size_t>(i0)] * (1.0 - frac)
                        + fr.partialAmp[static_cast<size_t>(i0 + 1)] * frac;
                }
                dest[vu][static_cast<size_t>(k)] = val;
                newE += val * val;
            }

            // Preserve RMS loudness across formant shifts so sweeping 0..100% stays level-matched
            if (origE > 1e-12 && newE > 1e-12)
            {
                const double norm = std::clamp(std::sqrt(origE / newE), 0.65, 1.55);
                for (int k = 0; k < nHarm; ++k)
                    dest[vu][static_cast<size_t>(k)] *= norm;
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

    inline double readDelayLinear(const std::array<double, kDelayBufSize>& buf, double delaySamp) const noexcept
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

    int hopSampleIdx = 0;
    int ctrlCounter = 0;
    bool isJumpHop = false;
    bool voiceBlendInit = false;
    double fourVoiceBlend = 0.0;
    double voiceBlendAlpha = 0.0014;
    SpectralFrame curFrameA, curFrameB;

    std::array<double, kSinTableSize + 1> sinTable {};
    std::array<double, kMaxHarmonics> tiltGains {};
    double lastTiltDb = -999.0;
    double cachedFormantVar = -999.0;
    int    cachedFormantNHarm = -1;

    std::array<std::array<double, kMaxHarmonics>, kMaxVoices> voiceAmpA {};
    std::array<std::array<double, kMaxHarmonics>, kMaxVoices> voiceAmpB {};
    std::array<std::array<double, kMaxHarmonics>, kMaxVoices> phaseMain {};
    std::array<std::array<double, kMaxHarmonics>, kMaxVoices> phaseDeath {};
    std::array<double, kMaxVoices> vDetRatio {};

    double driftPh[kMaxVoices][2] {};
    double driftInc[kMaxVoices][2] {};
    double airModPh[2] {};
    double airModInc[2] {};
    double airModVal[2] {};

    std::array<double, kDelayBufSize> voiceDelayBuf[kMaxVoices] {};
    std::array<double, kDelayBufSize> airDelayBuf[2] {};
    int delayWritePos = 0;
};

} // namespace choirfairy2
