#pragma once
#include "FftRadix2.h"
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace choirfairy2
{

static constexpr int    kMaxHarmonics = 20;
static constexpr int    kEnvHarmonics = 32;     // Extended partial scan for full F1/F2/F3 vocal-tract coverage
static constexpr int    kEnvBins      = 64;     // Log-frequency True Spectral Envelope resolution
static constexpr double kEnvMinHz     = 45.0;
static constexpr double kEnvMaxHz     = 15000.0;

struct SpectralFrame
{
    double rawF0         = 180.0;  // Raw estimated fundamental (Hz)
    double cleanF0       = 180.0;  // Non-causal lookahead-cleaned fundamental (Hz)
    double confidence    = 0.0;    // Voicing confidence [0..1]
    double lowCutHz      = 60.0;   // Target tracking low-cut frequency (Hz)
    double airXoverHz    = 3600.0; // Target high-band air crossover (Hz)
    double voicedHarmRms = 0.0;    // RMS loudness of tracked voiced harmonics H1..HN

    std::array<double, kMaxHarmonics> partialFreq  {}; // Exact measured partial freq f_k (Hz)
    std::array<double, kMaxHarmonics> partialAmp   {}; // Noise-floored partial amp A_k
    std::array<double, kMaxHarmonics> harmRelRatio {}; // Harmonic-index relationship ratio R_k = A_k / E(k*f0)
    std::array<double, kEnvBins>      envLog       {}; // Smooth log-amplitude True Spectral Envelope E(f)

    // Evaluate continuous vocal-tract / body spectral envelope E(f) in linear amplitude at any frequency (Hz)
    inline double sampleEnvLinear(double freqHz) const noexcept
    {
        static const double kInvLogSpan = 1.0 / std::log(kEnvMaxHz / kEnvMinHz);
        if (freqHz <= kEnvMinHz)
        {
            const double octBelow = std::log2(kEnvMinHz / std::max(freqHz, 12.0));
            const double drop = std::min(0.69314718, 0.34657359 * octBelow); // Gentle -3 dB/oct shelf, max -6 dB
            return std::exp(envLog[0] - drop);
        }
        if (freqHz >= kEnvMaxHz)
        {
            const double octAbove = std::log2(freqHz / kEnvMaxHz);
            return std::exp(envLog[kEnvBins - 1] - 1.38629436 * octAbove); // Smooth -12 dB/oct rolloff above 15 kHz
        }

        const double pos = std::log(freqHz / kEnvMinHz) * kInvLogSpan * static_cast<double>(kEnvBins - 1);
        const int i0 = std::clamp(static_cast<int>(pos), 0, kEnvBins - 2);
        const double frac = pos - static_cast<double>(i0);
        const double logVal = envLog[static_cast<size_t>(i0)] * (1.0 - frac)
                            + envLog[static_cast<size_t>(i0 + 1)] * frac;
        return std::exp(logVal);
    }
};

/**
 * High-precision centered stereo frame analyzer (11.7 Hz/bin across 44.1..96 kHz).
 *
 * Uses stereo power magnitude sqrt(0.5*(|L|^2 + |R|^2)) and anti-cancellation YIN fallback
 * so wide/out-of-phase stereo signals never drop out, plus both octave-up (2*f0) and
 * octave-down (0.5*f0) spectral harmonic verification.
 *
 * v2.2 Upgrade: Extracts a 64-bin log-frequency True Spectral Envelope E(f) and
 * harmonic-index relationship profile R_k = A_k / E(k*f0) for timbre-preserving
 * harmonic reconstruction harmonization (zero chipmunk/monster formant shift).
 */
class SpectralFrameAnalyzer
{
public:
    void prepare(double sampleRate, int fftSize)
    {
        fs = std::max(sampleRate, 8000.0);
        N  = fftSize;
        numBins = N / 2 + 1;
        binHz = fs / static_cast<double>(N);

        decimFactor = std::max(1, static_cast<int>(std::round(fs / 12000.0)));
        decimFs = fs / static_cast<double>(decimFactor);

        // Precompute log-frequency bin centers for the 64-bin True Spectral Envelope
        const double logSpan = std::log(kEnvMaxHz / kEnvMinHz);
        for (int i = 0; i < kEnvBins; ++i)
        {
            const double u = static_cast<double>(i) / static_cast<double>(kEnvBins - 1);
            envBinFreqHz[static_cast<size_t>(i)] = kEnvMinHz * std::exp(u * logSpan);
            envBinLogFreq[static_cast<size_t>(i)] = std::log(envBinFreqHz[static_cast<size_t>(i)]);
        }

        // Pre-allocate scratch buffers (100% RT-safe, zero allocations in processBlock!)
        decimBuf.resize(static_cast<size_t>(N / decimFactor + 4), 0.0);
        cmndfBuf.resize(400, 1.0);
        magSpec.resize(static_cast<size_t>(numBins), 0.0);
        logMagSpec.resize(static_cast<size_t>(numBins), -120.0);
    }

    /**
     * Analyze a centered N-sample stereo time-domain frame & its pre-computed Hann-windowed stereo spectra.
     */
    void analyzeFrame(const double* timeL, const double* timeR,
                      const double* hannReL, const double* hannImL,
                      const double* hannReR, const double* hannImR,
                      double minF0Hz, double maxF0Hz,
                      int numHarmonics,
                      SpectralFrame& outFrame) noexcept
    {
        // 1. Compute calibrated single-sided stereo power amplitude & log-magnitude spectra
        const double ampScale = 4.0 / static_cast<double>(N);
        for (int b = 0; b < numBins; ++b)
        {
            const double mL = std::hypot(hannReL[b], hannImL[b]) * ampScale;
            const double mR = std::hypot(hannReR[b], hannImR[b]) * ampScale;
            const double m  = std::sqrt(0.5 * (mL * mL + mR * mR));
            magSpec[static_cast<size_t>(b)]    = m;
            logMagSpec[static_cast<size_t>(b)] = std::log(std::max(m, 1e-12));
        }

        // 2. Center-window stereo power RMS silence gate (~ -58 dBFS) & anti-cancellation YIN polarity
        const int halfN = N / 2;
        const int centerStart = halfN - (N / 4);
        const int centerLen   = N / 2;
        double powerStereo = 0.0;
        double sumEnergy   = 0.0;
        double diffEnergy  = 0.0;
        for (int i = 0; i < centerLen; ++i)
        {
            const double sL = timeL[centerStart + i];
            const double sR = timeR[centerStart + i];
            powerStereo += 0.5 * (sL * sL + sR * sR);
            const double mSum  = 0.5 * (sL + sR);
            const double mDiff = 0.5 * (sL - sR);
            sumEnergy  += mSum  * mSum;
            diffEnergy += mDiff * mDiff;
        }
        const double rms = std::sqrt(powerStereo / static_cast<double>(centerLen));
        if (rms < 0.0012)
        {
            clearUnvoicedFrame(outFrame);
            return;
        }

        const double yinRSign = (sumEnergy >= 0.45 * diffEnergy) ? 1.0 : -1.0;

        // 3. Decimate the centered portion with simple boxcar anti-aliasing + DC/sub-rumble removal
        const double fMin = std::clamp(minF0Hz, 40.0, 400.0);
        const double fMax = std::clamp(maxF0Hz, fMin + 40.0, 1500.0);

        const int decLen = N / decimFactor;
        const int neededSrc = decLen * decimFactor;
        const int srcOffset = std::max(0, (N - neededSrc) / 2);

        const double hpAlpha = std::exp(-6.283185307179586 * std::clamp(fMin * 0.72, 28.0, 240.0) / decimFs);
        double hpSt = 0.0, hpPrev = 0.0;
        const double invDec = 0.5 / static_cast<double>(decimFactor);

        for (int d = 0; d < decLen; ++d)
        {
            double acc = 0.0;
            const int base = srcOffset + d * decimFactor;
            for (int m = 0; m < decimFactor; ++m)
                acc += timeL[base + m] + yinRSign * timeR[base + m];
            const double raw = acc * invDec;
            if (d == 0)
                hpPrev = raw;
            const double hp = hpAlpha * (hpSt + raw - hpPrev);
            hpPrev = raw;
            hpSt   = hp;
            decimBuf[static_cast<size_t>(d)] = hp;
        }

        // 4. Centered YIN (CMNDF) right around the middle of decimBuf!
        const int maxAllowedTau = std::min(380, std::max(16, decLen - 84));
        const int tauMin = std::clamp(static_cast<int>(std::floor(decimFs / fMax)), 6, maxAllowedTau - 2);
        const int tauMax = std::clamp(static_cast<int>(std::ceil(decimFs / fMin)), tauMin + 2, maxAllowedTau);
        const int yinWin = std::clamp(decLen - (tauMax + 1) - 4, 32, 192);
        const int centerIdx = decLen / 2;
        const int halfWin   = yinWin / 2;

        cmndfBuf[0] = 1.0;
        double runningSum = 0.0;
        for (int tau = 1; tau <= tauMax + 1; ++tau)
        {
            const int halfTau = tau / 2;
            const int maxStart = std::max(0, decLen - yinWin - tau - 1);
            const int startA = std::clamp(centerIdx - halfWin - halfTau, 0, maxStart);
            double sum = 0.0;
            for (int j = 0; j < yinWin; ++j)
            {
                const double diff = decimBuf[static_cast<size_t>(startA + j)]
                                  - decimBuf[static_cast<size_t>(startA + j + tau)];
                sum += diff * diff;
            }
            runningSum += sum;
            cmndfBuf[static_cast<size_t>(tau)] = (runningSum > 1e-12)
                ? (sum * static_cast<double>(tau) / runningSum)
                : 1.0;
        }

        // Find first strong YIN minimum
        constexpr double yinThresh = 0.22;
        int bestTau = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (cmndfBuf[static_cast<size_t>(tau)] < yinThresh)
            {
                while (tau + 1 <= tauMax && cmndfBuf[static_cast<size_t>(tau + 1)] < cmndfBuf[static_cast<size_t>(tau)])
                    ++tau;
                bestTau = tau;
                break;
            }
        }
        if (bestTau < 0)
        {
            double minVal = 10.0;
            for (int tau = tauMin; tau <= tauMax; ++tau)
            {
                if (cmndfBuf[static_cast<size_t>(tau)] < minVal)
                {
                    minVal = cmndfBuf[static_cast<size_t>(tau)];
                    bestTau = tau;
                }
            }
        }

        if (bestTau <= 1 || bestTau > tauMax)
        {
            clearUnvoicedFrame(outFrame);
            return;
        }

        // Exact parabolic interpolation on YIN dip (correct downward-parabola sign!)
        const double y0 = cmndfBuf[static_cast<size_t>(bestTau - 1)];
        const double y1 = cmndfBuf[static_cast<size_t>(bestTau)];
        const double y2 = cmndfBuf[static_cast<size_t>(bestTau + 1)];
        const double denom = 2.0 * (y0 - 2.0 * y1 + y2);
        double refinedTau = static_cast<double>(bestTau);
        if (denom > 1e-12)
            refinedTau += std::clamp((y0 - y2) / denom, -0.5, 0.5);

        double candF0 = std::clamp(decimFs / std::max(refinedTau, 2.0), fMin, fMax);

        // 5. Hybrid Spectral Harmonic Verification (Eliminates BOTH octave-up and octave-down errors!)
        auto harmonicScore = [&](double fTest) -> double
        {
            double oddEnergy = 0.0, evenEnergy = 0.0, valleyEnergy = 0.0;
            for (int k = 1; k <= 6; ++k)
            {
                const double fk = fTest * static_cast<double>(k);
                if (fk >= 0.42 * fs) break;
                const double pk = localPeakMag(fk, 0.25 * fTest);
                const double vl = localPeakMag(fk + 0.5 * fTest, 0.15 * fTest);
                const double w  = 1.0 / std::sqrt(static_cast<double>(k));
                if (k & 1) oddEnergy  += pk * w;
                else       evenEnergy += pk * w;
                valleyEnergy += vl * w;
            }
            const double totalHarm = oddEnergy + evenEnergy;
            const double oddRatio = oddEnergy / std::max(totalHarm, 1e-9);
            const double snrBonus = totalHarm / std::max(valleyEnergy + 1e-5, 1e-5);
            return totalHarm * (0.35 + 0.65 * std::min(1.0, oddRatio * 2.4)) * std::min(snrBonus, 12.0);
        };

        const double scoreBase = harmonicScore(candF0);
        bool shiftedUp = false;
        if (candF0 * 2.0 <= fMax)
        {
            const double magH1 = localPeakMag(candF0, 0.22 * candF0);
            const double magH2 = localPeakMag(candF0 * 2.0, 0.22 * candF0);
            if (magH1 < 0.22 * magH2 && harmonicScore(candF0 * 2.0) > scoreBase * 1.15)
            {
                candF0 *= 2.0;
                shiftedUp = true;
            }
        }
        if (!shiftedUp && candF0 * 0.5 >= fMin)
        {
            const double halfF0 = candF0 * 0.5;
            const double magSub = localPeakMag(halfF0, 0.22 * halfF0);
            const double magCur = localPeakMag(candF0, 0.22 * candF0);
            if (magSub > 0.28 * magCur && harmonicScore(halfF0) > scoreBase * 1.12)
                candF0 = halfF0;
        }

        const double bestCmndf = cmndfBuf[static_cast<size_t>(bestTau)];
        const double conf = std::clamp(1.0 - (bestCmndf - 0.22) / 0.18, 0.0, 1.0);
        outFrame.confidence = conf;

        if (conf < 0.20)
        {
            clearUnvoicedFrame(outFrame);
            return;
        }

        // 6. Multi-Harmonic Sub-Bin Log-Parabolic f0 Refinement (< 0.5 cent accuracy!)
        double f0Num = 0.0, f0Den = 0.0;
        for (int k = 1; k <= 6; ++k)
        {
            const double fkGuess = candF0 * static_cast<double>(k);
            if (fkGuess >= 0.40 * fs) break;

            double fkMeas = fkGuess, ampMeas = 0.0, prom = 0.0;
            measurePartial(fkGuess, candF0, fkMeas, ampMeas, prom);
            if (prom > 2.2 && ampMeas > 1e-4)
            {
                const double w = ampMeas * static_cast<double>(k) * std::min(prom, 10.0);
                f0Num += w * (fkMeas / static_cast<double>(k));
                f0Den += w;
            }
        }
        const double refinedF0 = (f0Den > 1e-9) ? std::clamp(f0Num / f0Den, fMin, fMax) : candF0;
        outFrame.rawF0   = refinedF0;
        outFrame.cleanF0 = refinedF0;

        // 7. Extract Exact Partial Frequency f_k & Clean Amplitude A_k for H1..H32 (envelope) & H1..HN (synth)
        const int nHarm = std::clamp(numHarmonics, 1, kMaxHarmonics);
        int envMeasCount = 0;
        double maxHarmAmp = 0.0;

        for (int k = 0; k < kEnvHarmonics; ++k)
        {
            const int hk = k + 1;
            const double idealFreq = refinedF0 * static_cast<double>(hk);

            if (idealFreq >= 0.43 * fs)
            {
                if (k < kMaxHarmonics)
                {
                    outFrame.partialFreq[static_cast<size_t>(k)] = idealFreq;
                    outFrame.partialAmp[static_cast<size_t>(k)]  = 0.0;
                }
                break;
            }

            double fkMeas = idealFreq, cleanAmp = 0.0, prominence = 0.0;
            measurePartial(idealFreq, refinedF0, fkMeas, cleanAmp, prominence);

            const double promGate = std::clamp((prominence - 1.15) / 1.15, 0.0, 1.0);
            const double gatedAmp = cleanAmp * promGate * conf;

            envHarmFreq[static_cast<size_t>(k)] = idealFreq;
            envHarmAmp[static_cast<size_t>(k)]  = gatedAmp;
            maxHarmAmp = std::max(maxHarmAmp, gatedAmp);
            envMeasCount = hk;

            if (k < kMaxHarmonics)
            {
                const double maxDev = idealFreq * 0.0128; // ~22 cents
                const double clampedFk = std::clamp(fkMeas, idealFreq - maxDev, idealFreq + maxDev);
                const double trust = std::clamp((prominence - 1.5) / 2.5, 0.0, 1.0);
                outFrame.partialFreq[static_cast<size_t>(k)] = idealFreq + trust * (clampedFk - idealFreq);
                outFrame.partialAmp[static_cast<size_t>(k)]  = (hk <= nHarm) ? gatedAmp : 0.0;
            }
        }

        // Fill any remaining unmeasured partial slots cleanly
        for (int k = envMeasCount; k < kMaxHarmonics; ++k)
        {
            outFrame.partialFreq[static_cast<size_t>(k)] = refinedF0 * static_cast<double>(k + 1);
            outFrame.partialAmp[static_cast<size_t>(k)]  = 0.0;
        }

        // 8. Build True Spectral Envelope E(f) & Harmonic Relationship Ratios R_k = A_k / E(k*f0)
        buildTrueSpectralEnvelope(refinedF0, conf, envMeasCount, maxHarmAmp, nHarm, outFrame);
    }

private:
    static void clearUnvoicedFrame(SpectralFrame& outFrame) noexcept
    {
        outFrame.confidence    = 0.0;
        outFrame.voicedHarmRms = 0.0;
        outFrame.partialAmp.fill(0.0);
        outFrame.harmRelRatio.fill(0.0);
        outFrame.envLog.fill(-16.0);
    }

    void buildTrueSpectralEnvelope(double f0,
                                   double conf,
                                   int measCount,
                                   double maxHarmAmp,
                                   int nHarm,
                                   SpectralFrame& outFrame) noexcept
    {
        if (measCount <= 0 || maxHarmAmp <= 1e-7)
        {
            outFrame.voicedHarmRms = 0.0;
            outFrame.harmRelRatio.fill(0.0);
            outFrame.envLog.fill(-16.0);
            return;
        }

        const double floorAmp   = std::max(maxHarmAmp * 1e-4, 1e-7);   // -80 dB relative floor
        const double anchorMin  = std::max(maxHarmAmp * 0.015, 1e-6);  // -36.5 dB: real partial vs absent harmonic

        // 8a. Anchor True Spectral Envelope ONLY on significant present partials (>= -36.5 dB of peak):
        //   - Pure sine (only H1 present) -> flat envelope, R1=1, R2..20=0 (exact level at any interval!)
        //   - Clarinet/Square (odd only) -> smoothly bridges absent even partials, R_odd=1, R_even=0!
        //   - Human vocals/strings -> captures every formant peak (F1/F2/F3) AND formant valley faithfully!
        int anchorCount = 0;
        for (int k = 0; k < measCount; ++k)
        {
            const size_t ku = static_cast<size_t>(k);
            if (envHarmAmp[ku] >= anchorMin)
            {
                const size_t au = static_cast<size_t>(anchorCount);
                envAnchorFreq[au]    = envHarmFreq[ku];
                envAnchorLogFreq[au] = std::log(std::max(envHarmFreq[ku], 20.0));
                envAnchorLog[au]     = std::log(envHarmAmp[ku]);
                ++anchorCount;
            }
        }

        if (anchorCount <= 0)
        {
            outFrame.voicedHarmRms = 0.0;
            outFrame.harmRelRatio.fill(0.0);
            outFrame.envLog.fill(-16.0);
            return;
        }

        const double fFirst   = envAnchorFreq[0];
        const double fLast    = envAnchorFreq[static_cast<size_t>(anchorCount - 1)];
        const double logFirst = envAnchorLog[0];
        const double logLast  = envAnchorLog[static_cast<size_t>(anchorCount - 1)];

        // 8b. Sample continuous envelope onto the 64-bin log-frequency grid [45 Hz .. 15 kHz]
        int curA = 0;
        for (int i = 0; i < kEnvBins; ++i)
        {
            const size_t iu = static_cast<size_t>(i);
            const double fi = envBinFreqHz[iu];
            const double lfi = envBinLogFreq[iu];

            if (anchorCount == 1)
            {
                // Single-partial tone (e.g. pure sine): flat envelope preserves exact unity gain at any interval
                outFrame.envLog[iu] = logFirst;
            }
            else if (fi <= fFirst)
            {
                // Gentle -3 dB/oct chest-resonance shelf below f0 (capped at -6 dB)
                const double octBelow = std::log2(fFirst / std::max(fi, 20.0));
                const double drop = std::min(0.69314718, 0.34657359 * octBelow);
                outFrame.envLog[iu] = logFirst - drop;
            }
            else if (fi <= fLast)
            {
                while (curA + 1 < anchorCount - 1 && envAnchorFreq[static_cast<size_t>(curA + 1)] < fi)
                    ++curA;
                const size_t a0 = static_cast<size_t>(curA);
                const size_t a1 = static_cast<size_t>(std::min(curA + 1, anchorCount - 1));
                const double span = std::max(envAnchorLogFreq[a1] - envAnchorLogFreq[a0], 1e-6);
                const double u = std::clamp((lfi - envAnchorLogFreq[a0]) / span, 0.0, 1.0);
                outFrame.envLog[iu] = envAnchorLog[a0] * (1.0 - u) + envAnchorLog[a1] * u;
            }
            else
            {
                // Above highest significant harmonic: blend real upper magSpec peaks with smooth rolloff
                const double pk = (fi < 0.44 * fs) ? (localPeakMag(fi, fi * 0.08) * conf) : 0.0;
                const double specLog = std::log(std::max(pk, floorAmp));
                const double octAbove = std::log2(fi / std::max(fLast, 20.0));
                const double gentleTail = logLast - 0.85 * octAbove;
                outFrame.envLog[iu] = std::max(gentleTail - 1.5, std::min(specLog, logLast - 0.35 * octAbove));
            }
        }

        // 8c. Light 2-pass symmetric smoothing (FWHM ~2.5 semitones) in log-amplitude domain
        for (int pass = 0; pass < 2; ++pass)
        {
            envSmoothTmp[0] = 0.78 * outFrame.envLog[0] + 0.22 * outFrame.envLog[1];
            for (int i = 1; i < kEnvBins - 1; ++i)
            {
                const size_t iu = static_cast<size_t>(i);
                envSmoothTmp[iu] = 0.22 * outFrame.envLog[iu - 1]
                                 + 0.56 * outFrame.envLog[iu]
                                 + 0.22 * outFrame.envLog[iu + 1];
            }
            envSmoothTmp[kEnvBins - 1] = 0.22 * outFrame.envLog[kEnvBins - 2]
                                       + 0.78 * outFrame.envLog[kEnvBins - 1];
            outFrame.envLog = envSmoothTmp;
        }

        // 8d. Compute harmonic-index relationship ratios R_k = A_k / E(k*f0) and source voiced RMS
        double sumSq = 0.0;
        for (int k = 0; k < kMaxHarmonics; ++k)
        {
            const size_t ku = static_cast<size_t>(k);
            const double ak = outFrame.partialAmp[ku];
            if (k >= nHarm || ak <= floorAmp * 2.0)
            {
                outFrame.harmRelRatio[ku] = 0.0;
                continue;
            }
            sumSq += ak * ak;
            const double envAtK = outFrame.sampleEnvLinear(outFrame.partialFreq[ku]);
            outFrame.harmRelRatio[ku] = std::clamp(ak / std::max(envAtK, 1e-9), 0.0, 1.35);
        }
        outFrame.voicedHarmRms = std::sqrt(sumSq);
        (void) f0;
    }

    double localPeakMag(double centerHz, double tolHz) const noexcept
    {
        const int bLo = std::clamp(static_cast<int>(std::floor((centerHz - tolHz) / binHz)), 1, numBins - 2);
        const int bHi = std::clamp(static_cast<int>(std::ceil((centerHz + tolHz) / binHz)),  1, numBins - 2);
        double best = 0.0;
        for (int b = bLo; b <= bHi; ++b)
            best = std::max(best, magSpec[static_cast<size_t>(b)]);
        return best;
    }

    void measurePartial(double targetHz, double f0Hz,
                        double& freqOut, double& cleanAmpOut, double& prominenceOut) const noexcept
    {
        const double tolHz = std::min(0.32 * f0Hz, std::max(2.0 * binHz, targetHz * 0.02));
        const int bLo = std::clamp(static_cast<int>(std::floor((targetHz - tolHz) / binHz)), 1, numBins - 2);
        const int bHi = std::clamp(static_cast<int>(std::ceil((targetHz + tolHz) / binHz)),  1, numBins - 2);

        int peakBin = bLo;
        double peakVal = magSpec[static_cast<size_t>(bLo)];
        for (int b = bLo + 1; b <= bHi; ++b)
        {
            if (magSpec[static_cast<size_t>(b)] > peakVal)
            {
                peakVal = magSpec[static_cast<size_t>(b)];
                peakBin = b;
            }
        }

        const double l0 = logMagSpec[static_cast<size_t>(peakBin - 1)];
        const double l1 = logMagSpec[static_cast<size_t>(peakBin)];
        const double l2 = logMagSpec[static_cast<size_t>(peakBin + 1)];
        const double denom = (l0 - 2.0 * l1 + l2);

        double delta = 0.0;
        double interpMag = peakVal;
        if (denom < -1e-9)
        {
            delta = std::clamp(0.5 * (l0 - l2) / denom, -0.5, 0.5);
            const double peakLog = l1 - 0.25 * (l0 - l2) * delta;
            interpMag = std::exp(std::min(peakLog, 4.0));
        }

        freqOut = (static_cast<double>(peakBin) + delta) * binHz;

        const int vL = std::clamp(static_cast<int>(std::round((targetHz - 0.5 * f0Hz) / binHz)), 1, numBins - 2);
        const int vR = std::clamp(static_cast<int>(std::round((targetHz + 0.5 * f0Hz) / binHz)), 1, numBins - 2);
        const double valley = 0.5 * (magSpec[static_cast<size_t>(vL)] + magSpec[static_cast<size_t>(vR)]);

        prominenceOut = interpMag / std::max(valley, 1e-6);
        cleanAmpOut   = std::max(0.0, interpMag - 0.72 * valley);
    }

    double fs = 48000.0;
    int N = 4096;
    int numBins = 2049;
    double binHz = 48000.0 / 4096.0;

    int decimFactor = 4;
    double decimFs = 12000.0;

    std::vector<double> decimBuf;
    std::vector<double> cmndfBuf;
    std::vector<double> magSpec;
    std::vector<double> logMagSpec;

    // Pre-allocated RT-safe scratch arrays for True Spectral Envelope computation
    std::array<double, kEnvBins>      envBinFreqHz  {};
    std::array<double, kEnvBins>      envBinLogFreq {};
    std::array<double, kEnvBins>      envSmoothTmp  {};
    std::array<double, kEnvHarmonics> envHarmFreq      {};
    std::array<double, kEnvHarmonics> envHarmAmp       {};
    std::array<double, kEnvHarmonics> envAnchorFreq    {};
    std::array<double, kEnvHarmonics> envAnchorLogFreq {};
    std::array<double, kEnvHarmonics> envAnchorLog     {};
};

} // namespace choirfairy2
