#pragma once
#include <array>
#include <cmath>
#include <algorithm>

namespace choirfairy2
{

enum class HarmScale : int
{
    Major       = 0, // Ionian:      0, 2, 4, 5, 7, 9, 11
    Minor       = 1, // Aeolian:     0, 2, 3, 5, 7, 8, 10
    Dorian      = 2, // Dorian:      0, 2, 3, 5, 7, 9, 10
    Phrygian    = 3, // Phrygian:    0, 1, 3, 5, 7, 8, 10
    Lydian      = 4, // Lydian:      0, 2, 4, 6, 7, 9, 11
    Mixolydian  = 5, // Mixolydian:  0, 2, 4, 5, 7, 9, 10
    HarmonicMin = 6, // Harm Minor:  0, 2, 3, 5, 7, 8, 11
    PentMaj     = 7, // Pent Major:  0, 2, 4, 7, 9
    PentMin     = 8, // Pent Minor:  0, 3, 5, 7, 10
    Chromatic   = 9  // Fixed parallel intervals
};

enum class HarmInterval : int
{
    Off     = 0,
    DownOct = 1,
    Down7   = 2,
    Down6   = 3,
    Down5   = 4,
    Down4   = 5,
    Down3   = 6,
    Down2   = 7,
    Up2     = 8,
    Up3     = 9,
    Up4     = 10,
    Up5     = 11,
    Up6     = 12,
    Up7     = 13,
    UpOct   = 14
};

/**
 * Diatonic & Chromatic Musical Interval Resolver with Vibrato-Safe Hysteresis.
 *
 * Maps tracked continuous f0 to exact scale degrees while preserving 100% of
 * natural vocal vibrato, glides, and expressive micro-pitch inflection.
 * Zero heap allocations, strictly RT-safe.
 */
class HarmonyScaleMapper
{
public:
    void reset() noexcept
    {
        hasLastDegree = false;
        lastScaleDeg  = 0;
        lastKeyPc     = -1;
        lastScale     = HarmScale::Major;
    }

    // Resolve scale degree index for continuous f0 with +/- 0.22 st hysteresis
    int resolveInputScaleDegree(double f0Hz, double confidence, int keyRootPc, HarmScale scale) noexcept
    {
        if (scale == HarmScale::Chromatic)
            return 0;

        const int root = ((keyRootPc % 12) + 12) % 12;
        if (root != lastKeyPc || scale != lastScale)
        {
            hasLastDegree = false;
            lastKeyPc = root;
            lastScale = scale;
        }

        if (confidence < 0.20 || f0Hz < 20.0)
            return lastScaleDeg;

        const double midi = 69.0 + 12.0 * std::log2(f0Hz / 440.0);
        const auto& def = getScaleDef(scale);

        // Search around the octave containing midi to find the nearest absolute scale degree
        const double relMidi = midi - static_cast<double>(root);
        const int baseOct = static_cast<int>(std::floor(relMidi / 12.0));

        int bestDeg = 0;
        double bestDist = 1e9;
        for (int oct = baseOct - 1; oct <= baseOct + 1; ++oct)
        {
            for (int d = 0; d < def.count; ++d)
            {
                const int degIdx = oct * def.count + d;
                const double degMidi = degreeToMidi(degIdx, root, def);
                const double dist = std::abs(midi - degMidi);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    bestDeg = degIdx;
                }
            }
        }

        // Hysteresis prevents vibrato near a half-step boundary from chattering 3rd/6th quality
        if (hasLastDegree && bestDeg != lastScaleDeg)
        {
            const double prevMidi = degreeToMidi(lastScaleDeg, root, def);
            const double prevDist = std::abs(midi - prevMidi);
            if (prevDist <= bestDist + 0.22)
                return lastScaleDeg;
        }

        hasLastDegree = true;
        lastScaleDeg = bestDeg;
        return bestDeg;
    }

    // Compute exact semitone shift for a given HarmInterval at the resolved scale degree
    static double computeIntervalSemitones(int inputScaleDeg, int keyRootPc,
                                           HarmScale scale, HarmInterval interval) noexcept
    {
        if (interval == HarmInterval::Off)
            return 0.0;

        if (scale == HarmScale::Chromatic)
        {
            static constexpr double kFixedSemis[15] = {
                0.0, -12.0, -10.0, -9.0, -7.0, -5.0, -3.0, -2.0,
                2.0, 4.0, 5.0, 7.0, 9.0, 11.0, 12.0
            };
            const int idx = std::clamp(static_cast<int>(interval), 0, 14);
            return kFixedSemis[idx];
        }

        const auto& def = getScaleDef(scale);
        const int root = ((keyRootPc % 12) + 12) % 12;

        // Diatonic step offsets for 7-note modes vs 5-note pentatonic scales
        static constexpr int kSteps7[15] = {
            0, -7, -6, -5, -4, -3, -2, -1,
            1,  2,  3,  4,  5,  6,  7
        };
        static constexpr int kSteps5[15] = {
            0, -5, -4, -4, -3, -3, -2, -1,
            1,  2,  3,  3,  4,  4,  5
        };

        const int idx = std::clamp(static_cast<int>(interval), 0, 14);
        const int stepDelta = (def.count == 5) ? kSteps5[idx] : kSteps7[idx];

        const double inMidi  = degreeToMidi(inputScaleDeg, root, def);
        const double outMidi = degreeToMidi(inputScaleDeg + stepDelta, root, def);
        return outMidi - inMidi;
    }

private:
    struct ScaleDef
    {
        int count;
        int intervals[7];
    };

    static const ScaleDef& getScaleDef(HarmScale scale) noexcept
    {
        static constexpr ScaleDef kScales[9] = {
            { 7, { 0, 2, 4, 5, 7, 9, 11 } }, // Major (Ionian)
            { 7, { 0, 2, 3, 5, 7, 8, 10 } }, // Minor (Aeolian)
            { 7, { 0, 2, 3, 5, 7, 9, 10 } }, // Dorian
            { 7, { 0, 1, 3, 5, 7, 8, 10 } }, // Phrygian
            { 7, { 0, 2, 4, 6, 7, 9, 11 } }, // Lydian
            { 7, { 0, 2, 4, 5, 7, 9, 10 } }, // Mixolydian
            { 7, { 0, 2, 3, 5, 7, 8, 11 } }, // Harmonic Minor
            { 5, { 0, 2, 4, 7, 9, 0,  0 } }, // Pentatonic Major
            { 5, { 0, 3, 5, 7, 10, 0, 0 } }  // Pentatonic Minor
        };
        const int idx = std::clamp(static_cast<int>(scale), 0, 8);
        return kScales[idx];
    }

    static inline double degreeToMidi(int degIdx, int rootPc, const ScaleDef& def) noexcept
    {
        const int n = def.count;
        int oct = degIdx / n;
        int rem = degIdx % n;
        if (rem < 0)
        {
            rem += n;
            oct -= 1;
        }
        return static_cast<double>(rootPc + oct * 12 + def.intervals[rem]);
    }

    bool      hasLastDegree = false;
    int       lastScaleDeg  = 0;
    int       lastKeyPc     = -1;
    HarmScale lastScale     = HarmScale::Major;
};

} // namespace choirfairy2
