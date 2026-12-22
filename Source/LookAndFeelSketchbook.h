#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace sylredhel::sketch
{
    static inline const juce::Colour kPaperTop    { 0xfff7f2e6 };
    static inline const juce::Colour kPaperBot    { 0xffece3cf };
    static inline const juce::Colour kCardFill    { 0xfffaf6ec };
    static inline const juce::Colour kPlotBg      { 0xfff3ecd9 };
    static inline const juce::Colour kGraphite    { 0xff2f2c28 };
    static inline const juce::Colour kGraphiteMid { 0xff5a544b };
    static inline const juce::Colour kGraphiteLt  { 0xff9b9283 };
    static inline const juce::Colour kGridLine    { 0xffdfd6c1 };

    // Choir Fairy Signature Pencil: Warm Gold Ochre (#b88228)
    static inline const juce::Colour kWarmGold    { 0xffb88228 };
    static inline const juce::Colour kGoldLight   { 0xffdfc07a };
    static inline const juce::Colour kTerracotta  { 0xffc6523c };
    static inline const juce::Colour kSlateBlue   { 0xff466987 };
    static inline const juce::Colour kSageTeal    { 0xff2f8578 };
    static inline const juce::Colour kPlum        { 0xff73538c };

    static inline void drawSketchBox(juce::Graphics& g, juce::Rectangle<float> r,
                                     float corner = 6.0f, juce::Colour strokeCol = kGraphiteMid)
    {
        g.setColour(strokeCol.withAlpha(0.78f));
        g.drawRoundedRectangle(r, corner, 1.35f);
        g.setColour(strokeCol.withAlpha(0.24f));
        g.drawRoundedRectangle(r.translated(0.9f, 0.7f).reduced(0.4f), corner, 0.9f);
    }

    static inline void drawPencilHatch(juce::Graphics& g, juce::Rectangle<float> r,
                                       juce::Colour col, float step = 7.0f)
    {
        g.saveState();
        g.reduceClipRegion(r.toNearestInt());
        g.setColour(col);
        const float h = r.getHeight();
        for (float x = r.getX() - h; x < r.getRight() + h; x += step)
            g.drawLine(x, r.getBottom(), x + h, r.getY(), 0.75f);
        g.restoreState();
    }
}

class LookAndFeelSketchbook : public juce::LookAndFeel_V4
{
public:
    static constexpr const char* kAccentProp  = "sylAccent";
    static constexpr const char* kBipolarProp = "sylBipolar";

    LookAndFeelSketchbook()
    {
        using namespace sylredhel::sketch;
        setColour(juce::ComboBox::backgroundColourId, kCardFill);
        setColour(juce::ComboBox::textColourId,       kGraphite);
        setColour(juce::ComboBox::outlineColourId,    kGraphiteMid);
        setColour(juce::ComboBox::arrowColourId,      kGraphite);

        setColour(juce::PopupMenu::backgroundColourId,            kPaperTop);
        setColour(juce::PopupMenu::textColourId,                  kGraphite);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, kWarmGold.withAlpha(0.22f));
        setColour(juce::PopupMenu::highlightedTextColourId,       kGraphite);

        setColour(juce::TextButton::buttonColourId,   kCardFill);
        setColour(juce::TextButton::buttonOnColourId, kWarmGold.withAlpha(0.24f));
        setColour(juce::TextButton::textColourOffId,  kGraphite);
        setColour(juce::TextButton::textColourOnId,   kGraphite);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override
    {
        using namespace sylredhel::sketch;
        auto b = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
        g.setColour(box.isMouseOver() ? juce::Colour(0xfffffbf2) : kCardFill);
        g.fillRoundedRectangle(b, 4.5f);
        drawSketchBox(g, b, 4.5f, box.isMouseOver() ? kGraphite : kGraphiteMid);

        const float cx = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
        const float cy = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath(cx - 4.0f, cy - 2.0f);
        arrow.lineTo(cx, cy + 2.8f);
        arrow.lineTo(cx + 4.0f, cy - 2.0f);
        g.setColour(kGraphite);
        g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& btn,
                              const juce::Colour&, bool isHighlighted, bool isDown) override
    {
        using namespace sylredhel::sketch;
        auto b = btn.getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(isDown ? kGridLine : (isHighlighted ? juce::Colour(0xfffffbf2) : kCardFill));
        g.fillRoundedRectangle(b, 4.5f);
        drawSketchBox(g, b, 4.5f, isHighlighted ? kGraphite : kGraphiteMid);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider& slider) override
    {
        using namespace sylredhel::sketch;
        const auto b = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                              static_cast<float>(width), static_cast<float>(height));
        const float cx = b.getCentreX();
        const float cy = b.getCentreY() + 1.0f;
        const float r  = juce::jmin(b.getWidth(), b.getHeight()) * 0.34f;
        const float angle = startAngle + sliderPos * (endAngle - startAngle);

        const uint32_t colHex = static_cast<uint32_t>(
            static_cast<int>(slider.getProperties().getWithDefault(kAccentProp, static_cast<int>(0xffb88228))));
        const bool bipolar = static_cast<bool>(slider.getProperties().getWithDefault(kBipolarProp, false));
        const juce::Colour accent(colHex);

        const float tickR1 = r + 3.5f;
        const float tickR2 = r + 6.5f;
        g.setColour(kGraphiteLt.withAlpha(0.75f));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (static_cast<float>(i) / 10.0f) * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
            g.drawLine(cx + std::cos(a) * tickR1, cy + std::sin(a) * tickR1,
                       cx + std::cos(a) * tickR2, cy + std::sin(a) * tickR2, (i == 0 || i == 5 || i == 10) ? 1.4f : 0.9f);
        }

        const float arcR = r + 5.0f;
        const float midAngle = 0.5f * (startAngle + endAngle);
        if (bipolar)
        {
            if (std::abs(angle - midAngle) > 0.01f)
            {
                juce::Path valArc;
                valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f,
                                     std::min(midAngle, angle), std::max(midAngle, angle), true);
                g.setColour(accent.withAlpha(0.88f));
                g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour(accent.withAlpha(0.28f));
                g.strokePath(valArc, juce::PathStrokeType(4.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour(kGraphite);
            g.drawVerticalLine(static_cast<int>(cx), cy - arcR - 4.0f, cy - arcR + 1.5f);
        }
        else if (sliderPos > 0.002f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, startAngle, angle, true);
            g.setColour(accent.withAlpha(0.88f));
            g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(accent.withAlpha(0.28f));
            g.strokePath(valArc, juce::PathStrokeType(4.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour(kGraphite.withAlpha(0.10f));
        g.fillEllipse(cx - r + 1.8f, cy - r + 2.4f, r * 2.0f, r * 2.0f);

        juce::ColourGradient cap(juce::Colour(0xfffffcf5), cx - r * 0.4f, cy - r * 0.5f,
                                 juce::Colour(0xffe9dfc9), cx + r * 0.6f, cy + r * 0.6f, false);
        g.setGradientFill(cap);
        g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

        g.setColour(kGraphite.withAlpha(0.85f));
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.5f);
        g.setColour(kGraphite.withAlpha(0.28f));
        g.drawEllipse(cx - r + 0.8f, cy - r - 0.5f, r * 2.0f - 0.5f, r * 2.0f + 0.3f, 0.9f);

        const float ptrA = angle - juce::MathConstants<float>::halfPi;
        g.setColour(accent);
        g.drawLine(cx + std::cos(ptrA) * (r * 0.22f), cy + std::sin(ptrA) * (r * 0.22f),
                   cx + std::cos(ptrA) * (r * 0.84f), cy + std::sin(ptrA) * (r * 0.84f), 2.4f);
        g.setColour(kGraphite);
        g.fillEllipse(cx - 2.0f, cy - 2.0f, 4.0f, 4.0f);
    }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& btn,
                          bool isHighlighted, bool) override
    {
        using namespace sylredhel::sketch;
        auto b = btn.getLocalBounds().toFloat().reduced(1.5f);
        const bool isOn = btn.getToggleState();
        const bool isBypass = btn.getButtonText().containsIgnoreCase("BYPASS");
        const bool isSolo   = btn.getButtonText().containsIgnoreCase("SOLO");

        const juce::Colour accent = isBypass ? kTerracotta : (isSolo ? kPlum : kWarmGold);
        const juce::Colour fillCol = isOn
            ? accent.withAlpha(0.24f)
            : (isHighlighted ? juce::Colour(0xfffffbf2) : kCardFill);
        const juce::Colour rimCol = isOn
            ? accent
            : (isHighlighted ? kGraphite : kGraphiteMid);

        g.setColour(fillCol);
        g.fillRoundedRectangle(b, 4.5f);
        if (isOn)
            drawPencilHatch(g, b.reduced(1.5f), rimCol.withAlpha(0.18f), 6.0f);
        drawSketchBox(g, b, 4.5f, rimCol);

        g.setColour(isOn ? accent.darker(0.32f) : kGraphite);
        g.setFont(juce::Font(juce::FontOptions(9.8f, juce::Font::bold)));
        g.drawText(btn.getButtonText(), b.toNearestInt(), juce::Justification::centred);
    }
};

/**
 * DSP-Linked Animated Choir Fairy Mascot (Sketchbook Pencil Style):
 *   - Lead Choir Fairy holds an open songbook while 2 or 4 golden harmonic echo
 *     fairies fan out left/right in live proportion to WIDTH, MIX, and pitch lock!
 */
class ChoirFairyMascot : public juce::Component
{
public:
    void updateActivity(float confidenceIn, int voiceModeIn, float widthPctIn, float mixPctIn, float driftPctIn,
                        bool bypassIn = false, float harmMixPctIn = 0.0f, bool harmSoloIn = false)
    {
        isBypassed = bypassIn;
        const float mix01   = juce::jlimit(0.0f, 1.0f, mixPctIn * 0.01f);
        const float hMix01  = harmSoloIn ? 1.0f : juce::jlimit(0.0f, 1.0f, harmMixPctIn * 0.01f);
        const float width01 = juce::jlimit(0.0f, 1.5f, widthPctIn * 0.01f);
        const float effConf = bypassIn ? 0.0f : confidenceIn;
        const float totalWet = juce::jlimit(0.0f, 1.0f, std::max(mix01, hMix01));
        const float target  = juce::jlimit(0.0f, 1.0f, effConf * (0.35f + 0.65f * totalWet));

        activity   = activity * 0.80f + target * 0.20f;
        confSmooth = confSmooth * 0.82f + effConf * 0.18f;
        widthSm    = widthSm * 0.84f + width01 * 0.16f;
        mixSm      = mixSm * 0.84f + totalWet * 0.16f;
        harmSm     = harmSm * 0.84f + hMix01 * 0.16f;
        driftSm    = driftSm * 0.85f + juce::jlimit(0.0f, 1.0f, driftPctIn * 0.01f) * 0.15f;
        fourVoices = (voiceModeIn > 0);
        harmActive = (hMix01 > 0.02f);

        singPhase += 0.065f + 0.09f * activity + 0.04f * driftSm;
        if (singPhase > 628.3185f) singPhase -= 628.3185f;

        notePhase += 0.020f + 0.045f * activity;
        if (notePhase > 100.0f) notePhase -= 100.0f;

        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        using namespace sylredhel::sketch;
        auto b = getLocalBounds().toFloat();

        g.setColour(kPlotBg);
        g.fillRoundedRectangle(b, 6.0f);
        drawSketchBox(g, b.reduced(0.6f), 6.0f, kGraphiteMid);

        // Warm Gold masking tape strip at top
        g.setColour(kWarmGold.withAlpha(0.26f));
        g.fillRect(b.getCentreX() - 22.0f, b.getY() - 1.0f, 44.0f, 10.0f);

        const float cx = b.getCentreX();
        const float baseY = b.getY() + 104.0f;

        // Soft stage floor line
        g.setColour(kGraphiteLt.withAlpha(0.45f));
        g.drawLine(b.getX() + 16.0f, b.getBottom() - 32.0f, b.getRight() - 16.0f, b.getBottom() - 32.0f, 1.1f);

        // 1. Harmonic Echo Choir Silhouettes (2 or 4 voices fanning out by WIDTH!)
        auto drawEchoFairy = [&](float ex, float ey, float scale, float alpha, juce::Colour tint)
        {
            const float hr = 11.5f * scale;
            const float bw = 11.0f * scale;
            const float bh = 18.0f * scale;

            // Echo wings
            juce::Path ewL, ewR;
            ewL.addEllipse(ex - hr * 1.95f, ey + 2.0f * scale, 14.0f * scale, 8.5f * scale);
            ewR.addEllipse(ex + hr * 0.72f, ey + 2.0f * scale, 14.0f * scale, 8.5f * scale);
            g.setColour(tint.withAlpha(alpha * 0.28f));
            g.fillPath(ewL); g.fillPath(ewR);
            g.setColour(tint.withAlpha(alpha * 0.65f));
            g.strokePath(ewL, juce::PathStrokeType(0.95f));
            g.strokePath(ewR, juce::PathStrokeType(0.95f));

            // Echo robe
            juce::Path robe;
            robe.startNewSubPath(ex - bw * 0.65f, ey + hr * 0.75f);
            robe.lineTo(ex + bw * 0.65f, ey + hr * 0.75f);
            robe.lineTo(ex + bw, ey + hr * 0.75f + bh);
            robe.lineTo(ex - bw, ey + hr * 0.75f + bh);
            robe.closeSubPath();
            g.setColour(tint.withAlpha(alpha * 0.22f));
            g.fillPath(robe);
            g.setColour(tint.withAlpha(alpha * 0.72f));
            g.strokePath(robe, juce::PathStrokeType(1.05f));

            // Echo head & singing 'o' mouth
            g.setColour(kCardFill.withAlpha(alpha * 0.90f));
            g.fillEllipse(ex - hr, ey - hr * 0.88f, hr * 2.0f, hr * 1.76f);
            g.setColour(tint.withAlpha(alpha * 0.82f));
            g.drawEllipse(ex - hr, ey - hr * 0.88f, hr * 2.0f, hr * 1.76f, 1.15f);

            // Tiny closed happy eyes + singing mouth
            g.fillEllipse(ex - 3.6f * scale, ey - 1.5f * scale, 2.0f * scale, 2.0f * scale);
            g.fillEllipse(ex + 1.6f * scale, ey - 1.5f * scale, 2.0f * scale, 2.0f * scale);
            g.drawEllipse(ex - 1.6f * scale, ey + 2.5f * scale, 3.2f * scale, (2.2f + 1.8f * activity) * scale, 0.95f);
        };

        const float spreadBase = 24.0f + 24.0f * std::min(widthSm, 1.25f);
        const float echoAlpha  = juce::jlimit(0.18f, 0.92f, 0.24f + 0.50f * mixSm + 0.30f * activity);

        if (fourVoices)
        {
            // Outer pair (further left & right, slight phase sway)
            const float swayOut = std::sin(singPhase * 0.9f + 1.3f) * (1.8f + 3.0f * driftSm);
            drawEchoFairy(cx - spreadBase * 1.12f, baseY - 12.0f + swayOut, 0.68f, echoAlpha * 0.72f, kSlateBlue);
            drawEchoFairy(cx + spreadBase * 1.12f, baseY - 12.0f - swayOut, 0.68f, echoAlpha * 0.72f, kSlateBlue);
        }

        // Inner stereo double pair (warm gold echoes)
        const float swayIn = std::sin(singPhase + 0.6f) * (1.6f + 2.6f * driftSm);
        drawEchoFairy(cx - spreadBase * 0.66f, baseY - 4.0f - swayIn, 0.80f, echoAlpha, kWarmGold);
        drawEchoFairy(cx + spreadBase * 0.66f, baseY - 4.0f + swayIn, 0.80f, echoAlpha, kWarmGold);

        // 2. Central Lead Choir Fairy (holding tiny sketchbook songbook!)
        const float bob = std::sin(singPhase * 1.1f) * (1.4f + 2.4f * activity);
        const float cy  = baseY + 6.0f + bob;
        const float wingFlap = std::sin(singPhase * 2.1f) * (2.0f + 4.0f * activity);

        // Lead fairy wings
        juce::Path wL, wR;
        wL.addEllipse(cx - 38.0f, cy - 12.0f - wingFlap, 24.0f, 14.0f);
        wR.addEllipse(cx + 14.0f, cy - 12.0f - wingFlap, 24.0f, 14.0f);
        g.setColour(kCardFill.withAlpha(0.95f));
        g.fillPath(wL); g.fillPath(wR);
        g.setColour(kGoldLight.withAlpha(0.32f));
        g.fillPath(wL); g.fillPath(wR);
        g.setColour(kGraphiteMid);
        g.strokePath(wL, juce::PathStrokeType(1.2f));
        g.strokePath(wR, juce::PathStrokeType(1.2f));

        // Choir robe / cape
        juce::Path robe;
        robe.startNewSubPath(cx - 11.0f, cy - 4.0f);
        robe.lineTo(cx + 11.0f, cy - 4.0f);
        robe.quadraticTo(cx + 19.0f, cy + 16.0f, cx + 17.0f, cy + 32.0f);
        robe.lineTo(cx - 17.0f, cy + 32.0f);
        robe.quadraticTo(cx - 19.0f, cy + 16.0f, cx - 11.0f, cy - 4.0f);
        robe.closeSubPath();
        g.setColour(juce::Colour(0xfffffbf0));
        g.fillPath(robe);
        g.setColour(kWarmGold.withAlpha(0.24f));
        g.fillPath(robe);
        g.setColour(kGraphite);
        g.strokePath(robe, juce::PathStrokeType(1.55f));

        // Gold collar bow
        g.setColour(kWarmGold);
        g.drawLine(cx - 7.0f, cy + 1.0f, cx + 7.0f, cy + 1.0f, 2.0f);

        // Lead head
        const float hx = cx;
        const float hy = cy - 22.0f;
        const float rx = 17.5f;
        const float ry = 15.2f;

        // Subtle golden (+ plum harmony) halo arc above head when singing!
        if (activity > 0.10f)
        {
            g.setColour(kWarmGold.withAlpha(0.75f * activity));
            g.drawEllipse(hx - 13.0f, hy - ry - 9.0f, 26.0f, 6.0f, 1.3f);
            if (harmSm > 0.05f)
            {
                g.setColour(kPlum.withAlpha(0.72f * activity * harmSm));
                g.drawEllipse(hx - 18.0f, hy - ry - 12.5f, 36.0f, 8.0f, 1.2f);
            }
        }

        g.setColour(juce::Colour(0xfffffcf5));
        g.fillEllipse(hx - rx, hy - ry, rx * 2.0f, ry * 2.0f);
        g.setColour(kGraphite);
        g.drawEllipse(hx - rx, hy - ry, rx * 2.0f, ry * 2.0f, 1.5f);
        g.setColour(kGraphite.withAlpha(0.22f));
        g.drawEllipse(hx - rx + 0.7f, hy - ry + 0.4f, rx * 2.0f - 0.4f, ry * 2.0f - 0.5f, 0.9f);

        // Joyful singing eyes
        g.setColour(kGraphite);
        if (confSmooth > 0.30f)
        {
            juce::Path eL, eR;
            eL.startNewSubPath(hx - 10.0f, hy + 0.5f);
            eL.quadraticTo(hx - 6.5f, hy - 3.2f, hx - 3.0f, hy + 0.5f);
            eR.startNewSubPath(hx + 3.0f, hy + 0.5f);
            eR.quadraticTo(hx + 6.5f, hy - 3.2f, hx + 10.0f, hy + 0.5f);
            g.strokePath(eL, juce::PathStrokeType(1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.strokePath(eR, juce::PathStrokeType(1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            g.fillEllipse(hx - 8.2f, hy - 2.0f, 3.5f, 4.0f);
            g.fillEllipse(hx + 4.7f, hy - 2.0f, 3.5f, 4.0f);
        }

        // Rosy blush
        g.setColour(kTerracotta.withAlpha(0.20f + 0.18f * activity));
        g.fillEllipse(hx - 13.5f, hy + 3.2f, 5.2f, 3.0f);
        g.fillEllipse(hx + 8.3f,  hy + 3.2f, 5.2f, 3.0f);

        // Singing mouth (opens smoothly into an 'O' with pitch activity!)
        g.setColour(kGraphite);
        if (activity > 0.18f)
        {
            const float mw = 4.2f + 2.2f * activity;
            const float mh = 3.2f + 3.6f * activity;
            g.setColour(kTerracotta.withAlpha(0.35f));
            g.fillEllipse(hx - mw * 0.5f, hy + 5.2f, mw, mh);
            g.setColour(kGraphite);
            g.drawEllipse(hx - mw * 0.5f, hy + 5.2f, mw, mh, 1.25f);
        }
        else
        {
            juce::Path sm;
            sm.startNewSubPath(hx - 3.0f, hy + 6.6f);
            sm.quadraticTo(hx, hy + 8.8f, hx + 3.0f, hy + 6.6f);
            g.strokePath(sm, juce::PathStrokeType(1.2f));
        }

        // Tiny open songbook held in front of chest!
        const float bkY = cy + 12.0f;
        juce::Path book;
        book.startNewSubPath(cx - 12.0f, bkY - 3.0f);
        book.quadraticTo(cx - 6.0f, bkY - 6.0f, cx, bkY - 2.0f);
        book.quadraticTo(cx + 6.0f, bkY - 6.0f, cx + 12.0f, bkY - 3.0f);
        book.lineTo(cx + 12.0f, bkY + 9.0f);
        book.quadraticTo(cx + 6.0f, bkY + 6.5f, cx, bkY + 10.0f);
        book.quadraticTo(cx - 6.0f, bkY + 6.5f, cx - 12.0f, bkY + 9.0f);
        book.closeSubPath();
        g.setColour(juce::Colour(0xfffffdf7));
        g.fillPath(book);
        g.setColour(kGraphite);
        g.strokePath(book, juce::PathStrokeType(1.25f));
        g.drawLine(cx, bkY - 2.0f, cx, bkY + 10.0f, 1.0f);
        g.fillEllipse(cx - 14.5f, bkY + 1.0f, 4.0f, 4.0f);
        g.fillEllipse(cx + 10.5f, bkY + 1.0f, 4.0f, 4.0f);

        // 3. Floating Golden & Plum Harmony Music Note Doodles rising upward when choir sings!
        if (activity > 0.10f)
        {
            const float nA = std::min(0.92f, activity * 1.35f);
            const int noteCnt = harmActive ? 6 : 4;
            for (int i = 0; i < noteCnt; ++i)
            {
                const float cycle = std::fmod(notePhase + static_cast<float>(i) * (1.0f / static_cast<float>(noteCnt)), 1.0f);
                const float side = (i % 2 == 0) ? -1.0f : 1.0f;
                const float nx = cx + side * (16.0f + static_cast<float>(i / 2) * 15.0f + std::sin(cycle * 6.283f + static_cast<float>(i)) * 5.0f);
                const float ny = (hy - 6.0f) - cycle * 38.0f;
                const juce::Colour nc = (harmActive && (i % 3 == 2)) ? kPlum : ((i % 2 == 0) ? kWarmGold : kSageTeal);
                g.setColour(nc.withAlpha(nA * (1.0f - cycle)));
                g.fillEllipse(nx - 2.3f, ny - 1.7f, 4.6f, 3.4f);
                g.drawLine(nx + 2.0f, ny, nx + 2.0f, ny - 9.0f, 1.2f);
                g.drawLine(nx + 2.0f, ny - 9.0f, nx + 6.0f, ny - 7.0f, 1.2f);
            }
        }

        // Caption
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::italic)));
        g.setColour(harmActive ? kPlum.darker(0.15f) : kGraphiteMid);
        const juce::String mood = isBypassed           ? "resting (bypassed)..."
                                : (activity > 0.35f)   ? (harmActive ? "harmonic chord bloom!" : (fourVoices ? "4-voice choir bloom!" : "2-voice tight double!"))
                                : (confSmooth > 0.22f) ? (harmActive ? "building chord..." : "harmonizing f0...")
                                                       : "waiting for melody...";
        g.drawText(mood, static_cast<int>(b.getX() + 6), static_cast<int>(b.getBottom() - 19),
                   static_cast<int>(b.getWidth() - 12), 14, juce::Justification::centred);
    }

private:
    float activity   = 0.0f;
    float confSmooth = 0.0f;
    float widthSm    = 1.15f;
    float mixSm      = 0.45f;
    float harmSm     = 0.0f;
    float driftSm    = 0.45f;
    float singPhase  = 0.0f;
    float notePhase  = 0.0f;
    bool  fourVoices = true;
    bool  harmActive = false;
    bool  isBypassed = false;
};

/**
 * Sketchbook Real-Time SMS Choir Spectrum & Linear-Phase Air Plot!
 */
class ChoirSpectrumView : public juce::Component
{
public:
    explicit ChoirSpectrumView(ChoirFairyAudioProcessor& proc)
        : processorRef(proc),
          fft(ChoirFairyAudioProcessor::kFftOrder)
    {
        constexpr int N = ChoirFairyAudioProcessor::kFftSize;
        for (int i = 0; i < N; ++i)
            hannWin[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(6.2831853f * static_cast<float>(i) / static_cast<float>(N - 1)));

        smoothInDb.fill(-96.0f);
        smoothOutDb.fill(-96.0f);
    }

    void updateFrame(int lowCutSlopeIdx, int phaseModeIdx, int numHarmonics, float airBlendPct,
                     float harmMixPct = 0.0f, bool harmSoloIn = false)
    {
        slopeIndex  = lowCutSlopeIdx;
        phaseMode   = phaseModeIdx;
        activeHarms = numHarmonics;
        airBlend    = airBlendPct * 0.01f;
        harmMix     = harmSoloIn ? 1.0f : (harmMixPct * 0.01f);

        trackedF0  = processorRef.getTrackedF0();
        confidence = processorRef.getConfidence();
        lowCutHz   = processorRef.getLowCutCutoffHz();
        xoverHz    = processorRef.getXoverHz();
        sampleRate = static_cast<float>(processorRef.getCurrentSampleRate());
        latencyMs  = 1000.0f * static_cast<float>(processorRef.getEngineLatencySamples()) / std::max(sampleRate, 8000.0f);

        for (int k = 0; k < ChoirFairyAudioProcessor::kMaxHarmonics; ++k)
            harmAmps[static_cast<size_t>(k)] = processorRef.getHarmonicAmp(k);

        for (int s = 0; s < ChoirFairyAudioProcessor::kHarmSlots; ++s)
        {
            const size_t su = static_cast<size_t>(s);
            harmSlotFreq[su]   = processorRef.getHarmSlotFreqHz(s);
            harmSlotActive[su] = processorRef.isHarmSlotActive(s);
        }

        computeSpectrum(processorRef.getInputScope(), smoothInDb);
        computeSpectrum(processorRef.getOutputScope(), smoothOutDb);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        using namespace sylredhel::sketch;
        auto b = getLocalBounds().toFloat();

        g.setColour(kPlotBg);
        g.fillRoundedRectangle(b, 6.0f);
        drawSketchBox(g, b.reduced(0.6f), 6.0f, kGraphiteMid);

        auto plot = b.reduced(12.0f, 10.0f);
        plot.removeFromTop(21.0f);
        plot.removeFromBottom(16.0f);

        const float fMin = 20.0f;
        const float fMax = 16000.0f;
        const float logMin = std::log(fMin);
        const float logMax = std::log(fMax);

        auto freqToX = [&](float f) -> float
        {
            const float norm = (std::log(juce::jlimit(fMin, fMax, f)) - logMin) / (logMax - logMin);
            return plot.getX() + norm * plot.getWidth();
        };

        auto dbToY = [&](float db) -> float
        {
            const float norm = juce::jlimit(0.0f, 1.0f, (db - (-84.0f)) / 84.0f);
            return plot.getBottom() - norm * plot.getHeight();
        };

        // 1. Sketchbook Graph-Paper Grid
        static constexpr float gridFreqs[] = { 30, 50, 80, 100, 200, 300, 500, 1000, 2000, 4000, 8000, 12000 };
        g.setFont(juce::Font(juce::FontOptions(8.4f, juce::Font::plain)));
        for (float gf : gridFreqs)
        {
            const float gx = freqToX(gf);
            g.setColour(kGridLine);
            g.drawVerticalLine(static_cast<int>(gx), plot.getY(), plot.getBottom());

            g.setColour(kGraphiteLt);
            const juce::String lbl = (gf >= 1000.0f) ? (juce::String(static_cast<int>(gf / 1000.0f)) + "k")
                                                     : juce::String(static_cast<int>(gf));
            g.drawText(lbl, static_cast<int>(gx - 15), static_cast<int>(plot.getBottom() + 2), 30, 13,
                       juce::Justification::centred);
        }

        for (float db = -72.0f; db <= -12.0f; db += 12.0f)
        {
            const float gy = dbToY(db);
            g.setColour(kGridLine.withAlpha(0.85f));
            g.drawHorizontalLine(static_cast<int>(gy), plot.getX(), plot.getRight());
        }

        g.saveState();
        g.reduceClipRegion(plot.toNearestInt());

        // 2. Shade High-Band Stereo Air Region above X-Over
        if (xoverHz >= fMin && xoverHz < fMax && airBlend > 0.01f)
        {
            const float xx = freqToX(xoverHz);
            g.setColour(kSlateBlue.withAlpha(0.085f * std::min(airBlend, 1.0f)));
            g.fillRect(xx, plot.getY(), plot.getRight() - xx, plot.getHeight());
        }

        // 3. Dual-Trace Spectra (Input graphite + Output Warm Gold Ochre)
        auto buildSpecPath = [&](const std::array<float, kBins>& dbArr, bool closeFill) -> juce::Path
        {
            juce::Path path;
            const int numPts = 240;
            for (int i = 0; i <= numPts; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(numPts);
                const float f = std::exp(logMin + t * (logMax - logMin));
                const float binF = juce::jlimit(1.0f, static_cast<float>(kBins - 2),
                                                f * static_cast<float>(ChoirFairyAudioProcessor::kFftSize) / std::max(sampleRate, 8000.0f));
                const int b0 = static_cast<int>(binF);
                const float frac = juce::jlimit(0.0f, 1.0f, binF - static_cast<float>(b0));
                const float db = dbArr[static_cast<size_t>(b0)] * (1.0f - frac)
                               + dbArr[static_cast<size_t>(b0 + 1)] * frac;

                const float px = plot.getX() + t * plot.getWidth();
                const float py = dbToY(db);
                if (i == 0) path.startNewSubPath(px, py);
                else        path.lineTo(px, py);
            }
            if (closeFill)
            {
                path.lineTo(plot.getRight(), plot.getBottom());
                path.lineTo(plot.getX(), plot.getBottom());
                path.closeSubPath();
            }
            return path;
        };

        auto inFill = buildSpecPath(smoothInDb, true);
        g.setColour(kGraphiteMid.withAlpha(0.08f));
        g.fillPath(inFill);
        auto inStroke = buildSpecPath(smoothInDb, false);
        g.setColour(kGraphiteMid.withAlpha(0.45f));
        g.strokePath(inStroke, juce::PathStrokeType(1.1f));

        auto outFill = buildSpecPath(smoothOutDb, true);
        g.setColour(kWarmGold.withAlpha(0.15f));
        g.fillPath(outFill);
        auto outStroke = buildSpecPath(smoothOutDb, false);
        g.setColour(kWarmGold);
        g.strokePath(outStroke, juce::PathStrokeType(1.75f));

        // 4. Live 20-Harmonic SMS Tracked Pillars
        if (confidence > 0.10f)
        {
            g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
            float lastLblRight = -1e6f;
            for (int k = 0; k < activeHarms; ++k)
            {
                const float hkFreq = trackedF0 * static_cast<float>(k + 1);
                if (hkFreq < fMin || hkFreq > fMax)
                    continue;

                const float hx = freqToX(hkFreq);
                const float ampDb = 20.0f * std::log10(std::max(harmAmps[static_cast<size_t>(k)], 1e-5f));
                const float hy = dbToY(ampDb);

                const juce::Colour pCol = (k == 0)
                    ? kWarmGold.darker(0.10f)
                    : kWarmGold.interpolatedWith(kSageTeal, static_cast<float>(k) / 19.0f);

                const float barW = (k < 4) ? 3.2f : 2.0f;
                g.setColour(pCol.withAlpha(0.76f * confidence));
                g.fillRect(hx - barW * 0.5f, hy, barW, std::max(0.0f, plot.getBottom() - hy));

                if ((k == 0 || k == 1 || k == 2 || k == 4 || k == 9 || k == 14 || k == activeHarms - 1)
                    && (hx - 11.0f >= lastLblRight))
                {
                    g.setColour(pCol.darker(0.15f).withAlpha(0.94f * confidence));
                    g.drawText("H" + juce::String(k + 1),
                               static_cast<int>(hx - 12), static_cast<int>(plot.getY() + 1), 24, 11,
                               juce::Justification::centred);
                    lastLblRight = hx + 11.0f;
                }
            }

            // 4b. Reconstructed Harmony Voice Fundamentals & Upper Partials (Plum)
            if (harmMix > 0.01f)
            {
                const float hAlpha = std::min(0.92f, (0.35f + 0.65f * harmMix) * confidence);
                for (int s = 0; s < ChoirFairyAudioProcessor::kHarmSlots; ++s)
                {
                    const size_t su = static_cast<size_t>(s);
                    if (!harmSlotActive[su] || harmSlotFreq[su] < fMin || harmSlotFreq[su] > fMax)
                        continue;

                    const float fBase = harmSlotFreq[su];
                    const float fx = freqToX(fBase);
                    g.setColour(kPlum.withAlpha(hAlpha * 0.80f));
                    const float dashes[2] = { 3.0f, 2.5f };
                    g.drawDashedLine(juce::Line<float>(fx, plot.getY() + 14.0f, fx, plot.getBottom()),
                                     dashes, 2, 1.35f);
                    g.fillEllipse(fx - 3.2f, plot.getY() + 12.0f, 6.4f, 6.4f);

                    g.setFont(juce::Font(juce::FontOptions(8.2f, juce::Font::bold)));
                    g.setColour(kPlum.darker(0.15f).withAlpha(hAlpha));
                    g.drawText(freqToNoteName(fBase),
                               static_cast<int>(fx - 14), static_cast<int>(plot.getY() + 20), 28, 11,
                               juce::Justification::centred);
                }
            }
        }

        // 5. Dynamic Linear-Phase Air Crossover Boundary
        if (xoverHz >= fMin && xoverHz <= fMax)
        {
            const float xx = freqToX(xoverHz);
            g.setColour(kSlateBlue.withAlpha(0.72f));
            const float dashes[2] = { 4.0f, 3.5f };
            g.drawDashedLine(juce::Line<float>(xx, plot.getY() + 13.0f, xx, plot.getBottom()),
                             dashes, 2, 1.15f);
            g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
            const bool flipLeft = (xx + 56.0f > plot.getRight());
            g.drawText("LIN AIR >",
                       static_cast<int>(flipLeft ? (xx - 55.0f) : (xx + 3.0f)),
                       static_cast<int>(plot.getY() + 14), 52, 11,
                       flipLeft ? juce::Justification::centredRight : juce::Justification::centredLeft);
        }

        // 6. Live Surgical Pitch-Tracking Low-Cut Curve
        if (slopeIndex > 0)
        {
            const bool isBrick = (slopeIndex == 7 && phaseMode == 0);
            static constexpr int orders[6] = { 2, 4, 6, 8, 12, 16 };
            const int order = orders[juce::jlimit(0, 5, slopeIndex - 1)];

            juce::Path lcCurve;
            const int pts = 220;
            for (int i = 0; i <= pts; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(pts);
                const float f = std::exp(logMin + t * (logMax - logMin));
                float db = 0.0f;

                if (isBrick)
                {
                    const float trans = std::max(18.0f, lowCutHz * 0.06f);
                    const float u = juce::jlimit(0.0f, 1.0f, (f - (lowCutHz - trans)) / (2.0f * trans));
                    const float mag = 0.5f - 0.5f * std::cos(3.14159265f * u);
                    db = 20.0f * std::log10(std::max(mag, 1e-4f));
                }
                else
                {
                    const float ratio = lowCutHz / std::max(f, 1.0f);
                    const float logRatio = std::log10(std::max(ratio, 1e-4f));
                    db = (ratio <= 1.0f)
                        ? (-10.0f * std::log10(1.0f + std::pow(ratio, static_cast<float>(2 * order))))
                        : (-10.0f * std::log10(1.0f + std::pow(10.0f, std::min(12.0f, static_cast<float>(2 * order) * logRatio))));
                }

                const float py = dbToY(-6.0f + db);
                const float px = plot.getX() + t * plot.getWidth();
                if (i == 0) lcCurve.startNewSubPath(px, py);
                else        lcCurve.lineTo(px, py);
            }
            g.setColour(kTerracotta);
            g.strokePath(lcCurve, juce::PathStrokeType(2.1f));

            const float cx = freqToX(lowCutHz);
            const float cy = dbToY(isBrick ? -12.0f : -9.0f);
            g.setColour(kTerracotta);
            g.fillEllipse(cx - 3.8f, cy - 3.8f, 7.6f, 7.6f);
        }

        g.restoreState();

        // 7. Top Live Telemetry Header Strip
        const auto top = juce::Rectangle<float>(b.getX() + 12.0f, b.getY() + 6.0f, b.getWidth() - 24.0f, 18.0f);
        const bool locked = (confidence > 0.25f);

        g.setColour(locked ? kSageTeal : kGraphiteLt.withAlpha(0.55f));
        g.fillEllipse(top.getX(), top.getCentreY() - 3.8f, 7.6f, 7.6f);

        g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.setColour(locked ? kGraphite : kGraphiteLt);
        const juce::String noteStr = locked
            ? ("f0: " + freqToNoteName(trackedF0) + " (" + juce::String(trackedF0, 1) + " Hz)")
            : "f0: UNVOICED / IDLE";
        g.drawText(noteStr, static_cast<int>(top.getX() + 12), static_cast<int>(top.getY()),
                   168, 18, juce::Justification::centredLeft);

        static constexpr const char* slopeNames[8] = { "OFF", "12dB", "24dB", "36dB", "48dB", "72dB", "96dB", "BRICK" };
        const juce::String phStr = (phaseMode == 0) ? "LIN" : "MIN";
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.setColour(kTerracotta);
        g.drawText("LC " + juce::String(lowCutHz, 0) + "Hz (" + slopeNames[juce::jlimit(0, 7, slopeIndex)] + " " + phStr + ")",
                   static_cast<int>(top.getX() + 184), static_cast<int>(top.getY()),
                   172, 18, juce::Justification::centredLeft);

        g.setColour(kWarmGold.darker(0.12f));
        juce::String harmHud;
        if (locked && harmMix > 0.01f)
        {
            for (int s = 0; s < ChoirFairyAudioProcessor::kHarmSlots; ++s)
            {
                const size_t su = static_cast<size_t>(s);
                if (harmSlotActive[su] && harmSlotFreq[su] >= 20.0f)
                {
                    if (harmHud.isNotEmpty()) harmHud += "+";
                    harmHud += freqToNoteName(harmSlotFreq[su]);
                }
            }
        }
        if (harmHud.isNotEmpty())
        {
            g.setColour(kPlum);
            g.drawText("HARM: " + harmHud,
                       static_cast<int>(top.getX() + 360), static_cast<int>(top.getY()),
                       210, 18, juce::Justification::centredLeft);
        }
        else
        {
            g.drawText("H1-H" + juce::String(activeHarms) + " | AIR >" + juce::String(xoverHz, 0) + "Hz",
                       static_cast<int>(top.getX() + 362), static_cast<int>(top.getY()),
                       165, 18, juce::Justification::centredLeft);
        }

        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(kSlateBlue);
        g.drawText("PDC " + juce::String(latencyMs, 1) + "ms",
                   static_cast<int>(top.getRight() - 150), static_cast<int>(top.getY()),
                   84, 18, juce::Justification::centredRight);

        g.setColour(kGraphiteMid);
        g.drawText("IN", static_cast<int>(top.getRight() - 62), static_cast<int>(top.getY()),
                   26, 18, juce::Justification::centredRight);
        g.setColour(kWarmGold);
        g.drawText("OUT", static_cast<int>(top.getRight() - 32), static_cast<int>(top.getY()),
                   32, 18, juce::Justification::centredRight);
    }

private:
    static constexpr int kBins = ChoirFairyAudioProcessor::kFftSize / 2;

    void computeSpectrum(const LockFreeAudioScope<ChoirFairyAudioProcessor::kScopeCapacity>& scope,
                         std::array<float, kBins>& targetDb)
    {
        constexpr int N = ChoirFairyAudioProcessor::kFftSize;
        fftWork.fill(0.0f);
        scope.copyLatest(fftWork.data(), N);

        for (int i = 0; i < N; ++i)
            fftWork[static_cast<size_t>(i)] *= hannWin[static_cast<size_t>(i)];

        fft.performFrequencyOnlyForwardTransform(fftWork.data());

        const float norm = 4.0f / static_cast<float>(N);
        for (int b = 0; b < kBins; ++b)
        {
            const float mag = fftWork[static_cast<size_t>(b)] * norm;
            const float db  = juce::jlimit(-96.0f, 0.0f, 20.0f * std::log10(std::max(mag, 1e-5f)));
            const float cur = targetDb[static_cast<size_t>(b)];
            const float alpha = (db > cur) ? 0.55f : 0.22f;
            targetDb[static_cast<size_t>(b)] = cur + alpha * (db - cur);
        }
    }

    static juce::String freqToNoteName(float hz)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (hz < 16.0f) return "---";
        const int midi = static_cast<int>(std::round(69.0 + 12.0 * std::log2(hz / 440.0)));
        const int note = ((midi % 12) + 12) % 12;
        const int oct  = (midi / 12) - 1;
        return juce::String(names[note]) + juce::String(oct);
    }

    ChoirFairyAudioProcessor& processorRef;
    juce::dsp::FFT fft;
    std::array<float, ChoirFairyAudioProcessor::kFftSize> hannWin {};
    std::array<float, ChoirFairyAudioProcessor::kFftSize * 2> fftWork {};
    std::array<float, kBins> smoothInDb {};
    std::array<float, kBins> smoothOutDb {};

    float sampleRate  = 48000.0f;
    float latencyMs   = 96.0f;
    float trackedF0   = 180.0f;
    float confidence  = 0.0f;
    float lowCutHz    = 60.0f;
    float xoverHz     = 3600.0f;
    int   slopeIndex  = 4;
    int   phaseMode   = 0;
    int   activeHarms = 20;
    float airBlend    = 0.85f;
    float harmMix     = 0.0f;
    std::array<float, ChoirFairyAudioProcessor::kMaxHarmonics> harmAmps {};
    std::array<float, ChoirFairyAudioProcessor::kHarmSlots>    harmSlotFreq {};
    std::array<bool,  ChoirFairyAudioProcessor::kHarmSlots>    harmSlotActive {};
};
