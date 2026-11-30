#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

struct ChoirPreset
{
    juce::String name;
    juce::String tip;
    float minF0;
    float maxF0;
    int   lowCutSlope;   // 0=OFF, 1=12, 2=24, 3=36, 4=48, 5=72, 6=96, 7=BRICKWALL
    int   lowCutPhase;   // 0=LINEAR PHASE, 1=MIN PHASE
    float lowCutOffset;  // -12 .. 0 st
    float lowCutFloor;   // 20 .. 250 Hz
    int   voiceMode;     // 0=2-VOICE (Tight), 1=4-VOICE (Choir)
    int   numHarmonics;  // 4 .. 20
    float detuneCents;   // 0 .. 35 ct
    float timingMs;      // 2 .. 35 ms
    float driftPct;      // 0 .. 100 %
    float airBlendPct;   // 0 .. 150 %
    float tiltDb;        // -6 .. +6 dB
    float formantVarPct; // 0 .. 100 % (0 = clone doubler, >0 = multi-singer vocal tract spread)
    float widthPct;      // 0 .. 150 %
    float doublerMixPct; // 0 .. 100 %
    float outGain;       // -12 .. +12 dB
};

class ChoirPresetManager
{
public:
    static const std::vector<ChoirPreset>& getFactoryPresets()
    {
        static const std::vector<ChoirPreset> presets = {
            { "01. Init (4-Voice Studio Choir)",
              "Balanced 4-voice 20-harmonic SMS stereo doubler (0% formant = pure voice clone; raise Formant for choir).",
              75.0f, 680.0f, 4, 0, -3.0f, 60.0f, 1, 20, 11.0f, 16.0f, 45.0f,  85.0f, -1.5f,  0.0f, 115.0f,  45.0f, 0.0f },

            { "02. Vocal - Tight 2-Voice Double",
              "Clean studio double-tracking: tight 9 ms timing, subtle 7 ct detune & crisp centered lead.",
              90.0f, 820.0f, 4, 0, -2.5f, 75.0f, 0, 18,  7.0f,  9.0f, 30.0f,  75.0f, -1.0f,  0.0f,  95.0f,  36.0f, 0.0f },

            { "03. Vocal - Wide Pop Chorus Hook",
              "Big 4-voice stereo spread (135% width) with 30% formant spread & sparkling >HN air chorus.",
              95.0f, 880.0f, 5, 0, -2.5f, 80.0f, 1, 20, 14.0f, 19.0f, 55.0f, 115.0f,  0.8f, 30.0f, 135.0f,  55.0f, 0.0f },

            { "04. Vocal - Intimate Velvet Halo",
              "Dark warm harmonic tilt (-3.5 dB) & gentle 20% formant spread surround the lead in golden warmth.",
              85.0f, 760.0f, 3, 0, -3.0f, 70.0f, 1, 14, 10.0f, 15.0f, 50.0f,  45.0f, -3.5f, 20.0f, 110.0f,  40.0f, 0.0f },

            { "05. Whisper / Airy Silk Stack",
              "Boosts linear-phase upper Air Blend (140%) with bright tilt & 35% formant choir shimmer.",
              110.0f, 950.0f, 4, 0, -2.5f, 90.0f, 1, 16, 12.0f, 22.0f, 60.0f, 140.0f,  2.2f, 35.0f, 140.0f,  52.0f, 0.0f },

            { "06. Synth Lead - Melodic Ensemble",
              "Transforms a mono melodic house synth lead into an instant 4-voice lush stereo ensemble.",
              90.0f, 1100.0f, 4, 0, -3.0f, 80.0f, 1, 20, 16.0f, 14.0f, 40.0f,  90.0f,  0.5f, 15.0f, 130.0f,  50.0f, 0.0f },

            { "07. Strings / Cello Sectionizer",
              "Turns a solo bowed string line into an organic 4-player chamber section with 45% body formant variety.",
              55.0f, 650.0f, 3, 0, -3.5f, 48.0f, 1, 18, 13.0f, 21.0f, 70.0f,  70.0f, -2.0f, 45.0f, 120.0f,  54.0f, 0.0f },

            { "08. Plucked / Guitar Tight Width",
              "MIN PHASE low-cut preserves pick transients while tight 2-voice stereo timing widens acoustic plucks.",
              75.0f, 850.0f, 3, 1, -3.0f, 65.0f, 0, 14,  8.5f, 11.0f, 28.0f,  80.0f, -0.5f,  0.0f, 105.0f,  34.0f, 0.0f },

            { "09. Dreamy Cathedral Drift Pad",
              "Wide 24 ct detune, 65% formant spread & 85% human drift for sweeping multi-singer cathedral bloom.",
              65.0f, 900.0f, 4, 0, -3.0f, 55.0f, 1, 20, 24.0f, 28.0f, 85.0f, 100.0f, -1.8f, 65.0f, 145.0f,  68.0f, 0.0f },

            { "10. Subtle Mono-Safe Thickener",
              "Micro 5.5 ct detune and narrow 55% width add studio body with rock-solid mono compatibility.",
              75.0f, 700.0f, 3, 0, -3.0f, 60.0f, 0, 16,  5.5f,  6.5f, 25.0f,  55.0f, -1.2f,  0.0f,  55.0f,  28.0f, 0.0f },

            { "11. Ethereal 100% Wet Ghost Choir",
              "Pure 100% wet multi-singer SMS choir (55% formant spread) ideal on a vocal send/aux bus.",
              85.0f, 920.0f, 5, 0, -2.0f, 75.0f, 1, 20, 18.0f, 24.0f, 75.0f,  95.0f, -2.2f, 55.0f, 145.0f, 100.0f, 0.0f },

            { "12. Brickwall Clean + Micro Gloss",
              "Surgical 4096-pt brickwall pitch-tracking low-cut paired with delicate 22% upper-harmonic air gloss.",
              70.0f, 750.0f, 7, 0, -1.8f, 55.0f, 0, 12,  6.0f, 10.0f, 30.0f, 110.0f,  1.5f,  0.0f,  95.0f,  22.0f, 0.0f }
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

        setParam("minF0",         p.minF0);
        setParam("maxF0",         p.maxF0);
        setParam("lowCutSlope",   static_cast<float>(p.lowCutSlope));
        setParam("lowCutPhase",   static_cast<float>(p.lowCutPhase));
        setParam("lowCutOffset",  p.lowCutOffset);
        setParam("lowCutFloor",   p.lowCutFloor);
        setParam("voiceMode",     static_cast<float>(p.voiceMode));
        setParam("numHarmonics",  static_cast<float>(p.numHarmonics));
        setParam("detuneCents",   p.detuneCents);
        setParam("timingMs",      p.timingMs);
        setParam("driftPct",      p.driftPct);
        setParam("airBlendPct",   p.airBlendPct);
        setParam("tiltDb",        p.tiltDb);
        setParam("formantVarPct", p.formantVarPct);
        setParam("widthPct",      p.widthPct);
        setParam("doublerMixPct", p.doublerMixPct);
        setParam("audition",      0.0f);
        setParam("outGain",       p.outGain);
        setParam("bypass",        0.0f);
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
