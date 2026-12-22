#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

struct ChoirPreset
{
    juce::String name;
    juce::String tip;
    float minF0;
    float maxF0;
    int   lowCutSlope;      // 0=OFF, 1=12, 2=24, 3=36, 4=48, 5=72, 6=96, 7=BRICKWALL
    int   lowCutPhase;      // 0=LINEAR PHASE, 1=MIN PHASE
    float lowCutOffset;     // -12 .. 0 st
    float lowCutFloor;      // 20 .. 250 Hz
    int   voiceMode;        // 0=2-VOICE (Tight), 1=4-VOICE (Choir)
    int   numHarmonics;     // 4 .. 20
    float detuneCents;      // 0 .. 35 ct
    float timingMs;         // 2 .. 35 ms
    float driftPct;         // 0 .. 100 %
    float airBlendPct;      // 0 .. 150 %
    float tiltDb;           // -6 .. +6 dB
    float formantVarPct;    // 0 .. 100 %
    float widthPct;         // 0 .. 150 %
    float doublerMixPct;    // 0 .. 100 %
    float outGain;          // -12 .. +12 dB
    // v2.2 Harmonic Reconstruction Harmonizer
    int   harmKey;          // 0=C .. 11=B
    int   harmScale;        // 0=Maj, 1=Min, 2=Dor, 3=Phr, 4=Lyd, 5=Mix, 6=HMin, 7=PMaj, 8=PMin, 9=Chrom
    int   harmVoice1;       // 0=OFF, 1=-8, 2=-7, 3=-6, 4=-5, 5=-4, 6=-3, 7=-2, 8=+2, 9=+3, 10=+4, 11=+5, 12=+6, 13=+7, 14=+8
    int   harmVoice2;
    int   harmVoice3;
    float harmMixPct;       // 0 .. 100 %
    float harmTimbreLock;   // 0 .. 100 %
    float harmSpreadPct;    // 0 .. 100 %
    float harmTiltDb;       // -6 .. +6 dB
    float harmAirPct;       // 0 .. 100 %
};

class ChoirPresetManager
{
public:
    static const std::vector<ChoirPreset>& getFactoryPresets()
    {
        static const std::vector<ChoirPreset> presets = {
            { "01. Init (4-Voice Studio Choir)",
              "Balanced 4-voice 20-harmonic SMS stereo doubler. Raise HARM MIX below to stack formant-locked chords.",
              75.0f, 680.0f, 4, 0, -3.0f, 60.0f, 1, 20, 11.0f, 16.0f, 45.0f,  85.0f, -1.5f,  0.0f, 115.0f,  45.0f, 0.0f,
              0, 0,  9, 11,  0,  0.0f, 100.0f, 70.0f, -1.5f, 35.0f },

            { "02. Vocal - Tight 2-Voice Double",
              "Clean studio double-tracking: tight 9 ms timing, subtle 7 ct detune & crisp centered lead.",
              90.0f, 820.0f, 4, 0, -2.5f, 75.0f, 0, 18,  7.0f,  9.0f, 30.0f,  75.0f, -1.0f,  0.0f,  95.0f,  36.0f, 0.0f,
              0, 0,  9, 11,  0,  0.0f, 100.0f, 60.0f, -1.5f, 25.0f },

            { "03. Vocal - Wide Pop Chorus Hook",
              "Big 4-voice stereo spread (135% width) with 30% formant spread & sparkling >HN air chorus.",
              95.0f, 880.0f, 5, 0, -2.5f, 80.0f, 1, 20, 14.0f, 19.0f, 55.0f, 115.0f,  0.8f, 30.0f, 135.0f,  55.0f, 0.0f,
              0, 0,  9, 11,  0,  0.0f, 100.0f, 75.0f, -1.0f, 35.0f },

            { "04. Harmony - Pop Triad (+3rd, +5th)",
              "Timbre-locked diatonic +3rd & +5th harmony voices reconstructed from source formants (zero chipmunk).",
              85.0f, 820.0f, 4, 0, -2.5f, 70.0f, 0, 20,  9.0f, 14.0f, 40.0f,  75.0f, -1.2f, 20.0f, 105.0f,  22.0f, 0.0f,
              0, 0,  9, 11,  0, 48.0f, 100.0f, 75.0f, -1.8f, 38.0f },

            { "05. Harmony - Gospel SATB (-8, -3, +3)",
              "Full 4-part choir stack: warm sub-octave bass, alto -3rd & soprano +3rd with natural formant spread.",
              75.0f, 800.0f, 4, 0, -3.0f, 60.0f, 1, 20, 13.0f, 19.0f, 58.0f,  85.0f, -1.8f, 45.0f, 125.0f,  28.0f, 0.0f,
              0, 0,  1,  6,  9, 58.0f, 100.0f, 88.0f, -2.0f, 45.0f },

            { "06. Harmony - R&B Minor 7th Cloud (+3, +5, +7)",
              "Silky A Minor 7th chord stack with dark velvet harmony tone (-2.6 dB) tucked smoothly behind the lead.",
              85.0f, 850.0f, 4, 0, -2.5f, 70.0f, 1, 18, 10.0f, 17.0f, 52.0f,  65.0f, -2.5f, 30.0f, 115.0f,  25.0f, 0.0f,
              9, 1,  9, 11, 13, 52.0f, 100.0f, 82.0f, -2.6f, 40.0f },

            { "07. Harmony - Baritone Support (-8, -5)",
              "Deep octave-below and fifth-below vocal weight preserving true chest formants with zero monster shift.",
              80.0f, 760.0f, 3, 0, -3.5f, 55.0f, 0, 20,  8.5f, 13.0f, 36.0f,  60.0f, -2.2f, 25.0f,  90.0f,  18.0f, 0.0f,
              0, 0,  1,  4,  0, 44.0f, 100.0f, 55.0f, -2.4f, 20.0f },

            { "08. Harmony - Angelic Shimmer (+3, +5, +8)",
              "Crystalline upper triad + high octave choir with voiced-gated air halo and 100% formant lock.",
              90.0f, 860.0f, 4, 0, -2.5f, 75.0f, 1, 20, 12.0f, 20.0f, 55.0f, 110.0f,  0.5f, 35.0f, 135.0f,  30.0f, 0.0f,
              0, 0,  9, 11, 14, 50.0f, 100.0f, 92.0f,  0.6f, 65.0f },

            { "09. Harmony - Dorian Cinematic Choir (-5, +3, +7)",
              "Expansive D Dorian open modal voicing with cathedral drift and 55% multi-singer vocal tract spread.",
              65.0f, 820.0f, 4, 0, -3.0f, 55.0f, 1, 20, 17.0f, 24.0f, 74.0f,  95.0f, -1.8f, 55.0f, 140.0f,  36.0f, 0.0f,
              2, 2,  4,  9, 13, 62.0f, 100.0f, 95.0f, -1.6f, 55.0f },

            { "10. Synth / Lead - Parallel Power Stack (-8, +5, +8)",
              "Fixed Chromatic parallel octave + fifth reconstruction preserving exact synth odd/even harmonic ratios.",
              70.0f, 1100.0f, 4, 0, -3.0f, 65.0f, 1, 20, 14.0f, 12.0f, 30.0f,  70.0f,  0.4f,  0.0f, 125.0f,  30.0f, 0.0f,
              0, 9,  1, 11, 14, 56.0f, 100.0f, 80.0f,  0.0f, 20.0f },

            { "11. Strings / Cello Chamber Section",
              "Turns a solo bowed string line into an organic 4-player chamber section with 45% body formant variety.",
              55.0f, 650.0f, 3, 0, -3.5f, 48.0f, 1, 18, 13.0f, 21.0f, 70.0f,  70.0f, -2.0f, 45.0f, 120.0f,  54.0f, 0.0f,
              0, 0,  9, 11,  0,  0.0f, 100.0f, 70.0f, -2.0f, 25.0f },

            { "12. Ethereal 100% Wet Ghost Chord Cloud",
              "Pure 100% wet multi-singer SMS choir + open triad cloud ideal on a reverb/aux send bus.",
              85.0f, 920.0f, 5, 0, -2.0f, 75.0f, 1, 20, 18.0f, 25.0f, 78.0f, 105.0f, -2.0f, 60.0f, 145.0f,  55.0f, 0.0f,
              0, 4,  4,  9, 14, 85.0f, 100.0f, 100.0f, -1.5f, 75.0f }
        };
        return presets;
    }

    static void applyFactoryPreset(juce::AudioProcessorValueTreeState& apvts, int index)
    {
        const auto& list = getFactoryPresets();
        if (index < 0 || index >= static_cast<int>(list.size()))
            return;

        const auto& p = list[static_cast<size_t>(index)];
        auto setParam = [&](const juce::String& id, float plainVal)
        {
            if (auto* param = apvts.getParameter(id))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(plainVal));
                param->endChangeGesture();
            }
        };

        setParam("minF0",             p.minF0);
        setParam("maxF0",             p.maxF0);
        setParam("lowCutSlope",       static_cast<float>(p.lowCutSlope));
        setParam("lowCutPhase",       static_cast<float>(p.lowCutPhase));
        setParam("lowCutOffset",      p.lowCutOffset);
        setParam("lowCutFloor",       p.lowCutFloor);
        setParam("voiceMode",         static_cast<float>(p.voiceMode));
        setParam("numHarmonics",      static_cast<float>(p.numHarmonics));
        setParam("detuneCents",       p.detuneCents);
        setParam("timingMs",          p.timingMs);
        setParam("driftPct",          p.driftPct);
        setParam("airBlendPct",       p.airBlendPct);
        setParam("tiltDb",            p.tiltDb);
        setParam("formantVarPct",     p.formantVarPct);
        setParam("widthPct",          p.widthPct);
        setParam("doublerMixPct",     p.doublerMixPct);
        setParam("audition",          0.0f);
        setParam("outGain",           p.outGain);
        setParam("bypass",            0.0f);

        setParam("harmKey",           static_cast<float>(p.harmKey));
        setParam("harmScale",         static_cast<float>(p.harmScale));
        setParam("harmVoice1",        static_cast<float>(p.harmVoice1));
        setParam("harmVoice2",        static_cast<float>(p.harmVoice2));
        setParam("harmVoice3",        static_cast<float>(p.harmVoice3));
        setParam("harmMixPct",        p.harmMixPct);
        setParam("harmTimbreLockPct", p.harmTimbreLock);
        setParam("harmSpreadPct",     p.harmSpreadPct);
        setParam("harmTiltDb",        p.harmTiltDb);
        setParam("harmAirPct",        p.harmAirPct);
        setParam("harmSolo",          0.0f);
    }

    static juce::File getUserPresetDirectory()
    {
        auto dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                       .getChildFile("Sylredhel")
                       .getChildFile("Choir Fairy")
                       .getChildFile("Presets");
        if (!dir.exists())
            dir.createDirectory();
        return dir;
    }

    static bool saveUserPreset(juce::AudioProcessorValueTreeState& apvts, const juce::File& file)
    {
        auto state = apvts.copyState();
        std::unique_ptr<juce::XmlElement> xml(state.createXml());
        if (xml == nullptr)
            return false;
        return xml->writeTo(file);
    }

    static bool loadUserPreset(juce::AudioProcessorValueTreeState& apvts, const juce::File& file)
    {
        auto xml = juce::XmlDocument::parse(file);
        if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            return true;
        }
        return false;
    }
};
