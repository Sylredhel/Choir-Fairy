#include "PluginEditor.h"

namespace
{
    struct ChordQuickDef
    {
        const char* name;
        int v1, v2, v3;
    };

    static constexpr ChordQuickDef kChordQuicks[11] = {
        { "Triad (+3, +5)",         9, 11,  0 },
        { "Open Triad (-5, +3)",    4,  9,  0 },
        { "Close Choir (-3,+3,+5)", 6,  9, 11 },
        { "SATB (-8, -3, +3)",      1,  6,  9 },
        { "7th Cloud (+3,+5,+7)",   9, 11, 13 },
        { "Angelic (+3, +5, +8)",   9, 11, 14 },
        { "Power (-8, +5, +8)",     1, 11, 14 },
        { "Baritone (-8, -5)",      1,  4,  0 },
        { "Upper 3rd (+3)",         9,  0,  0 },
        { "Lower 3rd (-3)",         6,  0,  0 },
        { "Octave Stack (-8, +8)",  1, 14,  0 }
    };
}

ChoirFairyAudioProcessorEditor::ChoirFairyAudioProcessorEditor(ChoirFairyAudioProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p), spectrumView(p)
{
    setLookAndFeel(&laf);
    setSize(1040, 796);

    addAndMakeVisible(spectrumView);
    addAndMakeVisible(mascotView);

    // Header: Factory Preset Browser + Save/Load
    addAndMakeVisible(prevPresetBtn);
    addAndMakeVisible(presetBox);
    addAndMakeVisible(nextPresetBtn);
    addAndMakeVisible(savePresetBtn);
    addAndMakeVisible(loadPresetBtn);

    const auto& factories = ChoirPresetManager::getFactoryPresets();
    for (int i = 0; i < static_cast<int>(factories.size()); ++i)
        presetBox.addItem(factories[static_cast<size_t>(i)].name, i + 1);
    presetBox.setSelectedId(1, juce::dontSendNotification);

    presetBox.onChange = [this]()
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx >= 0)
            loadFactoryPresetByIdx(idx);
    };
    prevPresetBtn.onClick = [this]()
    {
        const int n = static_cast<int>(ChoirPresetManager::getFactoryPresets().size());
        loadFactoryPresetByIdx((currentFactoryPresetIdx - 1 + n) % n);
    };
    nextPresetBtn.onClick = [this]()
    {
        const int n = static_cast<int>(ChoirPresetManager::getFactoryPresets().size());
        loadFactoryPresetByIdx((currentFactoryPresetIdx + 1) % n);
    };
    savePresetBtn.onClick = [this]() { openSavePresetDialog(); };
    loadPresetBtn.onClick = [this]() { openLoadPresetDialog(); };

    // Card 1: Surgical Tracking Low-Cut & Pitch Range
    slopeBox.addItemList({ "OFF", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct", "BRICKWALL" }, 1);
    addAndMakeVisible(slopeBox);
    phaseModeBox.addItemList({ "LINEAR PHASE", "MIN PHASE" }, 1);
    addAndMakeVisible(phaseModeBox);

    setupKnob(offsetKnob, " st", 0xffc6523c, false,
              "OFFSET: Places pitch-tracking low-cut cutoff below detected f0 (-12 to 0 semitones).");
    setupKnob(floorKnob,  " Hz", 0xffc6523c, false,
              "FLOOR: Fallback low-cut cutoff when input is unvoiced or silent (20-250 Hz).");
    setupKnob(minF0Knob,  " Hz", 0xffb88228, false,
              "MIN f0: Lowest pitch the 5-frame lookahead tracker locks onto (45-300 Hz).");
    setupKnob(maxF0Knob,  " Hz", 0xffb88228, false,
              "MAX f0: Highest pitch the 5-frame lookahead tracker locks onto (250-1200 Hz).");

    // Card 2: 20-Harmonic SMS Stereo Choir Engine
    voiceModeBox.addItemList({ "2-VOICE (Tight)", "4-VOICE (Choir)" }, 1);
    addAndMakeVisible(voiceModeBox);

    setupKnob(numHarmKnob, "", 0xffb88228, false,
              "HARMONICS: Number of SMS tracked harmonics resynthesized per choir & harmony voice (4-20).");
    numHarmKnob.setNumDecimalPlacesToDisplay(0);

    setupKnob(detuneKnob,  " ct", 0xffb88228, false,
              "DETUNE: Symmetrical cents spread across choir voices (0-35 ct) for natural pitch richness.");
    setupKnob(timingKnob,  " ms", 0xffb88228, false,
              "TIMING: Independent per-voice micro-delay spread before stereo panning (2-35 ms).");
    setupKnob(driftKnob,   " %",  0xffb88228, false,
              "HUMAN DRIFT: Organic slow pitch & air chorus wander across voices (0-100%).");

    setupKnob(airBlendKnob,   " %",  0xff466987, false,
              "AIR BLEND: Blends linear-phase high-band breath & air above HN through stereo chorus micro-delays.");
    setupKnob(tiltKnob,       " dB", 0xff466987, true,
              "TONE TILT: Spectral slope across reconstructed choir harmonics (-6 dB warm velvet to +6 dB bright).");
    setupKnob(formantVarKnob, " %",  0xffc6523c, false,
              "FORMANT VAR: 0% = exact voice clone | 1-100% = distinct multi-singer vocal tract timbres.");
    setupKnob(widthKnob,      " %",  0xff2f8578, false,
              "WIDTH: Mid/Side stereo spread of the unison choir ensemble (0% mono up to 150% extra wide).");
    setupKnob(mixKnob,        " %",  0xff2f8578, false,
              "DOUBLER MIX: Dry/Wet balance between centered original signal and unison choir doubles (0-100%).");

    // Card 3: Audition & Output
    auditionBox.addItemList({ "NORMAL (Dry+Wet)", "WET ONLY (Doubles)", "SINES ONLY (H1-HN)", "AIR ONLY (>HN)" }, 1);
    addAndMakeVisible(auditionBox);
    setupKnob(outGainKnob, " dB", 0xff466987, true,
              "OUTPUT GAIN: Clean makeup trim (-12 to +12 dB).");
    addAndMakeVisible(bypassBtn);

    // Card 4: Timbre-Preserving Harmonic Reconstruction Harmonizer (v2.2)
    harmKeyBox.addItemList({ "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 1);
    addAndMakeVisible(harmKeyBox);

    harmScaleBox.addItemList({
        "Major (Ionian)", "Minor (Aeolian)", "Dorian", "Phrygian", "Lydian",
        "Mixolydian", "Harmonic Min", "Pent Maj", "Pent Min", "Fixed (Chrom)"
    }, 1);
    addAndMakeVisible(harmScaleBox);

    for (int i = 0; i < 11; ++i)
        chordQuickBox.addItem(kChordQuicks[i].name, i + 1);
    chordQuickBox.addItem("Custom Voicing", 12);
    chordQuickBox.setSelectedId(1, juce::dontSendNotification);
    addAndMakeVisible(chordQuickBox);

    chordQuickBox.onChange = [this]()
    {
        if (updatingChordQuick)
            return;
        const int idx = chordQuickBox.getSelectedItemIndex();
        if (idx >= 0 && idx < 11)
            applyChordQuickVoicing(idx);
    };

    const juce::StringArray intervalNames {
        "OFF", "-Oct", "-7th", "-6th", "-5th", "-4th", "-3rd", "-2nd",
        "+2nd", "+3rd", "+4th", "+5th", "+6th", "+7th", "+Oct"
    };
    harmVoice1Box.addItemList(intervalNames, 1);
    harmVoice2Box.addItemList(intervalNames, 1);
    harmVoice3Box.addItemList(intervalNames, 1);
    addAndMakeVisible(harmVoice1Box);
    addAndMakeVisible(harmVoice2Box);
    addAndMakeVisible(harmVoice3Box);

    setupKnob(harmMixKnob, " %", 0xff73538c, false,
              "HARM MIX: Blends the formant-locked harmonic-reconstructed chord voices behind your lead (0-100%).");
    setupKnob(harmTimbreLockKnob, " %", 0xff2f8578, false,
              "TIMBRE LOCK: 100% reconstructs harmony partials from source spectral envelope & harmonic ratios (zero chipmunk).");
    setupKnob(harmSpreadKnob, " %", 0xffb88228, false,
              "HARM SPREAD: Stereo panning, choral timing spread & subtle vocal-tract diversity across harmony voices.");
    setupKnob(harmTiltKnob, " dB", 0xff466987, true,
              "HARM TONE: Dedicated brightness tilt on harmony voices (-6 dB tucked warm velvet to +6 dB bright shimmer).");
    setupKnob(harmAirKnob, " %", 0xff466987, false,
              "VOICED AIR: Confidence-gated stereo breath halo on harmonies (suppresses harsh S/T sibilants automatically).");
    addAndMakeVisible(harmSoloBtn);

    registerTip(presetBox,     "FACTORY PRESETS: 12 studio vocal, choir doubler & harmonic-reconstruction chord presets.");
    registerTip(prevPresetBtn, "Previous factory preset.");
    registerTip(nextPresetBtn, "Next factory preset.");
    registerTip(savePresetBtn, "Save current settings as a .xml user preset.");
    registerTip(loadPresetBtn, "Load a saved .xml user preset from disk.");
    registerTip(slopeBox,      "SLOPE: Pitch-tracking low-cut steepness from OFF up to 96 dB/oct and BRICKWALL.");
    registerTip(phaseModeBox,  "PHASE: LINEAR PHASE (zero phase shift via WOLA) vs MIN PHASE (zero pre-ringing).");
    registerTip(voiceModeBox,  "ENSEMBLE: 2-VOICE for tight studio doubles | 4-VOICE for independent 4-tap choir bloom.");
    registerTip(auditionBox,   "AUDITION: Monitor full mix, stereo wet doubles, SMS sines (H1-HN), or high Air (>HN).");
    registerTip(bypassBtn,     "BYPASS: Exact latency-compensated A/B bypass.");
    registerTip(harmKeyBox,    "KEY: Musical tonic root for diatonic scale-aware harmonizing (C through B).");
    registerTip(harmScaleBox,  "SCALE: Diatonic mode (Major, Minor, Dorian, Lydian...) or Fixed Chromatic parallel intervals.");
    registerTip(chordQuickBox, "CHORD VOICING: 1-click choral voicing templates that populate Voice 1, Voice 2 & Voice 3.");
    registerTip(harmVoice1Box, "VOICE 1: Harmony interval for stereo-paired slot 1 (leans mid-left when spread > 0%).");
    registerTip(harmVoice2Box, "VOICE 2: Harmony interval for stereo-paired slot 2 (leans mid-right when spread > 0%).");
    registerTip(harmVoice3Box, "VOICE 3: Harmony interval for stereo-paired slot 3 (wide outer halo when spread > 0%).");
    registerTip(harmSoloBtn,   "HARM SOLO: Isolates ONLY the harmonic-reconstructed chord voices for instant auditioning.");
    registerTip(spectrumView,  "SPECTRUM: Input (graphite), Output (gold), H1-H20 pillars, Plum Harmony notes & Low-Cut.");
    registerTip(mascotView,    "Choir Fairy (Sylredhel): Sings with stereo choir doubles & Plum harmonic chord bloom.");

    auto& a = processorRef.apvts;
    attSlope      = std::make_unique<CAtt>(a, "lowCutSlope",   slopeBox);
    attPhaseMode  = std::make_unique<CAtt>(a, "lowCutPhase",   phaseModeBox);
    attOffset     = std::make_unique<SAtt>(a, "lowCutOffset",  offsetKnob);
    attFloor      = std::make_unique<SAtt>(a, "lowCutFloor",   floorKnob);
    attMinF0      = std::make_unique<SAtt>(a, "minF0",         minF0Knob);
    attMaxF0      = std::make_unique<SAtt>(a, "maxF0",         maxF0Knob);

    attVoiceMode  = std::make_unique<CAtt>(a, "voiceMode",     voiceModeBox);
    attNumHarm    = std::make_unique<SAtt>(a, "numHarmonics",  numHarmKnob);
    attDetune     = std::make_unique<SAtt>(a, "detuneCents",   detuneKnob);
    attTiming     = std::make_unique<SAtt>(a, "timingMs",      timingKnob);
    attDrift      = std::make_unique<SAtt>(a, "driftPct",      driftKnob);

    attAirBlend   = std::make_unique<SAtt>(a, "airBlendPct",   airBlendKnob);
    attTilt       = std::make_unique<SAtt>(a, "tiltDb",        tiltKnob);
    attFormantVar = std::make_unique<SAtt>(a, "formantVarPct", formantVarKnob);
    attWidth      = std::make_unique<SAtt>(a, "widthPct",      widthKnob);
    attMix        = std::make_unique<SAtt>(a, "doublerMixPct", mixKnob);

    attAudition   = std::make_unique<CAtt>(a, "audition",      auditionBox);
    attOutGain    = std::make_unique<SAtt>(a, "outGain",       outGainKnob);
    attBypass     = std::make_unique<BAtt>(a, "bypass",        bypassBtn);

    attHarmKey        = std::make_unique<CAtt>(a, "harmKey",           harmKeyBox);
    attHarmScale      = std::make_unique<CAtt>(a, "harmScale",         harmScaleBox);
    attHarmV1         = std::make_unique<CAtt>(a, "harmVoice1",        harmVoice1Box);
    attHarmV2         = std::make_unique<CAtt>(a, "harmVoice2",        harmVoice2Box);
    attHarmV3         = std::make_unique<CAtt>(a, "harmVoice3",        harmVoice3Box);
    attHarmMix        = std::make_unique<SAtt>(a, "harmMixPct",        harmMixKnob);
    attHarmTimbreLock = std::make_unique<SAtt>(a, "harmTimbreLockPct", harmTimbreLockKnob);
    attHarmSpread     = std::make_unique<SAtt>(a, "harmSpreadPct",     harmSpreadKnob);
    attHarmTilt       = std::make_unique<SAtt>(a, "harmTiltDb",        harmTiltKnob);
    attHarmAir        = std::make_unique<SAtt>(a, "harmAirPct",        harmAirKnob);
    attHarmSolo       = std::make_unique<BAtt>(a, "harmSolo",          harmSoloBtn);

    syncChordBoxFromVoices();
    addMouseListener(this, true);
    startTimerHz(30);
}

ChoirFairyAudioProcessorEditor::~ChoirFairyAudioProcessorEditor()
{
    stopTimer();
    removeMouseListener(this);
    setLookAndFeel(nullptr);
}

void ChoirFairyAudioProcessorEditor::setupKnob(juce::Slider& s, const juce::String& suffix,
                                               uint32_t accentHex, bool bipolar, const juce::String& tip)
{
    using namespace sylredhel::sketch;
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 16);
    s.setTextValueSuffix(suffix);
    s.setColour(juce::Slider::textBoxTextColourId,       kGraphite);
    s.setColour(juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
    s.setColour(juce::Slider::textBoxBackgroundColourId, kPaperBot.withAlpha(0.65f));
    s.getProperties().set(LookAndFeelSketchbook::kAccentProp,  static_cast<int>(accentHex));
    s.getProperties().set(LookAndFeelSketchbook::kBipolarProp, bipolar);
    s.setRotaryParameters(juce::degreesToRadians(220.0f), juce::degreesToRadians(500.0f), true);
    addAndMakeVisible(s);
    registerTip(s, tip);
}

void ChoirFairyAudioProcessorEditor::registerTip(juce::Component& c, const juce::String& tip)
{
    c.getProperties().set("hoverTip", tip);
}

void ChoirFairyAudioProcessorEditor::mouseEnter(const juce::MouseEvent& e)
{
    auto* comp = e.eventComponent;
    while (comp != nullptr && comp != this)
    {
        if (comp->getProperties().contains("hoverTip"))
        {
            hoverTipText = comp->getProperties()["hoverTip"].toString();
            repaint(0, getHeight() - 32, getWidth(), 32);
            return;
        }
        comp = comp->getParentComponent();
    }
}

void ChoirFairyAudioProcessorEditor::mouseExit(const juce::MouseEvent&)
{
    if (auto* comp = getComponentAt(getMouseXYRelative()))
    {
        while (comp != nullptr && comp != this)
        {
            if (comp->getProperties().contains("hoverTip"))
            {
                hoverTipText = comp->getProperties()["hoverTip"].toString();
                repaint(0, getHeight() - 32, getWidth(), 32);
                return;
            }
            comp = comp->getParentComponent();
        }
    }
    hoverTipText = "Hover over any control for a quick guide  |  Tip: Raise HARM MIX in Card 4 for formant-locked spectral chord stacks!";
    repaint(0, getHeight() - 32, getWidth(), 32);
}

void ChoirFairyAudioProcessorEditor::applyChordQuickVoicing(int chordIdx)
{
    if (chordIdx < 0 || chordIdx >= 11)
        return;

    const auto& def = kChordQuicks[chordIdx];
    auto setChoice = [&](const juce::String& id, int idx)
    {
        if (auto* param = processorRef.apvts.getParameter(id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(idx)));
            param->endChangeGesture();
        }
    };

    setChoice("harmVoice1", def.v1);
    setChoice("harmVoice2", def.v2);
    setChoice("harmVoice3", def.v3);
}

void ChoirFairyAudioProcessorEditor::syncChordBoxFromVoices()
{
    const int v1 = harmVoice1Box.getSelectedItemIndex();
    const int v2 = harmVoice2Box.getSelectedItemIndex();
    const int v3 = harmVoice3Box.getSelectedItemIndex();

    int matchId = 12; // Custom Voicing
    for (int i = 0; i < 11; ++i)
    {
        if (kChordQuicks[i].v1 == v1 && kChordQuicks[i].v2 == v2 && kChordQuicks[i].v3 == v3)
        {
            matchId = i + 1;
            break;
        }
    }

    if (chordQuickBox.getSelectedId() != matchId)
    {
        updatingChordQuick = true;
        chordQuickBox.setSelectedId(matchId, juce::dontSendNotification);
        updatingChordQuick = false;
    }
}

void ChoirFairyAudioProcessorEditor::loadFactoryPresetByIdx(int idx)
{
    const auto& list = ChoirPresetManager::getFactoryPresets();
    if (idx < 0 || idx >= static_cast<int>(list.size()))
        return;

    currentFactoryPresetIdx = idx;
    presetBox.setSelectedId(idx + 1, juce::dontSendNotification);
    ChoirPresetManager::applyFactoryPreset(processorRef.apvts, idx);
    syncChordBoxFromVoices();
    hoverTipText = "Preset: " + list[static_cast<size_t>(idx)].tip;
    repaint(0, getHeight() - 32, getWidth(), 32);
}

void ChoirFairyAudioProcessorEditor::openSavePresetDialog()
{
    auto startDir = ChoirPresetManager::getUserPresetDirectory();
    fileChooser = std::make_unique<juce::FileChooser>(
        "Save Choir Fairy Preset", startDir.getChildFile("MyChoirPreset.xml"), "*.xml");

    constexpr int flags = juce::FileBrowserComponent::saveMode
                        | juce::FileBrowserComponent::canSelectFiles
                        | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<ChoirFairyAudioProcessorEditor> safeThis(this);
    fileChooser->launchAsync(flags, [safeThis](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto f = fc.getResult();
        if (f != juce::File {})
        {
            auto target = f.hasFileExtension(".xml") ? f : f.withFileExtension(".xml");
            if (ChoirPresetManager::saveUserPreset(safeThis->processorRef.apvts, target))
            {
                safeThis->hoverTipText = "Saved preset: " + target.getFileName();
                safeThis->repaint(0, safeThis->getHeight() - 32, safeThis->getWidth(), 32);
            }
        }
    });
}

void ChoirFairyAudioProcessorEditor::openLoadPresetDialog()
{
    auto startDir = ChoirPresetManager::getUserPresetDirectory();
    fileChooser = std::make_unique<juce::FileChooser>(
        "Load Choir Fairy Preset", startDir, "*.xml");

    constexpr int flags = juce::FileBrowserComponent::openMode
                        | juce::FileBrowserComponent::canSelectFiles;

    juce::Component::SafePointer<ChoirFairyAudioProcessorEditor> safeThis(this);
    fileChooser->launchAsync(flags, [safeThis](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        auto f = fc.getResult();
        if (f.existsAsFile())
        {
            if (ChoirPresetManager::loadUserPreset(safeThis->processorRef.apvts, f))
            {
                safeThis->presetBox.setText(f.getFileNameWithoutExtension(), juce::dontSendNotification);
                safeThis->syncChordBoxFromVoices();
                safeThis->hoverTipText = "Loaded user preset: " + f.getFileName();
                safeThis->repaint(0, safeThis->getHeight() - 32, safeThis->getWidth(), 32);
            }
        }
    });
}

void ChoirFairyAudioProcessorEditor::timerCallback()
{
    syncChordBoxFromVoices();

    const float hMixVal = static_cast<float>(harmMixKnob.getValue());
    const bool  hSolo   = harmSoloBtn.getToggleState();

    spectrumView.updateFrame(
        slopeBox.getSelectedItemIndex(),
        phaseModeBox.getSelectedItemIndex(),
        static_cast<int>(std::round(numHarmKnob.getValue())),
        static_cast<float>(airBlendKnob.getValue()),
        hMixVal,
        hSolo
    );

    mascotView.updateActivity(
        processorRef.getConfidence(),
        voiceModeBox.getSelectedItemIndex(),
        static_cast<float>(widthKnob.getValue()),
        static_cast<float>(mixKnob.getValue()),
        static_cast<float>(driftKnob.getValue()),
        bypassBtn.getToggleState(),
        hMixVal,
        hSolo
    );
}

void ChoirFairyAudioProcessorEditor::paint(juce::Graphics& g)
{
    using namespace sylredhel::sketch;
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());

    // 1. Warm Cream Sketchbook Paper Backdrop
    juce::ColourGradient paper(kPaperTop, 0.0f, 0.0f, kPaperBot, 0.0f, h, false);
    g.setGradientFill(paper);
    g.fillAll();

    g.setColour(kGridLine.withAlpha(0.35f));
    for (float y = 58.0f; y < h - 30.0f; y += 26.0f)
        g.drawHorizontalLine(static_cast<int>(y), 24.0f, w - 12.0f);

    // Sketchbook spiral binding holes
    g.setColour(kGraphiteMid.withAlpha(0.20f));
    g.drawVerticalLine(20, 0.0f, h);
    for (float y = 26.0f; y < h - 18.0f; y += 34.0f)
    {
        g.setColour(kGraphite.withAlpha(0.18f));
        g.fillEllipse(6.0f, y, 8.0f, 8.0f);
        g.setColour(kGraphiteMid.withAlpha(0.45f));
        g.drawEllipse(6.0f, y, 8.0f, 8.0f, 1.0f);
        g.drawLine(0.0f, y + 4.0f, 9.0f, y + 4.0f, 1.4f);
    }

    // 2. Top Sketchbook Header Strip
    g.setColour(kCardFill.withAlpha(0.85f));
    g.fillRect(21.0f, 0.0f, w - 21.0f, 52.0f);
    g.setColour(kGraphiteMid.withAlpha(0.55f));
    g.drawHorizontalLine(52, 21.0f, w);
    g.setColour(kGraphiteLt.withAlpha(0.30f));
    g.drawHorizontalLine(54, 21.0f, w);

    // Hand-drawn Warm Gold Choir Note Emblem Swatch
    const juce::Rectangle<float> swatch(30.0f, 13.0f, 24.0f, 24.0f);
    g.setColour(kWarmGold.withAlpha(0.22f));
    g.fillRoundedRectangle(swatch, 4.0f);
    g.setColour(kGraphite);
    g.drawRoundedRectangle(swatch, 4.0f, 1.4f);
    g.setColour(kWarmGold.darker(0.12f));
    g.fillEllipse(34.5f, 28.0f, 5.2f, 3.8f);
    g.fillEllipse(43.5f, 26.5f, 5.2f, 3.8f);
    g.drawLine(39.3f, 29.6f, 39.3f, 19.0f, 1.4f);
    g.drawLine(48.3f, 28.1f, 48.3f, 17.5f, 1.4f);
    g.drawLine(39.3f, 19.0f, 48.3f, 17.5f, 1.8f);

    g.setColour(kGraphiteMid);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::italic)));
    g.drawText("Sylredhel", 64, 7, 150, 14, juce::Justification::centredLeft);

    g.setColour(kGraphite);
    g.setFont(juce::Font(juce::FontOptions(19.5f, juce::Font::bold)));
    g.drawText("CHOIR FAIRY", 63, 21, 170, 24, juce::Justification::centredLeft);

    g.setColour(kWarmGold);
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText("v2.2.0", 204, 26, 46, 16, juce::Justification::centredLeft);

    // Right Header Spec Pill
    const juce::Rectangle<float> pill(806.0f, 14.0f, 202.0f, 24.0f);
    g.setColour(kPlum.withAlpha(0.12f));
    g.fillRoundedRectangle(pill, 4.5f);
    drawSketchBox(g, pill, 4.5f, kPlum.withAlpha(0.55f));
    g.setColour(kPlum.darker(0.20f));
    g.setFont(juce::Font(juce::FontOptions(8.7f, juce::Font::bold)));
    g.drawText("SMS CHOIR  |  SPECTRAL HARMONY", pill.toNearestInt(), juce::Justification::centred);

    // 3. Four Sketchbook Control Cards
    auto drawCard = [&g](juce::Rectangle<float> r, const juce::String& title, juce::Colour accent, float barWidth = 174.0f)
    {
        g.setColour(kCardFill.withAlpha(0.92f));
        g.fillRoundedRectangle(r, 6.0f);
        drawSketchBox(g, r, 6.0f, kGraphiteMid);

        g.setColour(accent.withAlpha(0.28f));
        g.fillRoundedRectangle(r.getX() + 12.0f, r.getY() + 21.0f, barWidth, 5.0f, 2.5f);

        g.setColour(kGraphite);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(title, static_cast<int>(r.getX() + 14), static_cast<int>(r.getY() + 8),
                   static_cast<int>(r.getWidth() - 28), 16, juce::Justification::centredLeft);
    };

    drawCard({ 32.0f,  284.0f, 264.0f, 316.0f }, "1. SURGICAL LOW-CUT & f0",                 kTerracotta);
    drawCard({ 308.0f, 284.0f, 480.0f, 316.0f }, "2. SMS STEREO CHOIR ENGINE",                kWarmGold);
    drawCard({ 800.0f, 284.0f, 208.0f, 316.0f }, "3. MONITOR & OUTPUT",                       kSlateBlue);
    drawCard({ 32.0f,  612.0f, 976.0f, 142.0f }, "4. HARMONIC RECONSTRUCTION HARMONIZER",     kPlum, 276.0f);

    // Subtle inner dividers
    g.setColour(kGridLine);
    g.drawHorizontalLine(474, 46.0f, 282.0f);
    g.drawHorizontalLine(452, 322.0f, 774.0f);
    g.drawVerticalLine(488, 640.0f, 742.0f);

    auto lbl = [&g](const juce::String& txt, int x, int y, int width, juce::Colour col = kGraphiteMid)
    {
        g.setColour(col);
        g.setFont(juce::Font(juce::FontOptions(8.6f, juce::Font::bold)));
        g.drawText(txt, x, y, width, 13, juce::Justification::centred);
    };

    // Card 1 Labels
    lbl("SLOPE",   44, 318, 114, kTerracotta);
    lbl("PHASE",  168, 318, 114, kTerracotta);
    lbl("OFFSET",  52, 374,  98, kTerracotta);
    lbl("FLOOR",  174, 374,  98, kTerracotta);
    lbl("MIN f0",  52, 482,  98, kWarmGold.darker(0.10f));
    lbl("MAX f0", 174, 482,  98, kWarmGold.darker(0.10f));

    // Card 2 Labels
    lbl("ENSEMBLE",    566, 293,  62, kWarmGold.darker(0.12f));
    lbl("HARMONICS",   322, 330, 104, kWarmGold.darker(0.12f));
    lbl("DETUNE",      436, 330, 104, kWarmGold.darker(0.12f));
    lbl("TIMING",      550, 330, 104, kWarmGold.darker(0.12f));
    lbl("HUMAN DRIFT", 664, 330, 104, kWarmGold.darker(0.12f));

    lbl("AIR BLEND",   321, 462,  86, kSlateBlue);
    lbl("TONE TILT",   413, 462,  86, kSlateBlue);
    lbl("FORMANT",     505, 462,  86, kTerracotta);
    lbl("WIDTH",       597, 462,  86, kSageTeal);
    lbl("MIX",         689, 462,  86, kSageTeal);

    // Card 3 Labels
    lbl("AUDITION MODE", 814, 318, 180, kSlateBlue);
    lbl("OUTPUT GAIN",   846, 386, 116, kGraphiteMid);

    g.setColour(kGraphiteMid);
    g.setFont(juce::Font(juce::FontOptions(8.2f, juce::Font::italic)));
    g.drawFittedText("True spectral envelope E(f)\nHarmonic-ratio reconstruction\nZero-chipmunk vocal chords.",
                     812, 492, 184, 38, juce::Justification::centred, 3);

    // Card 4 Labels (Harmonic Reconstruction Harmonizer)
    g.setColour(kPlum.withAlpha(0.85f));
    g.setFont(juce::Font(juce::FontOptions(8.4f, juce::Font::italic)));
    g.drawText("Formant-locked harmonic synthesis  |  Not pitch shifting", 326, 621, 360, 14, juce::Justification::centredLeft);

    lbl("KEY",            46, 642,  72, kPlum);
    lbl("SCALE / MODE",  126, 642, 152, kPlum);
    lbl("CHORD VOICING", 286, 642, 186, kPlum);

    lbl("VOICE 1 (L-MID)",  46, 694, 136, kPlum);
    lbl("VOICE 2 (R-MID)", 191, 694, 136, kPlum);
    lbl("VOICE 3 (WIDE)",  336, 694, 136, kPlum);

    lbl("HARM MIX",    504, 642, 88, kPlum);
    lbl("TIMBRE LOCK", 602, 642, 88, kSageTeal);
    lbl("SPREAD",      700, 642, 88, kWarmGold.darker(0.12f));
    lbl("HARM TONE",   798, 642, 88, kSlateBlue);
    lbl("VOICED AIR",  896, 642, 88, kSlateBlue);

    // 4. Bottom 1-Line Hover Guide Bar
    const auto bar = juce::Rectangle<float>(32.0f, h - 32.0f, w - 64.0f, 24.0f);
    g.setColour(kCardFill.withAlpha(0.90f));
    g.fillRoundedRectangle(bar, 4.0f);
    drawSketchBox(g, bar, 4.0f, kGraphiteLt);

    g.setColour(kWarmGold.darker(0.12f));
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText("GUIDE:", static_cast<int>(bar.getX() + 10), static_cast<int>(bar.getY()), 48, 24,
               juce::Justification::centredLeft);

    g.setColour(kGraphite);
    g.setFont(juce::Font(juce::FontOptions(10.2f, juce::Font::plain)));
    g.drawText(hoverTipText, static_cast<int>(bar.getX() + 58), static_cast<int>(bar.getY()),
               static_cast<int>(bar.getWidth() - 68), 24, juce::Justification::centredLeft, true);
}

void ChoirFairyAudioProcessorEditor::resized()
{
    // Header: Preset Bar
    prevPresetBtn.setBounds(252, 13,  26, 26);
    presetBox.setBounds(282,     13, 286, 26);
    nextPresetBtn.setBounds(572, 13,  26, 26);
    savePresetBtn.setBounds(606, 13,  56, 26);
    loadPresetBtn.setBounds(666, 13,  56, 26);

    // Upper Visual Row
    spectrumView.setBounds(32,  64, 788, 208);
    mascotView.setBounds(832,   64, 176, 208);

    // Card 1: Surgical Tracking Low-Cut & Pitch Range
    slopeBox.setBounds(44,      334, 114, 26);
    phaseModeBox.setBounds(168, 334, 114, 26);
    offsetKnob.setBounds(56,    388,  90, 82);
    floorKnob.setBounds(178,    388,  90, 82);
    minF0Knob.setBounds(56,     496,  90, 92);
    maxF0Knob.setBounds(178,    496,  90, 92);

    // Card 2: 20-Harmonic SMS Stereo Choir Engine
    voiceModeBox.setBounds(630, 290, 146, 24);

    numHarmKnob.setBounds(326,    346, 96,  98);
    detuneKnob.setBounds(440,     346, 96,  98);
    timingKnob.setBounds(554,     346, 96,  98);
    driftKnob.setBounds(668,      346, 96,  98);

    airBlendKnob.setBounds(321,   478, 86, 102);
    tiltKnob.setBounds(413,       478, 86, 102);
    formantVarKnob.setBounds(505, 478, 86, 102);
    widthKnob.setBounds(597,      478, 86, 102);
    mixKnob.setBounds(689,        478, 86, 102);

    // Card 3: Monitor & Output
    auditionBox.setBounds(814, 334, 180, 28);
    outGainKnob.setBounds(856, 400,  96, 88);
    bypassBtn.setBounds(814,   542, 180, 34);

    // Card 4: Harmonic Reconstruction Harmonizer
    harmSoloBtn.setBounds(884, 616, 110, 22);

    harmKeyBox.setBounds(46,     657,  72, 26);
    harmScaleBox.setBounds(126,  657, 152, 26);
    chordQuickBox.setBounds(286, 657, 186, 26);

    harmVoice1Box.setBounds(46,  709, 136, 26);
    harmVoice2Box.setBounds(191, 709, 136, 26);
    harmVoice3Box.setBounds(336, 709, 136, 26);

    harmMixKnob.setBounds(504,        656, 88, 90);
    harmTimbreLockKnob.setBounds(602, 656, 88, 90);
    harmSpreadKnob.setBounds(700,     656, 88, 90);
    harmTiltKnob.setBounds(798,       656, 88, 90);
    harmAirKnob.setBounds(896,        656, 88, 90);
}
