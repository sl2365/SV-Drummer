#include "PluginEditor.h"

#include <BinaryData.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

void SVDrummerFineWheelSlider::setWheelStep (double newStep) noexcept
{
    wheelStep = juce::jmax (0.0, newStep);
}

void SVDrummerFineWheelSlider::mouseWheelMove (
    const juce::MouseEvent& event,
    const juce::MouseWheelDetails& wheel)
{
    double movement = std::abs (wheel.deltaX) > std::abs (wheel.deltaY)
                        ? -static_cast<double> (wheel.deltaX)
                        : static_cast<double> (wheel.deltaY);

    if (wheel.isReversed)
        movement = -movement;

    if (! isEnabled() || movement == 0.0)
    {
        juce::Slider::mouseWheelMove (event, wheel);
        return;
    }

    if (event.mods.isShiftDown())
    {
        const auto range = getNormalisableRange();
        double fineStep = getInterval();

        if (fineStep <= 0.0)
            fineStep = wheelStep > 0.0
                         ? wheelStep * 0.1
                         : (getMaximum() - getMinimum()) * 0.001;

        if (fineStep <= 0.0)
            return;

        const double currentValue = getValue();
        const double direction = movement > 0.0 ? 1.0 : -1.0;
        double newValue = currentValue;

        // Custom ranges can quantise values without publishing an interval.
        // Increase the candidate only until it reaches the next legal value.
        for (int attempt = 0; attempt < 12; ++attempt)
        {
            newValue = range.snapToLegalValue (
                juce::jlimit (getMinimum(), getMaximum(),
                              currentValue + direction * fineStep));

            if (newValue != currentValue)
                break;

            fineStep *= 2.0;
        }

        if (newValue != currentValue)
            setValue (newValue, juce::sendNotificationSync);

        return;
    }

    if (wheelStep > 0.0)
    {
        setValue (getValue() + (movement > 0.0 ? wheelStep : -wheelStep),
                  juce::sendNotificationSync);
        return;
    }

    juce::Slider::mouseWheelMove (event, wheel);
}

namespace
{
const juce::Colour backgroundColour (0xff111316);
const juce::Colour panelColour (0xff191c20);
const juce::Colour raisedPanelColour (0xff20242a);
const juce::Colour lineColour (0xff343940);
const juce::Colour textColour (0xffe8ebef);
const juce::Colour mutedTextColour (0xff8d949e);
const juce::Colour trimMarkerColour (0xffef5a5a);
const juce::Colour loopMarkerColour (0xff23838a);
const juce::Colour snapMarkerColour (0xff3f965b);
const juce::Colour knobLabelColour (mutedTextColour);
const juce::Colour knobValueColour (mutedTextColour.brighter (0.18f));
const juce::Colour sectionHeadingColour (
    knobLabelColour.brighter (0.18f));
const juce::Colour curveKnobColour (0xff56ddea);
const juce::Colour ampKnobColour (0xff526fcf);
const juce::Colour modulationKnobColour (0xff6b91d8);
const juce::Colour saturationKnobColour (0xffc8aa45);
const juce::Colour filterKnobColour (0xffc75a56);
const juce::Colour compressorKnobColour (0xff52a168);
const juce::Colour delayKnobColour (0xff9b9b4f);
const juce::Colour reverbKnobColour (0xffa678c4);
constexpr float knobLabelFontSize = 10.5f;
constexpr float knobValueFontSize = 12.5f;
constexpr int baseEditorWidth = 1280;
constexpr int baseEditorHeight = 862;
constexpr int browserPanelWidth = 288;
constexpr int browserPanelGap = 10;
constexpr int collapsedBrowserStripWidth = 38;
constexpr int collapsedEditorWidth = baseEditorWidth
                                   - browserPanelWidth
                                   - browserPanelGap
                                   + collapsedBrowserStripWidth;

int getEditorDesignWidth (bool browserIsVisible) noexcept
{
    return browserIsVisible ? baseEditorWidth : collapsedEditorWidth;
}

template <typename ValueType>
ValueType filterResonanceFromProportion (ValueType proportion) noexcept
{
    const auto position = juce::jlimit (
        static_cast<ValueType> (0), static_cast<ValueType> (1), proportion);
    return position * position
         - static_cast<ValueType> (2) * position
             * (position - static_cast<ValueType> (0.5))
             * (position - static_cast<ValueType> (0.75))
             * (position - static_cast<ValueType> (1));
}

template <typename ValueType>
ValueType filterResonanceToProportion (ValueType resonance) noexcept
{
    const auto target = juce::jlimit (
        static_cast<ValueType> (0), static_cast<ValueType> (1), resonance);
    ValueType lower = static_cast<ValueType> (0);
    ValueType upper = static_cast<ValueType> (1);

    for (int iteration = 0; iteration < 24; ++iteration)
    {
        const auto middle = (lower + upper) * static_cast<ValueType> (0.5);

        if (filterResonanceFromProportion (middle) < target)
            lower = middle;
        else
            upper = middle;
    }

    return (lower + upper) * static_cast<ValueType> (0.5);
}

template <typename ValueType>
juce::NormalisableRange<ValueType> makeFilterResonanceRange()
{
    return {
        static_cast<ValueType> (0), static_cast<ValueType> (1),
        [] (ValueType start, ValueType end, ValueType proportion)
        {
            return start + (end - start)
                         * filterResonanceFromProportion (proportion);
        },
        [] (ValueType start, ValueType end, ValueType value)
        {
            if (end <= start)
                return static_cast<ValueType> (0);

            return filterResonanceToProportion (
                (value - start) / (end - start));
        },
        [] (ValueType start, ValueType end, ValueType value)
        {
            constexpr auto interval = static_cast<ValueType> (0.01);
            const auto snapped = start + std::round ((value - start) / interval)
                                               * interval;
            return juce::jlimit (start, end, snapped);
        }
    };
}

template <typename ValueType>
juce::NormalisableRange<ValueType> makeAmpDecayRange()
{
    static constexpr auto decayCurve =
        static_cast<ValueType> (4.394449154672439);
    static constexpr auto decayDenominator = static_cast<ValueType> (80);

    return {
        static_cast<ValueType> (0), static_cast<ValueType> (5000),
        [] (ValueType start, ValueType end, ValueType proportion)
        {
            const auto position = juce::jlimit (
                static_cast<ValueType> (0), static_cast<ValueType> (1),
                proportion);
            const auto shaped = static_cast<ValueType> (
                std::expm1 (decayCurve * position)) / decayDenominator;
            return start + (end - start) * shaped;
        },
        [] (ValueType start, ValueType end, ValueType value)
        {
            if (end <= start)
                return static_cast<ValueType> (0);

            const auto normalised = juce::jlimit (
                static_cast<ValueType> (0), static_cast<ValueType> (1),
                (value - start) / (end - start));
            return static_cast<ValueType> (
                std::log1p (decayDenominator * normalised)) / decayCurve;
        },
        [] (ValueType start, ValueType end, ValueType value)
        {
            return juce::jlimit (start, end, value);
        }
    };
}

juce::Font makeKnobLabelFont()
{
    return juce::Font (juce::FontOptions (
        knobLabelFontSize, juce::Font::bold));
}

juce::Font makeKnobValueFont()
{
    return juce::Font (juce::FontOptions (
        knobValueFontSize, juce::Font::bold));
}

juce::String formatCompactMilliseconds (double value)
{
    if (value >= 1000.0)
        return juce::String (value / 1000.0, 2) + " s";

    return juce::String (juce::roundToInt (value)) + " ms";
}

void drawPatternIcon (juce::Graphics& g,
                      const juce::Rectangle<float>& bounds)
{
    static constexpr bool steps[4][5]
    {
        { true,  false, true,  false, true  },
        { true,  true,  false, true,  false },
        { false, true,  true,  false, true  },
        { true,  false, true,  true,  false }
    };

    constexpr int numberOfRows = 4;
    constexpr int numberOfColumns = 5;
    const float columnWidth = bounds.getWidth()
                            / static_cast<float> (numberOfColumns);
    const float dashWidth = columnWidth * 0.82f;
    const float dashHeight = juce::jlimit (
        1.8f, 2.5f, bounds.getHeight() * 0.14f);
    const float rowGap = (bounds.getHeight()
                        - dashHeight * static_cast<float> (numberOfRows))
                       / static_cast<float> (numberOfRows - 1);

    for (int row = 0; row < numberOfRows; ++row)
    {
        const float y = bounds.getY()
                      + static_cast<float> (row) * (dashHeight + rowGap);

        for (int column = 0; column < numberOfColumns; ++column)
        {
            if (! steps[row][column])
                continue;

            const float x = bounds.getX()
                          + static_cast<float> (column) * columnWidth
                          + (columnWidth - dashWidth) * 0.5f;
            g.fillRoundedRectangle (x, y, dashWidth, dashHeight,
                                    dashHeight * 0.42f);
        }
    }
}

float shapeAttackPhase (float phase, float curve) noexcept
{
    const float linear = juce::jlimit (0.0f, 1.0f, phase);
    const float amount = juce::jlimit (-1.0f, 1.0f, curve);

    if (amount < 0.0f)
    {
        const float exponent = std::pow (8.0f, -amount);
        return 1.0f - std::pow (1.0f - linear, exponent);
    }

    return std::pow (linear, std::pow (8.0f, amount));
}

float shapeDecayLevel (float linearLevel,
                       float sustainLevel,
                       float curve) noexcept
{
    const float sustain = juce::jlimit (0.0f, 1.0f, sustainLevel);

    if (sustain >= 0.999999f)
        return 1.0f;

    const float remaining = juce::jlimit (
        0.0f, 1.0f, (linearLevel - sustain) / (1.0f - sustain));
    return sustain + (1.0f - sustain)
                       * shapeAttackPhase (remaining, curve);
}

juce::Colour getPadColour (int index)
{
    static const std::array<juce::Colour, 16> colours
    {
        juce::Colour (0xffdf5b57), juce::Colour (0xffd77c75),
        juce::Colour (0xffdf874b), juce::Colour (0xffc5a24f),
        juce::Colour (0xffcf6389), juce::Colour (0xffad5b8c),
        juce::Colour (0xff8348a7), juce::Colour (0xff7163b6),
        juce::Colour (0xff526fc2), juce::Colour (0xff438dcc),
        juce::Colour (0xff3ca7b6), juce::Colour (0xff45a58b),
        juce::Colour (0xff59a965), juce::Colour (0xff84ad50),
        juce::Colour (0xffb5a943), juce::Colour (0xffcc7850)
    };

    return colours[static_cast<std::size_t> (juce::jlimit (0, 15, index))];
}

juce::String midiNoteDescription (int note)
{
    return juce::String (note) + "  "
         + juce::MidiMessage::getMidiNoteName (note, true, true, 4);
}

bool isSupportedPath (const juce::String& path)
{
    const juce::File file (path);
    return SVDrummerAudioProcessor::isSupportedAudioFile (file)
        || SVDrummerAudioProcessor::isSupportedKitFile (file)
        || SVDrummerAudioProcessor::isSupportedProjectFile (file);
}

}

class SVDrummerLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit SVDrummerLookAndFeel (bool useCompactPopup = false)
        : compactPopupStyle (useCompactPopup)
    {
        setColour (juce::Label::textColourId, textColour);
        setColour (juce::Label::textWhenEditingColourId, textColour);
        setColour (juce::Slider::textBoxTextColourId, textColour);
        setColour (juce::Slider::textBoxBackgroundColourId, panelColour);
        setColour (juce::Slider::textBoxOutlineColourId, lineColour);
        setColour (juce::PopupMenu::backgroundColourId, raisedPanelColour);
        setColour (juce::PopupMenu::textColourId, textColour);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff405064));
        setColour (juce::ScrollBar::backgroundColourId, panelColour);
        setColour (juce::ScrollBar::trackColourId, raisedPanelColour.darker (0.28f));
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff3c9fc1));
    }

    juce::Font getPopupMenuFont() override
    {
        auto font = juce::LookAndFeel_V4::getPopupMenuFont();

        if (compactPopupStyle)
            font.setHeight (juce::jmax (9.0f, font.getHeight() - 1.5f));

        return font;
    }

    void drawPopupMenuItem (juce::Graphics& g,
                            const juce::Rectangle<int>& area,
                            bool isSeparator,
                            bool isActive,
                            bool isHighlighted,
                            bool isTicked,
                            bool hasSubMenu,
                            const juce::String& itemText,
                            const juce::String& shortcutKeyText,
                            const juce::Drawable* icon,
                            const juce::Colour* itemTextColour) override
    {
        if (! compactPopupStyle)
        {
            juce::LookAndFeel_V4::drawPopupMenuItem (
                g, area, isSeparator, isActive, isHighlighted, isTicked,
                hasSubMenu, itemText, shortcutKeyText, icon,
                itemTextColour);
            return;
        }

        const auto zoomItemTextColour = knobValueColour;
        juce::LookAndFeel_V4::drawPopupMenuItem (
            g, area.withTrimmedLeft (3).withTrimmedRight (3),
            isSeparator, isActive, isHighlighted, isTicked,
            hasSubMenu, itemText, shortcutKeyText, icon,
            &zoomItemTextColour);
    }

    void drawPopupMenuBackground (juce::Graphics& g,
                                  int width,
                                  int height) override
    {
        if (! compactPopupStyle)
        {
            juce::LookAndFeel_V4::drawPopupMenuBackground (
                g, width, height);
            return;
        }

        g.fillAll (juce::Colour (0xff14181d));
        g.setColour (juce::Colour (0xff5fa3d1));
        g.drawRect (0, 0, width, height, 2);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* label = juce::LookAndFeel_V4::createSliderTextBox (slider);
        label->setFont (makeKnobValueFont());
        return label;
    }

    void drawLinearSlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPos,
                           float minSliderPos,
                           float maxSliderPos,
                           juce::Slider::SliderStyle style,
                           juce::Slider& slider) override
    {
        const bool usesMixerTrack = style == juce::Slider::LinearVertical
            && static_cast<bool> (slider.getProperties().getWithDefault (
                "svMixerThinTrack", false));
        const bool usesMasterVolumeTrack =
            style == juce::Slider::LinearHorizontal
            && static_cast<bool> (slider.getProperties().getWithDefault (
                "svMasterVolumeTrack", false));

        if (usesMasterVolumeTrack)
        {
            constexpr float trackWidth = 4.0f;
            const auto startPoint = juce::Point<float> (
                static_cast<float> (x),
                static_cast<float> (y) + static_cast<float> (height) * 0.5f);
            const auto endPoint = juce::Point<float> (
                static_cast<float> (x + width), startPoint.y);

            juce::Path backgroundTrack;
            backgroundTrack.startNewSubPath (startPoint);
            backgroundTrack.lineTo (endPoint);
            g.setColour (slider.findColour (
                juce::Slider::backgroundColourId));
            g.strokePath (backgroundTrack,
                          { trackWidth,
                            juce::PathStrokeType::curved,
                            juce::PathStrokeType::rounded });

            const auto thumbPoint = juce::Point<float> (
                sliderPos, startPoint.y);
            juce::Path valueTrack;
            valueTrack.startNewSubPath (startPoint);
            valueTrack.lineTo (thumbPoint);
            g.setColour (slider.findColour (juce::Slider::trackColourId));
            g.strokePath (valueTrack,
                          { trackWidth,
                            juce::PathStrokeType::curved,
                            juce::PathStrokeType::rounded });

            const auto thumbWidth = static_cast<float> (
                getSliderThumbRadius (slider));
            g.setColour (slider.findColour (juce::Slider::thumbColourId));
            g.fillEllipse (juce::Rectangle<float> (thumbWidth, thumbWidth)
                               .withCentre (thumbPoint));
            return;
        }

        if (! usesMixerTrack)
        {
            juce::LookAndFeel_V4::drawLinearSlider (
                g, x, y, width, height, sliderPos,
                minSliderPos, maxSliderPos, style, slider);
            return;
        }

        constexpr float trackWidth = 4.0f;

        if (! static_cast<bool> (slider.getProperties().getWithDefault (
                "svMixerBipolar", false)))
        {
            const auto startPoint = juce::Point<float> (
                static_cast<float> (x) + static_cast<float> (width) * 0.5f,
                static_cast<float> (y + height));
            const auto endPoint = juce::Point<float> (
                startPoint.x, static_cast<float> (y));

            juce::Path backgroundTrack;
            backgroundTrack.startNewSubPath (startPoint);
            backgroundTrack.lineTo (endPoint);
            g.setColour (slider.findColour (
                juce::Slider::backgroundColourId));
            g.strokePath (backgroundTrack,
                          { trackWidth,
                            juce::PathStrokeType::curved,
                            juce::PathStrokeType::rounded });

            const auto thumbPoint = juce::Point<float> (
                startPoint.x, sliderPos);
            juce::Path valueTrack;
            valueTrack.startNewSubPath (startPoint);
            valueTrack.lineTo (thumbPoint);
            g.setColour (slider.findColour (juce::Slider::trackColourId));
            g.strokePath (valueTrack,
                          { trackWidth,
                            juce::PathStrokeType::curved,
                            juce::PathStrokeType::rounded });

            const auto thumbWidth = static_cast<float> (
                getSliderThumbRadius (slider));
            g.setColour (slider.findColour (juce::Slider::thumbColourId));
            g.fillEllipse (juce::Rectangle<float> (thumbWidth, thumbWidth)
                               .withCentre (thumbPoint));
            return;
        }

        const float trackX = static_cast<float> (x)
                           + (static_cast<float> (width) - trackWidth) * 0.5f;
        const float trackTop = static_cast<float> (y) + 3.0f;
        const float trackBottom = static_cast<float> (y + height) - 3.0f;
        const auto track = juce::Rectangle<float> (
            trackX, trackTop, trackWidth, trackBottom - trackTop);

        g.setColour (slider.findColour (
            juce::Slider::backgroundColourId));
        g.fillRoundedRectangle (track, trackWidth * 0.5f);

        const float centrePosition = juce::jmap (
            static_cast<float> (slider.valueToProportionOfLength (0.0)),
            static_cast<float> (y + height), static_cast<float> (y));
        const float currentPosition = sliderPos;
        const float fillTop = juce::jmin (centrePosition, currentPosition);
        const float fillHeight = std::abs (currentPosition - centrePosition);

        if (fillHeight > 0.0f)
        {
            g.setColour (slider.findColour (juce::Slider::trackColourId));
            g.fillRoundedRectangle (
                track.withY (fillTop).withHeight (fillHeight),
                trackWidth * 0.5f);
        }

        auto thumbColour = slider.findColour (juce::Slider::thumbColourId);

        if (slider.isMouseOverOrDragging())
            thumbColour = thumbColour.brighter (0.12f);

        const float thumbWidth = juce::jmin (
            13.0f, static_cast<float> (width) - 2.0f);
        g.setColour (thumbColour);
        g.fillRoundedRectangle (
            static_cast<float> (x) + (static_cast<float> (width) - thumbWidth)
                                      * 0.5f,
            currentPosition - 2.5f, thumbWidth, 5.0f, 2.0f);
    }

    void drawButtonText (juce::Graphics& g,
                         juce::TextButton& button,
                         bool highlighted,
                         bool down) override
    {
        if (static_cast<bool> (button.getProperties().getWithDefault (
                "svNudgeArrow", false)))
        {
            auto colour = button.findColour (
                button.getToggleState()
                    ? juce::TextButton::textColourOnId
                    : juce::TextButton::textColourOffId);

            if (down)
                colour = colour.brighter (0.20f);
            else if (highlighted)
                colour = colour.brighter (0.10f);

            const auto centre = button.getLocalBounds().toFloat().getCentre();
            constexpr float halfWidth = 3.25f;
            constexpr float halfHeight = 4.25f;
            const bool pointsLeft = button.getButtonText() == "<";
            const float outerX = centre.x + (pointsLeft ? halfWidth
                                                        : -halfWidth);
            const float pointX = centre.x + (pointsLeft ? -halfWidth
                                                        : halfWidth);
            juce::Path arrow;
            arrow.startNewSubPath (outerX, centre.y - halfHeight);
            arrow.lineTo (pointX, centre.y);
            arrow.lineTo (outerX, centre.y + halfHeight);
            g.setColour (colour);
            g.strokePath (arrow,
                          juce::PathStrokeType (
                              1.6f, juce::PathStrokeType::curved,
                              juce::PathStrokeType::rounded));
            return;
        }

        if (! static_cast<bool> (button.getProperties().getWithDefault (
                "svMixerCompact", false)))
        {
            juce::LookAndFeel_V4::drawButtonText (
                g, button, highlighted, down);
            return;
        }

        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.setColour (button.findColour (
            button.getToggleState()
                ? juce::TextButton::textColourOnId
                : juce::TextButton::textColourOffId));
        g.drawText (button.getButtonText(), button.getLocalBounds(),
                    juce::Justification::centred, false);
    }

    void drawComboBox (juce::Graphics& g,
                       int width, int height,
                       bool isButtonDown,
                       int, int, int, int,
                       juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float> (
            0.5f, 0.5f, static_cast<float> (width - 1),
            static_cast<float> (height - 1));
        auto background = box.findColour (
            juce::ComboBox::backgroundColourId);

        if (isButtonDown)
            background = background.brighter (0.12f);

        g.setColour (background);
        g.fillRoundedRectangle (bounds, 2.5f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (bounds, 2.5f, 1.0f);

        const float arrowCentreX = static_cast<float> (width) - 8.0f;
        const float arrowCentreY = static_cast<float> (height) * 0.52f;
        juce::Path arrow;
        arrow.startNewSubPath (arrowCentreX - 3.0f,
                               arrowCentreY - 1.5f);
        arrow.lineTo (arrowCentreX, arrowCentreY + 1.5f);
        arrow.lineTo (arrowCentreX + 3.0f,
                      arrowCentreY - 1.5f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId));
        g.strokePath (arrow, juce::PathStrokeType (
            1.25f, juce::PathStrokeType::curved,
            juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box,
                               juce::Label& label) override
    {
        label.setBounds (3, 1,
                         juce::jmax (1, box.getWidth() - 17),
                         juce::jmax (1, box.getHeight() - 2));
        label.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        label.setMinimumHorizontalScale (0.72f);
    }

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& background,
                               bool highlighted,
                               bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto colour = background;
        const bool brightOutline = static_cast<bool> (
            button.getProperties().getWithDefault (
                juce::Identifier ("svDrummerBrightOutline"), false));
        const bool dynamicOutline = static_cast<bool> (
            button.getProperties().getWithDefault (
                juce::Identifier ("svDrummerDynamicOutline"), false));
        const float outlineBrightness = brightOutline
            ? (highlighted ? 0.42f : 0.22f)
            : (highlighted ? 0.22f : 0.0f);
        auto outlineColour = dynamicOutline
            ? button.findColour (juce::TextButton::buttonOnColourId)
            : lineColour.brighter (outlineBrightness);

        if (dynamicOutline)
        {
            if (down)
                outlineColour = outlineColour.brighter (0.24f);
            else if (highlighted)
                outlineColour = outlineColour.brighter (0.12f);
        }

        if (down)
            colour = colour.brighter (0.18f);
        else if (highlighted)
            colour = colour.brighter (0.09f);

        const bool connected = button.isConnectedOnLeft()
                            || button.isConnectedOnRight()
                            || button.isConnectedOnTop()
                            || button.isConnectedOnBottom();

        if (connected)
        {
            const bool curveTopLeft = ! button.isConnectedOnLeft()
                                       && ! button.isConnectedOnTop();
            const bool curveTopRight = ! button.isConnectedOnRight()
                                        && ! button.isConnectedOnTop();
            juce::Path shape;
            shape.addRoundedRectangle (
                bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                3.0f, 3.0f,
                curveTopLeft,
                curveTopRight,
                ! button.isConnectedOnLeft() && ! button.isConnectedOnBottom(),
                ! button.isConnectedOnRight() && ! button.isConnectedOnBottom());
            g.setColour (colour);
            g.fillPath (shape);
            g.setColour (outlineColour);

            if (button.getToggleState() && button.isConnectedOnBottom())
            {
                const float radius = 3.0f;
                juce::Path outline;
                outline.startNewSubPath (bounds.getX(), bounds.getBottom());

                if (curveTopLeft)
                {
                    outline.lineTo (bounds.getX(), bounds.getY() + radius);
                    outline.quadraticTo (bounds.getX(), bounds.getY(),
                                         bounds.getX() + radius, bounds.getY());
                }
                else
                {
                    outline.lineTo (bounds.getX(), bounds.getY());
                }

                if (curveTopRight)
                {
                    outline.lineTo (bounds.getRight() - radius, bounds.getY());
                    outline.quadraticTo (bounds.getRight(), bounds.getY(),
                                         bounds.getRight(), bounds.getY() + radius);
                }
                else
                {
                    outline.lineTo (bounds.getRight(), bounds.getY());
                }

                outline.lineTo (bounds.getRight(), bounds.getBottom());
                g.strokePath (outline, juce::PathStrokeType (1.0f));
            }
            else
            {
                g.strokePath (shape, juce::PathStrokeType (1.0f));
            }

            return;
        }

        g.setColour (colour);
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (outlineColour);
        g.drawRoundedRectangle (bounds, 3.0f, 1.0f);
    }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float position,
                           float startAngle,
                           float endAngle,
                           juce::Slider& slider) override
    {
        const auto radius = static_cast<float> (juce::jmin (width, height)) * 0.40f
                          + 2.0f;
        const auto centre = juce::Point<float> (static_cast<float> (x + width) * 0.5f,
                                                static_cast<float> (y + height) * 0.5f);
        const auto angle = startAngle + position * (endAngle - startAngle);
        const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);

        constexpr float ringThickness = 2.0f;
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, radius, radius,
                             0.0f, startAngle, endAngle, true);
        g.setColour (lineColour);
        g.strokePath (track, juce::PathStrokeType (ringThickness,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        const double minimum = slider.getMinimum();
        const double maximum = slider.getMaximum();
        const double largestMagnitude = juce::jmax (std::abs (minimum),
                                                    std::abs (maximum));
        const bool isBipolar = minimum < 0.0 && maximum > 0.0
                            && std::abs (std::abs (minimum) - std::abs (maximum))
                                   <= juce::jmax (1.0e-9,
                                                  largestMagnitude * 1.0e-6);
        const float fillOrigin = isBipolar
            ? startAngle + static_cast<float> (
                  slider.valueToProportionOfLength (0.0))
                  * (endAngle - startAngle)
            : startAngle;
        if (std::abs (angle - fillOrigin) > 0.0001f)
        {
            juce::Path fill;
            fill.addCentredArc (centre.x, centre.y, radius, radius,
                                0.0f, juce::jmin (fillOrigin, angle),
                                juce::jmax (fillOrigin, angle), true);
            g.setColour (accent);
            g.strokePath (fill, juce::PathStrokeType (
                ringThickness, juce::PathStrokeType::curved,
                juce::PathStrokeType::rounded));
        }

        g.setColour (juce::Colour (0xff2b3036));
        g.fillEllipse (centre.x - radius * 0.72f,
                       centre.y - radius * 0.72f,
                       radius * 1.44f,
                       radius * 1.44f);
        g.setColour (accent);
        g.drawLine (centre.x, centre.y,
                    centre.x + std::sin (angle) * radius * 0.58f,
                    centre.y - std::cos (angle) * radius * 0.58f,
                    2.0f);
    }

private:
    bool compactPopupStyle = false;
};

class SVDrummerIconButton final : public juce::Button
{
public:
    enum class Icon
    {
        add,
        remove,
        refresh,
        preview,
        save,
        saveAs,
        load,
        openFolder,
        samples,
        kits,
        patterns,
        projects
    };

    SVDrummerIconButton (const juce::String& accessibleName, Icon iconType)
        : juce::Button (accessibleName), icon (iconType)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setAttentionState (bool shouldShowAttention)
    {
        if (attention != shouldShowAttention)
        {
            attention = shouldShowAttention;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g,
                      bool highlighted,
                      bool down) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        auto background = (attention || getToggleState())
                            ? juce::Colour (0xff3e536a)
                            : raisedPanelColour;

        if (down)
            background = background.brighter (0.18f);
        else if (highlighted)
            background = background.brighter (0.09f);

        g.setColour (background);
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (lineColour.brighter (highlighted ? 0.22f : 0.0f));
        g.drawRoundedRectangle (bounds, 3.0f, 1.0f);

        const bool browserTabIcon = icon == Icon::samples
                                 || icon == Icon::kits
                                 || icon == Icon::patterns
                                 || icon == Icon::projects;
        auto iconBounds = browserTabIcon
                            ? juce::Rectangle<float> (25.0f, 18.0f)
                                  .withCentre (bounds.getCentre())
                            : bounds.reduced (7.0f, 5.0f);
        const auto centre = iconBounds.getCentre();
        g.setColour (textColour.withAlpha (isEnabled() ? 0.94f : 0.34f));

        if (icon == Icon::add)
        {
            g.drawLine (iconBounds.getX(), centre.y,
                        iconBounds.getRight(), centre.y, 1.8f);
            g.drawLine (centre.x, iconBounds.getY(),
                        centre.x, iconBounds.getBottom(), 1.8f);
        }
        else if (icon == Icon::remove)
        {
            g.drawLine (iconBounds.getX(), iconBounds.getY(),
                        iconBounds.getRight(), iconBounds.getBottom(), 1.8f);
            g.drawLine (iconBounds.getRight(), iconBounds.getY(),
                        iconBounds.getX(), iconBounds.getBottom(), 1.8f);
        }
        else if (icon == Icon::refresh)
        {
            const float radius = juce::jmin (iconBounds.getWidth(),
                                             iconBounds.getHeight()) * 0.39f;
            constexpr float topStart = -juce::MathConstants<float>::pi * 0.75f;
            constexpr float topEnd = juce::MathConstants<float>::pi * 0.25f;
            constexpr float bottomStart = juce::MathConstants<float>::pi * 0.25f;
            constexpr float bottomEnd = juce::MathConstants<float>::pi * 1.25f;
            juce::Path arrows;
            arrows.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                                  topStart, topEnd, true);
            arrows.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                                  bottomStart, bottomEnd, true);
            g.strokePath (arrows, juce::PathStrokeType (
                1.8f, juce::PathStrokeType::curved,
                juce::PathStrokeType::rounded));

            const auto drawArrowHead = [&] (float angle)
            {
                const juce::Point<float> tip (
                    centre.x + std::sin (angle) * radius,
                    centre.y - std::cos (angle) * radius);
                const juce::Point<float> tangent (
                    std::cos (angle), std::sin (angle));
                const juce::Point<float> normal (-tangent.y, tangent.x);
                const auto base = tip - tangent * (radius * 0.52f);
                juce::Path head;
                head.startNewSubPath (base + normal * (radius * 0.25f));
                head.lineTo (tip);
                head.lineTo (base - normal * (radius * 0.25f));
                g.strokePath (head, juce::PathStrokeType (
                    1.8f, juce::PathStrokeType::curved,
                    juce::PathStrokeType::rounded));
            };

            drawArrowHead (topEnd);
            drawArrowHead (bottomEnd);
        }
        else if (icon == Icon::preview)
        {
            juce::Path triangle;
            triangle.addTriangle (iconBounds.getX() + 2.0f,
                                  iconBounds.getY(),
                                  iconBounds.getX() + 2.0f,
                                  iconBounds.getBottom(),
                                  iconBounds.getRight(), centre.y);
            g.fillPath (triangle);
        }
        else if (icon == Icon::save || icon == Icon::saveAs)
        {
            const float diskSize = juce::jmin (iconBounds.getWidth(),
                                               iconBounds.getHeight());
            const auto disk = juce::Rectangle<float> (diskSize, diskSize)
                                  .withCentre (iconBounds.getCentre());
            g.drawRoundedRectangle (disk, 1.5f, 1.6f);
            auto diskInterior = disk;
            auto label = diskInterior
                             .removeFromTop (diskInterior.getHeight() * 0.44f)
                             .reduced (3.0f, 1.0f);
            g.fillRect (label);
            auto hub = diskInterior.reduced (3.0f, 2.0f);
            g.drawRect (hub, 1.2f);

            if (icon == Icon::saveAs)
            {
                const auto plusCentre = juce::Point<float> (
                    disk.getRight() - 1.5f,
                    disk.getBottom() - 1.0f);
                g.setColour (snapMarkerColour.withAlpha (
                    isEnabled() ? 0.94f : 0.34f));
                g.fillEllipse (plusCentre.x - 5.5f, plusCentre.y - 5.5f,
                               11.0f, 11.0f);
                g.setColour (textColour.withAlpha (
                    isEnabled() ? 0.94f : 0.34f));
                g.drawLine (plusCentre.x - 3.2f, plusCentre.y,
                            plusCentre.x + 3.2f, plusCentre.y, 1.5f);
                g.drawLine (plusCentre.x, plusCentre.y - 3.2f,
                            plusCentre.x, plusCentre.y + 3.2f, 1.5f);
            }
        }
        else if (icon == Icon::load)
        {
            const float arrowX = centre.x;
            const float arrowTop = iconBounds.getY();
            const float arrowBottom = centre.y + 2.0f;
            g.drawLine (arrowX, arrowTop, arrowX, arrowBottom, 1.8f);
            g.drawLine (arrowX, arrowBottom,
                        arrowX - 3.5f, arrowBottom - 3.5f, 1.8f);
            g.drawLine (arrowX, arrowBottom,
                        arrowX + 3.5f, arrowBottom - 3.5f, 1.8f);
            auto tray = iconBounds.reduced (1.5f, 1.0f);
            tray.removeFromTop (tray.getHeight() * 0.58f);
            juce::Path trayPath;
            trayPath.startNewSubPath (tray.getX(), tray.getY());
            trayPath.lineTo (tray.getX(), tray.getBottom());
            trayPath.lineTo (tray.getRight(), tray.getBottom());
            trayPath.lineTo (tray.getRight(), tray.getY());
            g.strokePath (trayPath, juce::PathStrokeType (1.6f));
        }
        else if (icon == Icon::openFolder)
        {
            auto folder = iconBounds.expanded (1.0f, 0.0f)
                                    .reduced (0.0f, 1.0f);
            constexpr float tabWidth = 7.0f;
            constexpr float shoulderWidth = 2.0f;
            constexpr float tabTopInset = 0.5f;
            constexpr float bodyTop = 4.0f;
            juce::Path shape;
            shape.startNewSubPath (folder.getX(),
                                   folder.getY() + bodyTop);
            shape.lineTo (folder.getX(),
                          folder.getY() + tabTopInset);
            shape.lineTo (folder.getX() + tabWidth,
                          folder.getY() + tabTopInset);
            shape.lineTo (folder.getX() + tabWidth + shoulderWidth,
                          folder.getY() + bodyTop);
            shape.lineTo (folder.getRight(),
                          folder.getY() + bodyTop);
            shape.lineTo (folder.getRight(), folder.getBottom());
            shape.lineTo (folder.getX(), folder.getBottom());
            shape.closeSubPath();
            g.strokePath (shape, juce::PathStrokeType (
                1.6f, juce::PathStrokeType::curved,
                juce::PathStrokeType::rounded));
            g.drawLine (folder.getX() + 1.5f, folder.getY() + 6.5f,
                        folder.getRight() - 1.5f, folder.getY() + 6.5f, 1.3f);
        }
        else if (icon == Icon::samples)
        {
            juce::Path wave;
            wave.startNewSubPath (iconBounds.getX(), centre.y);

            for (int point = 1; point <= 6; ++point)
            {
                const float fraction = static_cast<float> (point) / 6.0f;
                const float x = iconBounds.getX() + iconBounds.getWidth() * fraction;
                const float y = centre.y
                              + (point % 2 == 0 ? -1.0f : 1.0f)
                                    * iconBounds.getHeight() * 0.30f;
                wave.lineTo (x, y);
            }

            g.strokePath (wave, juce::PathStrokeType (
                1.7f, juce::PathStrokeType::curved,
                juce::PathStrokeType::rounded));
        }
        else if (icon == Icon::kits)
        {
            const float cell = juce::jmin (iconBounds.getWidth(),
                                           iconBounds.getHeight()) * 0.34f;
            const float gap = 2.0f;
            const auto grid = juce::Rectangle<float> (
                cell * 2.0f + gap, cell * 2.0f + gap).withCentre (centre);

            for (int row = 0; row < 2; ++row)
                for (int column = 0; column < 2; ++column)
                    g.drawRoundedRectangle (
                        grid.getX() + static_cast<float> (column) * (cell + gap),
                        grid.getY() + static_cast<float> (row) * (cell + gap),
                        cell, cell, 1.0f, 1.3f);
        }
        else if (icon == Icon::patterns)
        {
            drawPatternIcon (g, iconBounds);
        }
        else
        {
            auto document = iconBounds.reduced (2.0f, 0.5f);
            juce::Path page;
            const float fold = 4.0f;
            page.startNewSubPath (document.getX(), document.getY());
            page.lineTo (document.getRight() - fold, document.getY());
            page.lineTo (document.getRight(), document.getY() + fold);
            page.lineTo (document.getRight(), document.getBottom());
            page.lineTo (document.getX(), document.getBottom());
            page.closeSubPath();
            g.strokePath (page, juce::PathStrokeType (1.5f));
            g.drawLine (document.getRight() - fold, document.getY(),
                        document.getRight() - fold, document.getY() + fold, 1.2f);
            g.drawLine (document.getRight() - fold, document.getY() + fold,
                        document.getRight(), document.getY() + fold, 1.2f);
            g.drawHorizontalLine (juce::roundToInt (centre.y + 2.0f),
                                  document.getX() + 3.0f,
                                  document.getRight() - 3.0f);
        }
    }

private:
    Icon icon;
    bool attention = false;
};

class SVDrummerEnvelopeSlider final : public SVDrummerFineWheelSlider
{
public:
    SVDrummerEnvelopeSlider()
    {
        setWheelStep (1.0);
    }

    void lookAndFeelChanged() override
    {
        juce::Slider::lookAndFeelChanged();
        styleValueLabel();
    }

    void resized() override
    {
        juce::Slider::resized();
        styleValueLabel();
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        juce::Slider::paintOverChildren (g);

        for (int childIndex = 0; childIndex < getNumChildComponents();
             ++childIndex)
        {
            const auto* valueLabel = dynamic_cast<const juce::Label*> (
                getChildComponent (childIndex));

            if (valueLabel == nullptr)
                continue;

            g.setColour (findColour (juce::Slider::textBoxTextColourId));
            g.setFont (makeKnobValueFont());
            g.drawText (getTextFromValue (getValue()),
                        valueLabel->getBounds(),
                        juce::Justification::centred, false);
        }
    }

private:
    void styleValueLabel()
    {
        for (int childIndex = 0; childIndex < getNumChildComponents();
             ++childIndex)
        {
            if (auto* valueLabel = dynamic_cast<juce::Label*> (
                    getChildComponent (childIndex)))
            {
                valueLabel->setFont (makeKnobValueFont());
                valueLabel->setColour (
                    juce::Label::textColourId,
                    juce::Colours::transparentBlack);
            }
        }
    }
};

class SVDrummerLedButton final : public juce::Button
{
public:
    explicit SVDrummerLedButton (
        const juce::String& accessibleName,
        juce::Colour activeColour = juce::Colour (0xffffb347))
        : juce::Button (accessibleName), colour (activeColour)
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (2.0f);
        auto fill = getToggleState() ? colour : colour.darker (0.72f);

        if (down)
            fill = fill.brighter (0.20f);
        else if (highlighted)
            fill = fill.brighter (0.10f);

        g.setColour (juce::Colours::black.withAlpha (0.48f));
        g.fillEllipse (bounds.expanded (1.0f));
        g.setColour (fill);
        g.fillEllipse (bounds);
        g.setColour ((getToggleState() ? colour.brighter (0.35f)
                                       : lineColour.brighter (0.12f))
                         .withAlpha (0.90f));
        g.drawEllipse (bounds.reduced (0.5f), 1.0f);

        if (getToggleState())
        {
            g.setColour (colour.withAlpha (0.20f));
            g.fillEllipse (bounds.expanded (2.0f));
        }
    }

private:
    juce::Colour colour;
};

class SVDrummerWheelComboBox final : public juce::ComboBox
{
public:
    void mouseWheelMove (const juce::MouseEvent&,
                         const juce::MouseWheelDetails& wheel) override
    {
        if (! isEnabled() || isPopupActive()
            || getNumItems() <= 0 || wheel.deltaY == 0.0f)
        {
            return;
        }

        float movement = wheel.deltaY;

        if (wheel.isReversed)
            movement = -movement;

        const int direction = movement > 0.0f ? -1 : 1;
        const double now = juce::Time::getMillisecondCounterHiRes();

        // Some Windows mouse drivers deliver one physical wheel notch as two
        // same-direction callbacks. Limit those short callback pairs to one
        // selector step while still allowing sustained scrolling.
        if (direction == lastWheelDirection
            && now - lastWheelStepMilliseconds < 90.0)
        {
            return;
        }

        lastWheelDirection = direction;
        lastWheelStepMilliseconds = now;
        setSelectedItemIndex (
            juce::jlimit (0, getNumItems() - 1,
                          getSelectedItemIndex() + direction),
            juce::sendNotificationSync);
    }

private:
    double lastWheelStepMilliseconds = -1000.0;
    int lastWheelDirection = 0;
};

class SVDrummerBarScroll final : public juce::ScrollBar,
                                 private juce::ScrollBar::Listener
{
public:
    SVDrummerBarScroll() : juce::ScrollBar (false)
    {
        addListener (this);
    }

    ~SVDrummerBarScroll() override
    {
        removeListener (this);
    }

    void mouseWheelMove (const juce::MouseEvent&,
                         const juce::MouseWheelDetails& wheel) override
    {
        float movement = std::abs (wheel.deltaX) > std::abs (wheel.deltaY)
                           ? wheel.deltaX : wheel.deltaY;

        if (movement == 0.0f)
            return;

        if (wheel.isReversed)
            movement = -movement;

        const int direction = movement < 0.0f ? 1 : -1;
        const double now = juce::Time::getMillisecondCounterHiRes();

        if (direction == lastWheelDirection
            && now - lastWheelStepMilliseconds < 90.0)
        {
            return;
        }

        lastWheelDirection = direction;
        lastWheelStepMilliseconds = now;
        moveScrollbarInSteps (direction, juce::sendNotificationSync);
    }

    std::function<void()> onPositionChanged;

private:
    void scrollBarMoved (juce::ScrollBar*, double) override
    {
        if (onPositionChanged != nullptr)
            onPositionChanged();
    }

    double lastWheelStepMilliseconds = -1000.0;
    int lastWheelDirection = 0;
};

class SampleTreeRow;

class SampleTreeItem final : public juce::TreeViewItem
{
public:
    SampleTreeItem (juce::File itemFile,
                    juce::File libraryRoot,
                    bool topLevel,
                    SVDrummerAudioProcessor::BrowserMode browserMode,
                    std::function<void (const juce::File&)> activationCallback,
                    std::function<void (const juce::File&)> contextMenuCallback,
                    juce::String fileNameFilter = {})
        : file (std::move (itemFile)),
          rootFolder (std::move (libraryRoot)),
          isTopLevel (topLevel),
          mode (browserMode),
          onFileActivated (std::move (activationCallback)),
          onFileContextMenu (std::move (contextMenuCallback)),
          filterText (std::move (fileNameFilter))
    {
    }

    bool mightContainSubItems() override
    {
        return file.isDirectory();
    }

    int getItemHeight() const override
    {
        return 24;
    }

    juce::String getUniqueName() const override
    {
        return file.getFullPathName();
    }

    void itemOpennessChanged (bool isNowOpen) override
    {
        if (! isNowOpen || ! file.isDirectory())
            return;

        if (filterText.isNotEmpty())
        {
            if (! filteredChildrenPopulated)
                populateFilteredSubtree();

            return;
        }

        clearSubItems();

        juce::Array<juce::File> directories;
        juce::Array<juce::File> samples;
        for (const auto& entry : juce::RangedDirectoryIterator (
                 file, false, "*", juce::File::findFilesAndDirectories))
        {
            const auto child = entry.getFile();

            if (entry.isHidden())
                continue;

            if (child.isDirectory())
                directories.add (child);
            else if (isSupportedFile (child))
                samples.add (child);
        }

        struct FileSorter
        {
            static int compareElements (const juce::File& first, const juce::File& second)
            {
                return first.getFileName().compareNatural (second.getFileName());
            }
        } sorter;

        directories.sort (sorter);
        samples.sort (sorter);

        for (const auto& directory : directories)
            addSubItem (new SampleTreeItem (
                directory, rootFolder, false, mode, onFileActivated,
                onFileContextMenu, filterText));

        for (const auto& sample : samples)
            addSubItem (new SampleTreeItem (
                sample, rootFolder, false, mode, onFileActivated,
                onFileContextMenu, filterText));
    }

    int populateFilteredSubtree()
    {
        if (! file.isDirectory() || filterText.isEmpty())
            return 0;

        clearSubItems();
        filteredChildrenPopulated = true;

        juce::Array<juce::File> directories;
        juce::Array<juce::File> files;

        for (const auto& entry : juce::RangedDirectoryIterator (
                 file, false, "*", juce::File::findFilesAndDirectories))
        {
            const auto child = entry.getFile();

            if (entry.isHidden())
                continue;

            if (child.isDirectory())
                directories.add (child);
            else if (isSupportedFile (child)
                     && child.getFileName().containsIgnoreCase (filterText))
                files.add (child);
        }

        struct FileSorter
        {
            static int compareElements (const juce::File& first,
                                        const juce::File& second)
            {
                return first.getFileName().compareNatural (
                    second.getFileName());
            }
        } sorter;

        directories.sort (sorter);
        files.sort (sorter);
        int matchingFiles = files.size();

        for (const auto& directory : directories)
        {
            auto childItem = std::make_unique<SampleTreeItem> (
                directory, rootFolder, false, mode, onFileActivated,
                onFileContextMenu, filterText);
            const int childMatches = childItem->populateFilteredSubtree();

            if (childMatches <= 0)
                continue;

            matchingFiles += childMatches;
            auto* item = childItem.release();
            addSubItem (item);
            item->setOpen (true);
        }

        for (const auto& matchingFile : files)
            addSubItem (new SampleTreeItem (
                matchingFile, rootFolder, false, mode, onFileActivated,
                onFileContextMenu, filterText));

        return matchingFiles;
    }

    void paintItem (juce::Graphics& g, int width, int height) override
    {
        paintRow (g, width, height);
    }

    std::unique_ptr<juce::Component> createItemComponent() override;

    void paintRow (juce::Graphics& g, int width, int height)
    {
        const bool directory = file.isDirectory();
        const auto colour = directory ? (isTopLevel ? juce::Colour (0xffd9dde4)
                                                     : juce::Colour (0xffb6bdc8))
                                      : juce::Colour (0xffa4abb4);

        if (isSelected())
        {
            g.setColour (juce::Colour (0xff354252));
            g.fillRoundedRectangle (0.0f, 1.0f,
                                    static_cast<float> (width),
                                    static_cast<float> (height - 2), 2.0f);
        }

        const auto iconBounds = juce::Rectangle<float> (
            3.0f, (static_cast<float> (height) - 14.0f) * 0.5f, 19.0f, 14.0f);
        g.setColour (directory ? juce::Colour (0xffd09c50) : juce::Colour (0xff6c7887));

        if (directory)
        {
            constexpr float tabWidth = 7.0f;
            constexpr float shoulderWidth = 2.0f;
            constexpr float bodyTop = 4.0f;
            juce::Path folder;
            folder.startNewSubPath (iconBounds.getX(),
                                    iconBounds.getY() + bodyTop);
            folder.lineTo (iconBounds.getX(), iconBounds.getY() + 0.5f);
            folder.lineTo (iconBounds.getX() + tabWidth,
                           iconBounds.getY() + 0.5f);
            folder.lineTo (iconBounds.getX() + tabWidth + shoulderWidth,
                           iconBounds.getY() + bodyTop);
            folder.lineTo (iconBounds.getRight(),
                           iconBounds.getY() + bodyTop);
            folder.lineTo (iconBounds.getRight(), iconBounds.getBottom());
            folder.lineTo (iconBounds.getX(), iconBounds.getBottom());
            folder.closeSubPath();
            g.fillPath (folder);

            g.setColour (juce::Colour (0xffdfaa5a));
            g.fillRoundedRectangle (
                iconBounds.getX(), iconBounds.getY() + 5.5f,
                iconBounds.getWidth(), iconBounds.getHeight() - 5.5f,
                1.3f);
        }
        else
        {
            const auto centre = iconBounds.getCentre();

            if (mode == SVDrummerAudioProcessor::BrowserMode::samples)
            {
                juce::Path wave;
                wave.startNewSubPath (iconBounds.getX(), centre.y);

                for (int point = 1; point <= 6; ++point)
                {
                    const float fraction = static_cast<float> (point) / 6.0f;
                    const float x = iconBounds.getX()
                                  + iconBounds.getWidth() * fraction;
                    const float waveY = centre.y
                                      + (point % 2 == 0 ? -1.0f : 1.0f)
                                            * iconBounds.getHeight() * 0.30f;
                    wave.lineTo (x, waveY);
                }

                g.strokePath (wave, juce::PathStrokeType (
                    1.4f, juce::PathStrokeType::curved,
                    juce::PathStrokeType::rounded));
            }
            else if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
            {
                const float cell = juce::jmin (iconBounds.getWidth(),
                                               iconBounds.getHeight()) * 0.32f;
                constexpr float gap = 2.0f;
                const auto grid = juce::Rectangle<float> (
                    cell * 2.0f + gap, cell * 2.0f + gap)
                                      .withCentre (centre);

                for (int row = 0; row < 2; ++row)
                    for (int column = 0; column < 2; ++column)
                        g.drawRoundedRectangle (
                            grid.getX()
                                + static_cast<float> (column) * (cell + gap),
                            grid.getY()
                                + static_cast<float> (row) * (cell + gap),
                            cell, cell, 0.9f, 1.3f);
            }
            else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
            {
                drawPatternIcon (g, iconBounds);
            }
            else
            {
                auto document = iconBounds.reduced (3.0f, 0.5f);
                constexpr float fold = 3.5f;
                juce::Path page;
                page.startNewSubPath (document.getX(), document.getY());
                page.lineTo (document.getRight() - fold, document.getY());
                page.lineTo (document.getRight(), document.getY() + fold);
                page.lineTo (document.getRight(), document.getBottom());
                page.lineTo (document.getX(), document.getBottom());
                page.closeSubPath();
                g.strokePath (page, juce::PathStrokeType (1.4f));
                g.drawLine (document.getRight() - fold, document.getY(),
                            document.getRight() - fold,
                            document.getY() + fold, 1.1f);
                g.drawLine (document.getRight() - fold,
                            document.getY() + fold,
                            document.getRight(), document.getY() + fold, 1.1f);
                g.drawHorizontalLine (
                    juce::roundToInt (centre.y + 2.0f),
                    document.getX() + 2.5f,
                    document.getRight() - 2.5f);
            }
        }

        g.setColour (colour);
        g.setFont (juce::FontOptions (directory ? 12.5f : 12.0f,
                                     directory ? juce::Font::bold
                                               : juce::Font::plain));
        g.drawText (file.getFileName(), 27, 0, width - 29, height,
                    juce::Justification::centredLeft, true);
    }

    const juce::File& getFile() const noexcept       { return file; }
    const juce::File& getRootFolder() const noexcept { return rootFolder; }
    bool isSupportedDragFile() const
    {
        return mode != SVDrummerAudioProcessor::BrowserMode::projects
            && isSupportedFile (file);
    }

    void activateFile()
    {
        if (file.existsAsFile() && onFileActivated != nullptr)
            onFileActivated (file);
    }

    void showFileContextMenu()
    {
        if (file.existsAsFile() && onFileContextMenu != nullptr)
            onFileContextMenu (file);
    }

private:
    bool isSupportedFile (const juce::File& candidate) const
    {
        switch (mode)
        {
            case SVDrummerAudioProcessor::BrowserMode::kits:
                return SVDrummerAudioProcessor::isSupportedKitFile (candidate);
            case SVDrummerAudioProcessor::BrowserMode::patterns:
                return SVDrummerAudioProcessor::isSupportedPatternFile (candidate)
                    || SVDrummerAudioProcessor::isSupportedPatternSetFile (candidate);
            case SVDrummerAudioProcessor::BrowserMode::projects:
                return SVDrummerAudioProcessor::isSupportedProjectFile (candidate);
            case SVDrummerAudioProcessor::BrowserMode::samples:
            default:
                return SVDrummerAudioProcessor::isSupportedAudioFile (candidate);
        }
    }

    juce::File file;
    juce::File rootFolder;
    bool isTopLevel = false;
    SVDrummerAudioProcessor::BrowserMode mode =
        SVDrummerAudioProcessor::BrowserMode::samples;
    std::function<void (const juce::File&)> onFileActivated;
    std::function<void (const juce::File&)> onFileContextMenu;
    juce::String filterText;
    bool filteredChildrenPopulated = false;
};

class SampleTreeRow final : public juce::Component
{
public:
    explicit SampleTreeRow (SampleTreeItem& owner) : item (owner) {}

    void paint (juce::Graphics& g) override
    {
        item.paintRow (g, getWidth(), getHeight());
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        dragStarted = false;
        item.setSelected (true, true);

        if (event.mods.isRightButtonDown())
            item.showFileContextMenu();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (item.getFile().isDirectory())
            item.setOpen (! item.isOpen());
        else
            item.activateFile();
    }

    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (! event.mods.isLeftButtonDown()
            || dragStarted || event.getDistanceFromDragStart() < 5
            || ! item.getFile().existsAsFile()
            || ! item.isSupportedDragFile())
            return;

        if (auto* container = findParentComponentOfClass<juce::DragAndDropContainer>())
        {
            dragStarted = true;
            container->startDragging (item.getFile().getFullPathName(), this);
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragStarted = false;
    }

private:
    SampleTreeItem& item;
    bool dragStarted = false;
};

std::unique_ptr<juce::Component> SampleTreeItem::createItemComponent()
{
    return std::make_unique<SampleTreeRow> (*this);
}

class SampleTreeRoot final : public juce::TreeViewItem
{
public:
    bool mightContainSubItems() override { return true; }
    juce::String getUniqueName() const override { return "SVDRUMMER_BROWSER_ROOT"; }
    void paintItem (juce::Graphics&, int, int) override {}
};

class SampleBrowserTree final : public juce::TreeView
{
public:
    SampleBrowserTree()
    {
        setRootItem (&rootItem);
        setRootItemVisible (false);
        setDefaultOpenness (false);
        setIndentSize (16);
        setColour (juce::TreeView::backgroundColourId, panelColour);
        setColour (juce::TreeView::linesColourId, lineColour);
    }

    ~SampleBrowserTree() override
    {
        setRootItem (nullptr);
    }

    void rebuild (const juce::StringArray& folders,
                  SVDrummerAudioProcessor::BrowserMode mode,
                  const juce::StringArray& defaultFolders = {},
                  const juce::String& fileNameFilter = {})
    {
        rootItem.clearSubItems();
        filteredFileCount = 0;

        struct RootFolderEntry
        {
            juce::File folder;
            int defaultIndex = -1;
        };

        juce::Array<RootFolderEntry> sortedFolders;

        for (const auto& path : folders)
        {
            const juce::File folder (path);

            if (folder.isDirectory())
            {
                int defaultIndex = -1;

                for (int index = 0; index < defaultFolders.size(); ++index)
                {
                    if (folder == juce::File (defaultFolders[index]))
                    {
                        defaultIndex = index;
                        break;
                    }
                }

                sortedFolders.add ({ folder, defaultIndex });
            }
        }

        struct RootFolderSorter
        {
            static int compareElements (const RootFolderEntry& first,
                                        const RootFolderEntry& second)
            {
                const bool firstIsDefault = first.defaultIndex >= 0;
                const bool secondIsDefault = second.defaultIndex >= 0;

                if (firstIsDefault != secondIsDefault)
                    return firstIsDefault ? -1 : 1;

                if (firstIsDefault && first.defaultIndex != second.defaultIndex)
                    return first.defaultIndex < second.defaultIndex ? -1 : 1;

                const int nameComparison = first.folder.getFileName().compareNatural (
                    second.folder.getFileName());

                if (nameComparison != 0)
                    return nameComparison;

                return first.folder.getFullPathName().compareNatural (
                    second.folder.getFullPathName());
            }
        } sorter;

        sortedFolders.sort (sorter);

        for (const auto& entry : sortedFolders)
        {
            auto* item = new SampleTreeItem (
                entry.folder, entry.folder, true, mode,
                onFileDoubleClicked, onFileContextMenu, fileNameFilter);
            rootItem.addSubItem (item);

            if (fileNameFilter.isNotEmpty())
            {
                filteredFileCount += item->populateFilteredSubtree();
                item->setOpen (true);
            }
        }

        rootItem.setOpen (true);

        repaint();
    }

    juce::File getSelectedRootFolder() const
    {
        if (auto* item = dynamic_cast<SampleTreeItem*> (getSelectedItem (0)))
            return item->getRootFolder();

        return {};
    }

    juce::File getSelectedPreviewFile() const
    {
        if (auto* item = dynamic_cast<SampleTreeItem*> (getSelectedItem (0)))
        {
            const auto selected = item->getFile();

            if (selected.existsAsFile()
                && SVDrummerAudioProcessor::isSupportedAudioFile (selected))
                return selected;
        }

        return {};
    }

    juce::File getSelectedFolder() const
    {
        if (auto* item = dynamic_cast<SampleTreeItem*> (getSelectedItem (0)))
        {
            const auto selected = item->getFile();

            if (selected.isDirectory())
                return selected;

            if (selected.existsAsFile())
                return selected.getParentDirectory();
        }

        return {};
    }

    bool hasItems() const noexcept
    {
        return rootItem.getNumSubItems() > 0;
    }

    int getFilteredFileCount() const noexcept
    {
        return filteredFileCount;
    }

    void setFileDoubleClickCallback (
        std::function<void (const juce::File&)> callback)
    {
        onFileDoubleClicked = std::move (callback);
    }

    void setFileContextMenuCallback (
        std::function<void (const juce::File&)> callback)
    {
        onFileContextMenu = std::move (callback);
    }

private:
    SampleTreeRoot rootItem;
    std::function<void (const juce::File&)> onFileDoubleClicked;
    std::function<void (const juce::File&)> onFileContextMenu;
    int filteredFileCount = 0;
};

class SVDrummerBrowserPanel final : public juce::Component,
                                    private juce::Timer
{
public:
    SVDrummerBrowserPanel (SVDrummerAudioProcessor& owner,
                           std::function<juce::Result()> saveCallback,
                           std::function<bool()> unsavedStateCallback,
                           std::function<void()> loadCompletedCallback)
        : processor (owner),
          onSaveRequested (std::move (saveCallback)),
          hasUnsavedChanges (std::move (unsavedStateCallback)),
          onLoadCompleted (std::move (loadCompletedCallback))
    {
        samplesButton.setClickingTogglesState (false);
        kitsButton.setClickingTogglesState (false);
        patternsButton.setClickingTogglesState (false);
        projectsButton.setClickingTogglesState (false);

        samplesButton.onClick = [this]
        {
            showBrowserMode (SVDrummerAudioProcessor::BrowserMode::samples);
        };
        kitsButton.onClick = [this]
        {
            showBrowserMode (SVDrummerAudioProcessor::BrowserMode::kits);
        };
        patternsButton.onClick = [this]
        {
            showBrowserMode (SVDrummerAudioProcessor::BrowserMode::patterns);
        };
        projectsButton.onClick = [this]
        {
            showBrowserMode (SVDrummerAudioProcessor::BrowserMode::projects);
        };
        addFolderButton.onClick = [this] { chooseFolder(); };
        removeFolderButton.onClick = [this]
        {
            const auto root = tree.getSelectedRootFolder();

            if (! root.isDirectory())
                return;

            juce::Component::SafePointer<SVDrummerBrowserPanel> safeThis (this);
            juce::AlertWindow::showOkCancelBox (
                juce::MessageBoxIconType::QuestionIcon,
                "Remove Sample Folder",
                "Remove this folder from the SV-Drummer browser?\n\n"
                    + root.getFullPathName()
                    + "\n\nThe folder and its files will not be deleted.",
                "Remove", "Cancel", this,
                juce::ModalCallbackFunction::create (
                    [safeThis, root] (int result)
                    {
                        if (safeThis == nullptr || result == 0)
                            return;

                        const auto saveResult =
                            safeThis->processor.removeBrowserFolder (root);

                        if (saveResult.failed())
                            juce::AlertWindow::showMessageBoxAsync (
                                juce::MessageBoxIconType::WarningIcon,
                                "SV-Drummer Browser Not Saved",
                                saveResult.getErrorMessage());

                        safeThis->refresh();
                        safeThis->refreshSaveState();
                    }));
        };
        refreshButton.onClick = [this] { refresh(); };
        previewButton.onClick = [this]
        {
            const auto selected = tree.getSelectedPreviewFile();

            if (! selected.existsAsFile())
            {
                juce::AlertWindow::showMessageBoxAsync (
                    juce::MessageBoxIconType::InfoIcon,
                    "SV-Drummer",
                    "Select an audio sample in the browser first.");
                return;
            }

            previewSample (selected);
        };
        saveButton.onClick = [this]
        {
            if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
                chooseKitSaveLocation (false);
            else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
                choosePatternSaveLocation (false);
            else if (mode == SVDrummerAudioProcessor::BrowserMode::projects)
                chooseProjectSaveLocation (false);
        };
        saveAsButton.onClick = [this]
        {
            if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
                chooseKitSaveLocation (true);
            else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
                choosePatternSaveLocation (true);
            else if (mode == SVDrummerAudioProcessor::BrowserMode::projects)
                chooseProjectSaveLocation (true);
        };
        loadButton.onClick = [this]
        {
            if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
                chooseKitLoadLocation();
            else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
                choosePatternLoadLocation();
        };
        openFolderButton.onClick = [this] { openCurrentBrowserFolder(); };
        tree.setFileDoubleClickCallback (
            [this] (const juce::File& file)
            {
                if (mode == SVDrummerAudioProcessor::BrowserMode::projects
                    && SVDrummerAudioProcessor::isSupportedProjectFile (file))
                    loadProjectWithConfirmation (file);
            });
        tree.setFileContextMenuCallback (
            [this] (const juce::File& file)
            {
                if (mode == SVDrummerAudioProcessor::BrowserMode::samples
                    && SVDrummerAudioProcessor::isSupportedAudioFile (file))
                    previewSample (file);
            });
        samplesButton.setTooltip ("Samples");
        kitsButton.setTooltip ("Kits");
        patternsButton.setTooltip ("Patterns and Pattern Sets");
        projectsButton.setTooltip ("Projects");
        addFolderButton.setTooltip ("Add a sample-library folder");
        removeFolderButton.setTooltip ("Remove the selected folder from the browser");
        refreshButton.setTooltip ("Refresh the browser");
        previewButton.setTooltip ("Play the selected sample without loading it onto a pad");
        saveButton.setTooltip (
            "Save the current library item; new items ask for a name and location");
        saveAsButton.setTooltip (
            "Save the current library item under a different name or location");
        loadButton.setTooltip ("Load a library file from elsewhere on disk");
        openFolderButton.setTooltip ("Open this library folder in Explorer");
        filterClearButton.setTooltip ("Clear browser filter");

        filterEditor.setMultiLine (false);
        filterEditor.setReturnKeyStartsNewLine (false);
        filterEditor.setJustification (juce::Justification::centredLeft);
        filterEditor.setTextToShowWhenEmpty (
            "Filter filenames...", mutedTextColour.withAlpha (0.72f));
        filterEditor.setFont (juce::FontOptions (14.0f));
        filterEditor.setIndents (7, 0);
        filterEditor.setColour (juce::TextEditor::backgroundColourId,
                                raisedPanelColour.darker (0.10f));
        filterEditor.setColour (juce::TextEditor::textColourId, textColour);
        filterEditor.setColour (juce::CaretComponent::caretColourId,
                                juce::Colour (0xff3c9fc1));
        filterEditor.setColour (juce::TextEditor::outlineColourId,
                                lineColour.brighter (0.08f));
        filterEditor.setColour (juce::TextEditor::focusedOutlineColourId,
                                juce::Colour (0xff3c9fc1));
        filterEditor.setColour (juce::TextEditor::highlightColourId,
                                juce::Colour (0xff3c9fc1).withAlpha (0.34f));
        filterEditor.onTextChange = [this]
        {
            startTimer (180);
        };
        filterEditor.onEscapeKey = [this]
        {
            clearBrowserFilter();
        };
        filterClearButton.setColour (juce::TextButton::buttonColourId,
                                     raisedPanelColour.darker (0.10f));
        filterClearButton.setColour (juce::TextButton::textColourOffId,
                                     juce::Colour (0xffed6b6b));
        filterClearButton.getProperties().set (
            juce::Identifier ("svDrummerBrightOutline"), true);
        filterClearButton.onClick = [this]
        {
            clearBrowserFilter();
        };

        embedSamplesLabel.setText ("EMBED SAMPLES",
                                   juce::dontSendNotification);
        embedSamplesLabel.setJustificationType (
            juce::Justification::centredRight);
        embedSamplesLabel.setFont (makeKnobLabelFont());
        embedSamplesLabel.setColour (juce::Label::textColourId,
                                     knobLabelColour);
        embedSamplesButton.setToggleState (
            processor.shouldEmbedSamplesInKitSaves(),
            juce::dontSendNotification);
        embedSamplesButton.setTooltip (
            "Copy every loaded pad sample into a folder with the saved Kit");
        embedSamplesButton.onClick = [this]
        {
            processor.setEmbedSamplesInKitSaves (
                embedSamplesButton.getToggleState());
            processor.savePortableSettingsNow();
        };

        addAndMakeVisible (samplesButton);
        addAndMakeVisible (kitsButton);
        addAndMakeVisible (patternsButton);
        addAndMakeVisible (projectsButton);
        addAndMakeVisible (addFolderButton);
        addAndMakeVisible (removeFolderButton);
        addAndMakeVisible (refreshButton);
        addAndMakeVisible (previewButton);
        addAndMakeVisible (saveButton);
        addAndMakeVisible (saveAsButton);
        addAndMakeVisible (loadButton);
        addAndMakeVisible (openFolderButton);
        addAndMakeVisible (filterEditor);
        addAndMakeVisible (filterClearButton);
        addAndMakeVisible (embedSamplesLabel);
        addAndMakeVisible (embedSamplesButton);
        addAndMakeVisible (tree);
        addAndMakeVisible (emptyLabel);
        addAndMakeVisible (currentItemLabel);

        emptyLabel.setText ("Add one or more sample folders.\n\n"
                            "Drag supported samples from this tree onto a pad.",
                            juce::dontSendNotification);
        emptyLabel.setJustificationType (juce::Justification::centred);
        emptyLabel.setColour (juce::Label::textColourId, mutedTextColour);

        currentItemLabel.setJustificationType (
            juce::Justification::centredLeft);
        currentItemLabel.setFont (
            juce::FontOptions (12.0f, juce::Font::bold));
        currentItemLabel.setColour (juce::Label::textColourId,
                                    juce::Colour (0xff3c9fc1));
        currentItemLabel.setColour (
            juce::Label::backgroundColourId,
            juce::Colours::transparentBlack);
        currentItemLabel.setColour (
            juce::Label::outlineColourId,
            juce::Colours::transparentBlack);
        currentItemLabel.setBorderSize ({ 0, 0, 0, 0 });
        currentItemLabel.setMinimumHorizontalScale (0.72f);

        showBrowserMode (processor.getEditorBrowserMode());
        refreshSaveState();
    }

    ~SVDrummerBrowserPanel() override
    {
        stopTimer();
        saveUiState();
    }

    void timerCallback() override
    {
        stopTimer();
        const auto newFilter = filterEditor.getText().trim();

        if (newFilter == appliedFilter)
            return;

        if (appliedFilter.isEmpty() && newFilter.isNotEmpty())
            saveUiState();

        appliedFilter = newFilter;
        refresh (false);
    }

    void paint (juce::Graphics& g) override
    {
        const auto drawPanel = [&g] (juce::Rectangle<int> bounds,
                                     juce::Colour fill)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (bounds.toFloat(), 5.0f);
            g.setColour (lineColour);
            g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f),
                                    5.0f, 1.0f);
        };

        drawPanel (browserPanelBounds, panelColour);
        drawPanel (currentInfoPanelBounds,
                   raisedPanelColour.darker (0.12f));

        auto title = browserPanelBounds.reduced (10).removeFromTop (24);
        g.setColour (textColour);
        g.setFont (14.0f);
        const auto titleText =
            mode == SVDrummerAudioProcessor::BrowserMode::samples ? "SAMPLE LIBRARIES"
          : mode == SVDrummerAudioProcessor::BrowserMode::kits ? "KIT LIBRARY"
          : mode == SVDrummerAudioProcessor::BrowserMode::patterns ? "PATTERN LIBRARY"
                                                                   : "PROJECT LIBRARY";
        g.drawText (titleText, title, juce::Justification::centredLeft);

        auto infoTitle = currentInfoPanelBounds.reduced (10).removeFromTop (20);
        g.setColour (textColour);
        g.setFont (14.0f);
        g.drawText ("PROJECT INFO", infoTitle,
                    juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto layout = getLocalBounds();
        currentInfoPanelBounds = layout.removeFromBottom (100);
        layout.removeFromBottom (8);
        browserPanelBounds = layout;

        auto area = browserPanelBounds.reduced (8);
        auto titleRow = area.removeFromTop (24);
        titleRow.removeFromRight (28);
        refreshButton.setBounds (titleRow.removeFromRight (28).reduced (1));
        area.removeFromTop (4);

        auto modeRow = area.removeFromTop (31);
        const int tabWidth = modeRow.getWidth() / 4;
        samplesButton.setBounds (modeRow.removeFromLeft (tabWidth).reduced (1));
        kitsButton.setBounds (modeRow.removeFromLeft (tabWidth).reduced (1));
        patternsButton.setBounds (modeRow.removeFromLeft (tabWidth).reduced (1));
        projectsButton.setBounds (modeRow.reduced (1));

        area.removeFromTop (6);
        auto filterRow = area.removeFromTop (27);
        filterClearButton.setBounds (filterRow.removeFromRight (27));
        filterRow.removeFromRight (5);
        filterEditor.setBounds (filterRow);
        area.removeFromTop (6);
        auto tools = area.removeFromTop (29);

        const auto layoutToolButtons = [] (
            juce::Rectangle<int> row,
            std::initializer_list<juce::Button*> buttons)
        {
            constexpr int buttonWidth = 38;
            constexpr int gap = 9;
            const int count = static_cast<int> (buttons.size());
            const int totalWidth = count * buttonWidth + (count - 1) * gap;
            row = row.withSizeKeepingCentre (totalWidth, row.getHeight());

            for (auto* button : buttons)
            {
                button->setBounds (row.removeFromLeft (buttonWidth));
                row.removeFromLeft (gap);
            }
        };

        if (mode == SVDrummerAudioProcessor::BrowserMode::samples)
        {
            layoutToolButtons (tools, { &addFolderButton, &removeFolderButton,
                                        &previewButton, &openFolderButton });
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::kits
                 || mode == SVDrummerAudioProcessor::BrowserMode::patterns)
        {
            layoutToolButtons (
                tools, { &saveButton, &saveAsButton,
                         &loadButton, &openFolderButton });
        }
        else
        {
            layoutToolButtons (
                tools, { &saveButton, &saveAsButton, &openFolderButton });
        }
        area.removeFromTop (6);

        if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
        {
            auto embedRow = area.removeFromTop (18)
                                .withSizeKeepingCentre (132, 18);
            embedSamplesButton.setBounds (
                embedRow.removeFromRight (18).reduced (1));
            embedRow.removeFromRight (5);
            embedSamplesLabel.setBounds (embedRow);
            area.removeFromTop (5);
        }
        else
        {
            embedSamplesLabel.setBounds ({});
            embedSamplesButton.setBounds ({});
        }

        tree.setBounds (area);
        emptyLabel.setBounds (area.reduced (16));

        auto currentInfo = currentInfoPanelBounds.reduced (10);
        currentInfo.removeFromTop (20);
        currentItemLabel.setBounds (currentInfo);
    }

    void refresh (bool preserveCurrentTreeState = true)
    {
        std::unique_ptr<juce::XmlElement> treeState;

        if (appliedFilter.isEmpty())
        {
            if (preserveCurrentTreeState && tree.hasItems())
                treeState = tree.getOpennessState (true);
            else
                treeState = juce::XmlDocument::parse (
                    processor.getEditorBrowserTreeState (mode));
        }

        juce::StringArray folders;
        bool hasUnfilteredItems = false;

        if (mode == SVDrummerAudioProcessor::BrowserMode::samples)
        {
            folders = processor.getBrowserFolders();
            juce::StringArray defaultFolders;
            defaultFolders.add (
                processor.getPortableSamplesDirectory().getFullPathName());
            tree.rebuild (folders, mode, defaultFolders, appliedFilter);
            hasUnfilteredItems = ! folders.isEmpty();
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
        {
            const auto kitDirectory = processor.getPortableKitsDirectory();
            kitDirectory.createDirectory();
            folders.add (kitDirectory.getFullPathName());
            tree.rebuild (folders, mode, folders, appliedFilter);
            hasUnfilteredItems = ! kitDirectory.findChildFiles (
                juce::File::findFiles, true, "*.svkit").isEmpty();
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
        {
            const auto patternDirectory = processor.getPortablePatternsDirectory();
            patternDirectory.createDirectory();
            const auto patternsDirectory = patternDirectory.getChildFile ("Patterns");
            const auto patternSetsDirectory = patternDirectory.getChildFile ("Pattern Sets");
            patternsDirectory.createDirectory();
            patternSetsDirectory.createDirectory();
            folders.add (patternsDirectory.getFullPathName());
            folders.add (patternSetsDirectory.getFullPathName());
            tree.rebuild (folders, mode, folders, appliedFilter);
            hasUnfilteredItems = ! patternsDirectory.findChildFiles (
                juce::File::findFiles, true, "*.svpattern").isEmpty()
                || ! patternSetsDirectory.findChildFiles (
                    juce::File::findFiles, true, "*.svpatternset").isEmpty();
        }
        else
        {
            const auto projectsDirectory = processor.getPortableProjectsDirectory();
            projectsDirectory.createDirectory();
            folders.add (projectsDirectory.getFullPathName());
            tree.rebuild (folders, mode, folders, appliedFilter);
            hasUnfilteredItems = ! projectsDirectory.findChildFiles (
                juce::File::findFiles, true, "*.svproject").isEmpty();
        }

        if (appliedFilter.isNotEmpty())
        {
            emptyLabel.setText (
                "No filenames match:\n\n" + appliedFilter,
                juce::dontSendNotification);
            emptyLabel.setVisible (tree.getFilteredFileCount() == 0);
        }
        else
        {
            updateEmptyLabelText();
            emptyLabel.setVisible (! hasUnfilteredItems);
        }

        if (appliedFilter.isEmpty() && treeState != nullptr)
            tree.restoreOpennessState (*treeState, true);

        refreshLoadedDisplay();
    }

    void refreshLoadedDisplay()
    {
        const int patternIndex = processor.getCurrentPatternIndex();
        const auto text =
            "KIT: " + processor.getCurrentKitName()
            + "\nPATTERN "
            + juce::String (patternIndex + 1).paddedLeft ('0', 2)
            + ": " + processor.getPatternName (patternIndex)
            + "\nPATTERN SET: " + processor.getCurrentPatternSetName()
            + "\nPROJECT: " + processor.getCurrentProjectName();

        currentItemLabel.setVisible (true);

        if (currentItemLabel.getText() != text)
        {
            currentItemLabel.setText (text, juce::dontSendNotification);
            currentItemLabel.setTooltip (text.replaceCharacters ("\n", " "));
        }
    }

    void saveUiState()
    {
        processor.setEditorBrowserMode (mode);

        if (appliedFilter.isEmpty() && tree.hasItems())
            if (const auto state = tree.getOpennessState (true))
                processor.setEditorBrowserTreeState (
                    mode, state->toString());
    }

    void refreshSaveState()
    {
        saveButton.setAttentionState (false);
    }

private:
    void clearBrowserFilter()
    {
        stopTimer();
        filterEditor.clear();
        appliedFilter.clear();
        refresh (false);
        filterEditor.grabKeyboardFocus();
    }

    void updateEmptyLabelText()
    {
        if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
        {
            emptyLabel.setText (
                "Saved kits appear here.\n\n"
                "Use Save to create a kit, then drag it onto any pad to load it.",
                juce::dontSendNotification);
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
        {
            emptyLabel.setText (
                "Saved Patterns and Pattern Sets appear here.\n\n"
                "Drag either file type onto any pattern slot.",
                juce::dontSendNotification);
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::projects)
        {
            emptyLabel.setText (
                "Saved Projects appear here.\n\n"
                "Double-click a Project to load it.",
                juce::dontSendNotification);
        }
        else
        {
            emptyLabel.setText (
                "Add one or more sample folders.\n\n"
                "Drag supported samples from this tree onto a pad.",
                juce::dontSendNotification);
        }
    }

    void previewSample (const juce::File& file)
    {
        const auto result = processor.previewSampleFile (file);

        if (result.failed())
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not preview the sample:\n\n" + result.getErrorMessage());
    }

    void loadProjectWithConfirmation (const juce::File& file)
    {
        if (! processor.kitHasSamples() && ! processor.patternSetHasSteps())
        {
            finishLoadingProject (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerBrowserPanel> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Current Project?",
            "Loading this Project will replace the complete Kit and Pattern Set.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Project", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingProject (file);
                }));
    }

    void finishLoadingProject (const juce::File& file)
    {
        const auto result = processor.loadProjectFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Project:\n\n" + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }
    }

    void chooseKitLoadLocation()
    {
        auto kitDirectory = processor.getPortableKitsDirectory();
        kitDirectory.createDirectory();
        folderChooser = std::make_unique<juce::FileChooser> (
            "Load SV-Drummer Kit", kitDirectory, "*.svkit", true);

        juce::Component::SafePointer<SVDrummerBrowserPanel> safeThis (this);
        folderChooser->launchAsync (
            juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectFiles,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                const auto file = chooser.getResult();

                if (file.existsAsFile())
                    safeThis->loadKitWithConfirmation (file);
            });
    }

    void loadKitWithConfirmation (const juce::File& file)
    {
        if (! processor.kitHasSamples())
        {
            finishLoadingKit (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerBrowserPanel> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Current Kit?",
            "Loading this Kit will replace all sixteen pads and their settings.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Kit", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingKit (file);
                }));
    }

    void finishLoadingKit (const juce::File& file)
    {
        const auto result = processor.loadKitFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Kit:\n\n" + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }
    }

    void choosePatternLoadLocation()
    {
        auto patternsDirectory = processor.getPortablePatternsDirectory()
                                          .getChildFile ("Patterns");
        patternsDirectory.createDirectory();
        folderChooser = std::make_unique<juce::FileChooser> (
            "Load SV-Drummer Pattern", patternsDirectory,
            "*.svpattern", true);

        juce::Component::SafePointer<SVDrummerBrowserPanel> safeThis (this);
        folderChooser->launchAsync (
            juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectFiles,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                const auto file = chooser.getResult();

                if (file.existsAsFile())
                    safeThis->loadPatternWithConfirmation (file);
            });
    }

    void loadPatternWithConfirmation (const juce::File& file)
    {
        const int patternIndex = processor.getCurrentPatternIndex();

        if (! processor.patternHasSteps (patternIndex))
        {
            finishLoadingPattern (patternIndex, file);
            return;
        }

        juce::Component::SafePointer<SVDrummerBrowserPanel> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Pattern?",
            "Pattern " + juce::String (patternIndex + 1)
                + " already contains steps. Replace it?\n\n"
                + file.getFileNameWithoutExtension(),
            "Replace", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, patternIndex, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingPattern (patternIndex, file);
                }));
    }

    void finishLoadingPattern (int patternIndex, const juce::File& file)
    {
        const auto result = processor.loadPatternIntoSlot (patternIndex, file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Pattern:\n\n" + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }
    }

    void showBrowserMode (SVDrummerAudioProcessor::BrowserMode newMode)
    {
        if (initialised)
            saveUiState();

        mode = newMode;
        processor.setEditorBrowserMode (mode);
        samplesButton.setToggleState (
            mode == SVDrummerAudioProcessor::BrowserMode::samples,
            juce::dontSendNotification);
        kitsButton.setToggleState (
            mode == SVDrummerAudioProcessor::BrowserMode::kits,
            juce::dontSendNotification);
        patternsButton.setToggleState (
            mode == SVDrummerAudioProcessor::BrowserMode::patterns,
            juce::dontSendNotification);
        projectsButton.setToggleState (
            mode == SVDrummerAudioProcessor::BrowserMode::projects,
            juce::dontSendNotification);

        tree.setVisible (true);
        const bool showingSamples =
            mode == SVDrummerAudioProcessor::BrowserMode::samples;
        addFolderButton.setVisible (showingSamples);
        removeFolderButton.setVisible (showingSamples);
        refreshButton.setVisible (true);
        previewButton.setVisible (showingSamples);
        saveButton.setVisible (! showingSamples);
        saveAsButton.setVisible (! showingSamples);
        const bool canBrowseToLoad =
            mode == SVDrummerAudioProcessor::BrowserMode::kits
            || mode == SVDrummerAudioProcessor::BrowserMode::patterns;
        loadButton.setVisible (canBrowseToLoad);
        openFolderButton.setVisible (true);
        const bool showingKits =
            mode == SVDrummerAudioProcessor::BrowserMode::kits;
        embedSamplesLabel.setVisible (showingKits);
        embedSamplesButton.setVisible (showingKits);
        const auto saveTooltip =
            mode == SVDrummerAudioProcessor::BrowserMode::kits
                ? juce::String ("Save the current sixteen-pad setup as a Kit")
          : mode == SVDrummerAudioProcessor::BrowserMode::patterns
                ? juce::String ("Save the currently selected Pattern")
                : juce::String ("Save the complete Kit and Pattern Set as a Project");
        saveButton.setTooltip (saveTooltip);
        saveAsButton.setTooltip (
            mode == SVDrummerAudioProcessor::BrowserMode::kits
                ? juce::String ("Save the current Kit under a new name or location")
          : mode == SVDrummerAudioProcessor::BrowserMode::patterns
                ? juce::String ("Save the selected Pattern under a new name or location")
                : juce::String ("Save the current Project under a new name or location"));
        loadButton.setTooltip (
            mode == SVDrummerAudioProcessor::BrowserMode::kits
                ? juce::String ("Browse to and load an SV-Drummer Kit")
                : juce::String ("Browse to and load a Pattern into the selected slot"));
        refreshSaveState();
        refreshLoadedDisplay();

        updateEmptyLabelText();

        resized();
        refresh (false);
        repaint();
        initialised = true;
    }

    void openCurrentBrowserFolder()
    {
        juce::File folder;

        if (mode == SVDrummerAudioProcessor::BrowserMode::samples)
        {
            folder = tree.getSelectedFolder();

            if (! folder.isDirectory())
                folder = processor.getPortableSamplesDirectory();
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::kits)
        {
            folder = processor.getPortableKitsDirectory();
        }
        else if (mode == SVDrummerAudioProcessor::BrowserMode::patterns)
        {
            folder = processor.getPortablePatternsDirectory();
        }
        else
        {
            folder = processor.getPortableProjectsDirectory();
        }

        if (! folder.isDirectory() && folder.createDirectory().failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "The library folder could not be created:\n\n"
                    + folder.getFullPathName());
            return;
        }

        if (! folder.startAsProcess())
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "The folder could not be opened:\n\n"
                    + folder.getFullPathName());
    }

    void chooseFolder()
    {
        auto initialFolder = processor.getPortableSamplesDirectory();
        initialFolder.createDirectory();

        folderChooser = std::make_unique<juce::FileChooser> (
            "Add a sample-library folder", initialFolder, juce::String(), true);

        folderChooser->launchAsync (
            juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectDirectories,
            [this] (const juce::FileChooser& chooser)
            {
                const auto result = chooser.getResult();

                if (result.isDirectory())
                {
                    const auto saveResult = processor.addBrowserFolder (result);

                    if (saveResult.failed())
                        juce::AlertWindow::showMessageBoxAsync (
                            juce::MessageBoxIconType::WarningIcon,
                            "SV-Drummer Browser Not Saved",
                            saveResult.getErrorMessage());

                    refresh();
                    refreshSaveState();
                }
            });
    }

    void chooseKitSaveLocation (bool saveAs)
    {
        const auto currentFile = processor.getCurrentKitFile();

        if (! saveAs && currentFile != juce::File())
        {
            saveKitFile (currentFile);
            return;
        }

        auto kitDirectory = processor.getPortableKitsDirectory();
        kitDirectory.createDirectory();
        auto initialName = processor.getCurrentKitName();

        if (initialName.isEmpty())
            initialName = "New Kit";

        auto initialFile = saveAs ? juce::File() : currentFile;

        if (initialFile == juce::File())
            initialFile = kitDirectory.getChildFile (
                initialName + ".svkit");

        folderChooser = std::make_unique<juce::FileChooser> (
            "Save SV-Drummer Kit", initialFile, "*.svkit", true);

        folderChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [this] (const juce::FileChooser& chooser)
            {
                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("svkit"))
                    resultFile = resultFile.withFileExtension ("svkit");

                const auto destination =
                    processor.getKitSaveDestination (resultFile);

                if (destination != resultFile
                    && destination.existsAsFile())
                {
                    juce::Component::SafePointer<SVDrummerBrowserPanel>
                        safeThis (this);
                    juce::AlertWindow::showOkCancelBox (
                        juce::MessageBoxIconType::QuestionIcon,
                        "Replace Kit?",
                        "A collected Kit with this name already exists:\n\n"
                            + destination.getFullPathName()
                            + "\n\nReplace it?",
                        "Replace", "Cancel", this,
                        juce::ModalCallbackFunction::create (
                            [safeThis, resultFile] (int result)
                            {
                                if (safeThis != nullptr && result != 0)
                                    safeThis->saveKitFile (resultFile);
                            }));
                    return;
                }

                saveKitFile (resultFile);
            });
    }

    void saveKitFile (const juce::File& file)
    {
        const auto result = processor.saveKitToFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer Kit Not Saved",
                result.getErrorMessage());
            return;
        }

        refresh (false);
        refreshSaveState();
    }

    void choosePatternSaveLocation (bool saveAs)
    {
        const int patternIndex = processor.getCurrentPatternIndex();
        const auto currentFile = processor.getPatternFile (patternIndex);

        if (! saveAs && currentFile != juce::File())
        {
            savePatternFile (patternIndex, currentFile);
            return;
        }

        auto patternsDirectory = processor.getPortablePatternsDirectory()
                                          .getChildFile ("Patterns");
        patternsDirectory.createDirectory();
        const auto genericName = "Pattern "
            + juce::String (patternIndex + 1).paddedLeft ('0', 2);
        auto initialName = processor.getPatternName (patternIndex);

        if (initialName.isEmpty())
            initialName = genericName;

        auto initialFile = saveAs ? juce::File() : currentFile;

        if (initialFile == juce::File())
            initialFile = patternsDirectory.getChildFile (
                initialName + ".svpattern");

        folderChooser = std::make_unique<juce::FileChooser> (
            "Save SV-Drummer Pattern", initialFile, "*.svpattern", true);

        folderChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, patternIndex] (const juce::FileChooser& chooser)
            {
                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("svpattern"))
                    resultFile = resultFile.withFileExtension ("svpattern");

                savePatternFile (patternIndex, resultFile);
            });
    }

    void savePatternFile (int patternIndex, const juce::File& file)
    {
        const auto result = processor.savePatternSlotToFile (
            patternIndex, file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer Pattern Not Saved",
                result.getErrorMessage());
            return;
        }

        refresh (false);
        refreshSaveState();
    }

    void chooseProjectSaveLocation (bool saveAs)
    {
        const auto currentFile = processor.getCurrentProjectFile();

        if (! saveAs && currentFile != juce::File())
        {
            saveProjectFile (currentFile);
            return;
        }

        auto projectsDirectory = processor.getPortableProjectsDirectory();
        projectsDirectory.createDirectory();
        auto initialName = processor.getCurrentProjectName();

        if (initialName.isEmpty())
            initialName = "New Project";

        auto initialFile = saveAs ? juce::File() : currentFile;

        if (initialFile == juce::File())
            initialFile = projectsDirectory.getChildFile (
                initialName + ".svproject");

        folderChooser = std::make_unique<juce::FileChooser> (
            "Save SV-Drummer Project", initialFile, "*.svproject", true);

        folderChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [this] (const juce::FileChooser& chooser)
            {
                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("svproject"))
                    resultFile = resultFile.withFileExtension ("svproject");

                saveProjectFile (resultFile);
            });
    }

    void saveProjectFile (const juce::File& file)
    {
        const auto result = processor.saveProjectToFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer Project Not Saved",
                result.getErrorMessage());
            return;
        }

        refresh (false);
        refreshSaveState();
    }

    void performSave()
    {
        if (onSaveRequested == nullptr)
            return;

        const auto result = onSaveRequested();

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer Not Saved",
                result.getErrorMessage());
        }

        refreshSaveState();
    }

    SVDrummerAudioProcessor& processor;
    std::function<juce::Result()> onSaveRequested;
    std::function<bool()> hasUnsavedChanges;
    std::function<void()> onLoadCompleted;
    SVDrummerIconButton samplesButton {
        "Samples", SVDrummerIconButton::Icon::samples };
    SVDrummerIconButton kitsButton {
        "Kits", SVDrummerIconButton::Icon::kits };
    SVDrummerIconButton patternsButton {
        "Patterns", SVDrummerIconButton::Icon::patterns };
    SVDrummerIconButton projectsButton {
        "Projects", SVDrummerIconButton::Icon::projects };
    SVDrummerIconButton addFolderButton {
        "Add sample folder", SVDrummerIconButton::Icon::add };
    SVDrummerIconButton removeFolderButton {
        "Remove sample folder", SVDrummerIconButton::Icon::remove };
    SVDrummerIconButton refreshButton {
        "Refresh browser", SVDrummerIconButton::Icon::refresh };
    SVDrummerIconButton previewButton {
        "Preview sample", SVDrummerIconButton::Icon::preview };
    SVDrummerIconButton saveButton {
        "Save library item", SVDrummerIconButton::Icon::save };
    SVDrummerIconButton saveAsButton {
        "Save library item as", SVDrummerIconButton::Icon::saveAs };
    SVDrummerIconButton loadButton {
        "Load library item", SVDrummerIconButton::Icon::load };
    SVDrummerIconButton openFolderButton {
        "Open library folder", SVDrummerIconButton::Icon::openFolder };
    juce::TextEditor filterEditor;
    juce::TextButton filterClearButton { "X" };
    juce::Label embedSamplesLabel;
    SVDrummerLedButton embedSamplesButton {
        "Embed samples in Kit saves" };
    SampleBrowserTree tree;
    juce::Label emptyLabel;
    juce::Label currentItemLabel;
    juce::Rectangle<int> browserPanelBounds;
    juce::Rectangle<int> currentInfoPanelBounds;
    std::unique_ptr<juce::FileChooser> folderChooser;
    SVDrummerAudioProcessor::BrowserMode mode =
        SVDrummerAudioProcessor::BrowserMode::samples;
    juce::String appliedFilter;
    bool initialised = false;
};

class SVDrummerPadComponent final : public juce::Component,
                                    public juce::FileDragAndDropTarget,
                                    public juce::DragAndDropTarget
{
public:
    SVDrummerPadComponent (SVDrummerAudioProcessor& owner,
                           int padNumber,
                           std::function<void (int)> settingsCallback,
                           std::function<void (int)> selectionCallback,
                           std::function<void()> loadCompletedCallback,
                           std::function<void (juce::Point<int>,
                                               const juce::String&)>
                               volumeTooltipCallback)
        : processor (owner),
          padIndex (padNumber),
          accent (getPadColour (padNumber)),
          onSettingsRequested (std::move (settingsCallback)),
          onSelectionRequested (std::move (selectionCallback)),
          onLoadCompleted (std::move (loadCompletedCallback)),
          onVolumeAdjusted (std::move (volumeTooltipCallback))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        lastActivityCounter = processor.getPadActivityCounter (padIndex);
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        const bool muted = processor.isPadMuted (padIndex);
        const bool soloed = processor.isPadSoloed (padIndex);
        bool anyPadSoloed = false;

        for (int index = 0;
             index < SVDrummerAudioProcessor::numberOfPads;
             ++index)
        {
            if (processor.isPadSoloed (index))
            {
                anyPadSoloed = true;
                break;
            }
        }

        const bool visuallyMuted = anyPadSoloed ? ! soloed : muted;
        const bool empty = processor.getPadSample (padIndex) == nullptr;
        const auto occupiedAccent = empty ? accent.darker (1.86f) : accent;
        const auto effectiveAccent = visuallyMuted
                                       ? occupiedAccent.withSaturation (0.18f).darker (0.2f)
                                       : occupiedAccent;

        g.setColour (juce::Colour (0xff15181c));
        g.fillRoundedRectangle (bounds, 4.0f);

        if (flashAmount > 0.0f)
        {
            g.setColour (effectiveAccent.withAlpha (0.15f + flashAmount * 0.32f));
            g.fillRoundedRectangle (bounds.reduced (1.0f), 4.0f);
        }

        if (dropHighlight)
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillRoundedRectangle (bounds.reduced (2.0f), 3.0f);
        }

        g.setColour (effectiveAccent.withAlpha (soloed ? 1.0f : 0.82f));
        g.drawRoundedRectangle (bounds.reduced (0.75f), 4.0f, soloed ? 2.0f : 1.2f);

        const auto footer = getFooterBounds().toFloat();
        g.setColour (effectiveAccent.withAlpha (
            visuallyMuted ? 0.22f : 0.82f));
        g.fillRect (footer);

        auto titleRow = getLocalBounds().reduced (7).removeFromTop (22);
        const auto indicatorBounds = getIndicatorBounds().toFloat();
        titleRow.removeFromRight (22);
        titleRow.removeFromRight (4);

        const auto sampleName = processor.getPadDisplayName (padIndex);
        g.setColour (visuallyMuted ? mutedTextColour : textColour);
        g.setFont (juce::jmax (10.0f, static_cast<float> (getHeight()) * 0.095f));
        g.drawText (sampleName, titleRow,
                    juce::Justification::centredLeft, true);

        if (selected)
        {
            g.setColour (effectiveAccent);
            g.fillEllipse (indicatorBounds);
        }
        else
        {
            g.setColour (juce::Colour (0xff15181c));
            g.fillEllipse (indicatorBounds);
        }

        g.setColour (effectiveAccent.withAlpha (selected ? 1.0f : 0.72f));
        g.drawEllipse (indicatorBounds.reduced (0.6f), selected ? 1.5f : 1.1f);
        g.setColour (selected ? juce::Colours::white
                              : mutedTextColour.brighter (0.08f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (juce::String (padIndex + 1), indicatorBounds.toNearestInt(),
                    juce::Justification::centred, false);

        drawWaveform (g, effectiveAccent);
        drawVolumeBar (g, effectiveAccent);
        drawFooter (g, footer, muted, soloed);
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        auditioning = false;

        if (event.mods.isRightButtonDown())
        {
            showPadMenu();
            return;
        }

        const auto point = event.getPosition();

        if (getIndicatorBounds().contains (point))
        {
            if (onSelectionRequested)
                onSelectionRequested (padIndex);

            return;
        }

        if (noteBounds.contains (point))
        {
            showNoteMenu();
            return;
        }

        if (muteBounds.contains (point))
        {
            processor.setPadMuted (padIndex, ! processor.isPadMuted (padIndex));
            repaint();
            return;
        }

        if (soloBounds.contains (point))
        {
            processor.setPadSoloed (padIndex, ! processor.isPadSoloed (padIndex));
            repaint();
            return;
        }

        if (settingsBounds.contains (point))
        {
            if (onSettingsRequested)
                onSettingsRequested (padIndex);
            return;
        }

        auditioning = true;
        processor.triggerPadFromInterface (padIndex, 1.0f);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (auditioning)
        {
            processor.releasePadFromInterface (padIndex);
            auditioning = false;
        }
    }

    void mouseWheelMove (const juce::MouseEvent& event,
                         const juce::MouseWheelDetails& wheel) override
    {
        if (wheel.deltaY == 0.0f)
        {
            juce::Component::mouseWheelMove (event, wheel);
            return;
        }

        if (noteBounds.contains (event.getPosition()))
        {
            processor.setPadMidiNote (
                padIndex,
                processor.getPadMidiNote (padIndex)
                    + (wheel.deltaY > 0.0f ? 1 : -1));
        }
        else
        {
            const float wheelStep = event.mods.isShiftDown() ? 0.1f : 0.5f;
            processor.setPadVolumeDb (
                padIndex,
                processor.getPadVolumeDb (padIndex)
                    + (wheel.deltaY > 0.0f ? wheelStep : -wheelStep));

            if (onVolumeAdjusted)
                onVolumeAdjusted (
                    event.getScreenPosition(),
                    juce::String (processor.getPadVolumeDb (padIndex), 1)
                        + " dB");
        }

        repaint();
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() > 0 && isSupportedPath (files[0]);
    }

    void fileDragEnter (const juce::StringArray&, int, int) override
    {
        dropHighlight = true;
        repaint();
    }

    void fileDragExit (const juce::StringArray&) override
    {
        dropHighlight = false;
        repaint();
    }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropHighlight = false;

        if (files.size() > 0)
            loadFile (juce::File (files[0]));
    }

    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        return isSupportedPath (details.description.toString());
    }

    void itemDragEnter (const SourceDetails&) override
    {
        dropHighlight = true;
        repaint();
    }

    void itemDragExit (const SourceDetails&) override
    {
        dropHighlight = false;
        repaint();
    }

    void itemDropped (const SourceDetails& details) override
    {
        dropHighlight = false;
        loadFile (juce::File (details.description.toString()));
    }

    void refreshAnimation()
    {
        const auto currentCounter = processor.getPadActivityCounter (padIndex);

        if (currentCounter != lastActivityCounter)
        {
            lastActivityCounter = currentCounter;
            flashAmount = 1.0f;
        }
        else
        {
            flashAmount = juce::jmax (0.0f, flashAmount - 0.12f);
        }

        repaint();
    }

    void setSelected (bool shouldBeSelected)
    {
        if (selected != shouldBeSelected)
        {
            selected = shouldBeSelected;
            repaint();
        }
    }

private:
    void showPadMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Clear");
        menu.addItem (2, "Copy");
        menu.addItem (3, "Paste", processor.canPastePad());

        juce::Component::SafePointer<SVDrummerPadComponent> safeThis (this);
        menu.showMenuAsync (
            juce::PopupMenu::Options().withTargetComponent (this),
            [safeThis] (int result)
            {
                if (safeThis == nullptr || result == 0)
                    return;

                if (result == 1)
                {
                    safeThis->clearPadWithConfirmation();
                }
                else if (result == 2)
                {
                    safeThis->processor.copyPad (safeThis->padIndex);
                }
                else if (result == 3)
                {
                    safeThis->processor.pastePad (safeThis->padIndex);

                    if (safeThis->onLoadCompleted)
                        safeThis->onLoadCompleted();

                    safeThis->repaint();
                }
            });
    }

    void clearPadWithConfirmation()
    {
        juce::Component::SafePointer<SVDrummerPadComponent> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Clear Drum Pad?",
            "Clear Pad " + juce::String (padIndex + 1)
                + " and reset its sample assignment and all settings to default?\n\n"
                  "The original audio file will not be deleted.",
            "Clear", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis] (int result)
                {
                    if (safeThis == nullptr || result == 0)
                        return;

                    safeThis->processor.resetPadToDefault (safeThis->padIndex);

                    if (safeThis->onLoadCompleted)
                        safeThis->onLoadCompleted();

                    safeThis->repaint();
                }));
    }

    juce::Rectangle<int> getIndicatorBounds() const
    {
        auto titleRow = getLocalBounds().reduced (7).removeFromTop (22);
        return titleRow.removeFromRight (22).withSizeKeepingCentre (20, 20);
    }

    juce::Rectangle<int> getFooterBounds()
    {
        return getLocalBounds().removeFromBottom (juce::jmax (22, getHeight() / 5));
    }

    void drawWaveform (juce::Graphics& g, juce::Colour colour)
    {
        const auto sample = processor.getPadSample (padIndex);
        auto waveformBounds = getLocalBounds().reduced (7);
        waveformBounds.removeFromTop (22);
        waveformBounds.removeFromBottom (getFooterBounds().getHeight() - 4);
        waveformBounds.removeFromRight (8);

        if (sample == nullptr || sample->waveform.empty())
        {
            g.setColour (mutedTextColour.withAlpha (0.55f));
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText ("DROP SAMPLE", waveformBounds,
                        juce::Justification::centred, false);
            return;
        }

        const float middle = static_cast<float> (waveformBounds.getCentreY());
        const float halfHeight = static_cast<float> (waveformBounds.getHeight()) * 0.45f;
        const float left = static_cast<float> (waveformBounds.getX());
        const float width = static_cast<float> (waveformBounds.getWidth());
        const int points = static_cast<int> (sample->waveform.size());
        const int columns = juce::jmax (1, juce::jmin (waveformBounds.getWidth(), points));

        g.setColour (colour.withAlpha (0.94f));

        for (int column = 0; column < columns; ++column)
        {
            const int firstPoint = column * points / columns;
            const int lastPoint = juce::jmax (
                firstPoint + 1, (column + 1) * points / columns);
            float minimum = 1.0f;
            float maximum = -1.0f;

            for (int point = firstPoint; point < juce::jmin (points, lastPoint); ++point)
            {
                const auto range = sample->waveform[static_cast<std::size_t> (point)];
                minimum = juce::jmin (minimum, range.getStart());
                maximum = juce::jmax (maximum, range.getEnd());
            }

            const float x = left + width * static_cast<float> (column)
                                   / static_cast<float> (juce::jmax (1, columns - 1));
            g.drawVerticalLine (juce::roundToInt (x),
                                middle - maximum * halfHeight,
                                middle - minimum * halfHeight);
        }

        g.setColour (colour.withAlpha (0.18f));
        g.drawHorizontalLine (static_cast<int> (middle),
                              static_cast<float> (waveformBounds.getX()),
                              static_cast<float> (waveformBounds.getRight()));
    }

    void drawVolumeBar (juce::Graphics& g, juce::Colour colour)
    {
        auto trackArea = getLocalBounds().toFloat().reduced (5.0f);
        trackArea.removeFromTop (28.0f);
        trackArea.removeFromBottom (
            static_cast<float> (getFooterBounds().getHeight()) + 1.0f);
        auto track = trackArea.removeFromRight (4.0f);

        if (track.getHeight() <= 0.0f)
            return;

        g.setColour (juce::Colours::black.withAlpha (0.58f));
        g.fillRect (track);
        g.setColour (juce::Colours::white.withAlpha (0.48f));
        g.drawRect (track, 1.0f);

        const float proportion = juce::jmap (
            juce::jlimit (-60.0f, 6.0f,
                          processor.getPadVolumeDb (padIndex)),
            -60.0f, 6.0f, 0.0f, 1.0f);
        auto current = track;
        current.removeFromTop (current.getHeight() * (1.0f - proportion));
        g.setColour (colour.brighter (0.28f).withAlpha (0.96f));
        g.fillRect (current.reduced (0.75f, 0.75f));
    }

    void drawFooter (juce::Graphics& g,
                     juce::Rectangle<float> footer,
                     bool muted,
                     bool soloed)
    {
        auto footerInt = footer.toNearestInt();
        noteBounds = footerInt.removeFromLeft (footerInt.getWidth() * 52 / 100);
        muteBounds = footerInt.removeFromLeft (footerInt.getWidth() * 31 / 100);
        soloBounds = footerInt.removeFromLeft (footerInt.getWidth() / 2);
        settingsBounds = footerInt;

        g.setColour (juce::Colours::black.withAlpha (0.30f));
        g.drawVerticalLine (noteBounds.getRight(), footer.getY(), footer.getBottom());
        g.drawVerticalLine (muteBounds.getRight(), footer.getY(), footer.getBottom());
        g.drawVerticalLine (soloBounds.getRight(), footer.getY(), footer.getBottom());

        g.setFont (juce::FontOptions (
            juce::jmax (10.5f, footer.getHeight() * 0.44f), juce::Font::bold));
        g.setColour (juce::Colours::white.withAlpha (0.94f));
        g.drawText (midiNoteDescription (processor.getPadMidiNote (padIndex)),
                    noteBounds.reduced (3, 0), juce::Justification::centred, true);

        g.setColour (muted ? juce::Colours::white : juce::Colours::white.withAlpha (0.62f));
        g.drawText ("M", muteBounds, juce::Justification::centred, false);
        g.setColour (soloed ? juce::Colours::white : juce::Colours::white.withAlpha (0.62f));
        g.drawText ("S", soloBounds, juce::Justification::centred, false);

        drawCog (g, settingsBounds.toFloat());
    }

    void drawCog (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        const auto centre = bounds.getCentre();
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.26f;
        g.setColour (juce::Colours::white.withAlpha (0.72f));
        g.drawEllipse (centre.x - radius, centre.y - radius,
                       radius * 2.0f, radius * 2.0f, 1.5f);
        g.fillEllipse (centre.x - 1.8f, centre.y - 1.8f, 3.6f, 3.6f);

        for (int tooth = 0; tooth < 8; ++tooth)
        {
            const float angle = juce::MathConstants<float>::twoPi
                              * static_cast<float> (tooth) / 8.0f;
            g.drawLine (centre.x + std::sin (angle) * radius,
                        centre.y - std::cos (angle) * radius,
                        centre.x + std::sin (angle) * radius * 1.38f,
                        centre.y - std::cos (angle) * radius * 1.38f,
                        1.4f);
        }
    }

    void showNoteMenu()
    {
        juce::PopupMenu menu;
        const int currentNote = processor.getPadMidiNote (padIndex);

        for (int group = 0; group < 11; ++group)
        {
            juce::PopupMenu octaveMenu;
            const int firstNote = group * 12;
            const int lastNote = juce::jmin (127, firstNote + 11);

            for (int note = firstNote; note <= lastNote; ++note)
                octaveMenu.addItem (note + 1, midiNoteDescription (note),
                                    true, note == currentNote);

            menu.addSubMenu ("Notes " + juce::String (firstNote)
                                 + "-" + juce::String (lastNote),
                             octaveMenu);
        }

        juce::Component::SafePointer<SVDrummerPadComponent> safeThis (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                            [safeThis] (int result)
                            {
                                if (safeThis != nullptr && result > 0)
                                {
                                    safeThis->processor.setPadMidiNote (
                                        safeThis->padIndex, result - 1);
                                    safeThis->repaint();
                                }
                            });
    }

    void loadFile (const juce::File& file)
    {
        if (SVDrummerAudioProcessor::isSupportedProjectFile (file))
        {
            loadProjectWithConfirmation (file);
            return;
        }

        if (SVDrummerAudioProcessor::isSupportedKitFile (file))
        {
            loadKitWithConfirmation (file);
            return;
        }

        const auto result = processor.loadSampleIntoPad (padIndex, file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the sample:\n\n" + result.getErrorMessage());
        }

        repaint();
    }

    void loadProjectWithConfirmation (const juce::File& file)
    {
        if (! processor.kitHasSamples() && ! processor.patternSetHasSteps())
        {
            finishLoadingProject (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerPadComponent> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Current Project?",
            "Loading this Project will replace the complete Kit and Pattern Set.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Project", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingProject (file);
                }));
    }

    void finishLoadingProject (const juce::File& file)
    {
        const auto result = processor.loadProjectFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Project:\n\n" + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }

        repaint();
    }

    void loadKitWithConfirmation (const juce::File& file)
    {
        if (! processor.kitHasSamples())
        {
            finishLoadingKit (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerPadComponent> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Current Kit?",
            "Loading this kit will replace all sixteen pads and their settings.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Kit", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingKit (file);
                }));
    }

    void finishLoadingKit (const juce::File& file)
    {
        const auto result = processor.loadKitFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the kit:\n\n" + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }

        repaint();
    }

    SVDrummerAudioProcessor& processor;
    int padIndex = 0;
    juce::Colour accent;
    std::function<void (int)> onSettingsRequested;
    std::function<void (int)> onSelectionRequested;
    std::function<void()> onLoadCompleted;
    std::function<void (juce::Point<int>, const juce::String&)>
        onVolumeAdjusted;
    juce::Rectangle<int> noteBounds;
    juce::Rectangle<int> muteBounds;
    juce::Rectangle<int> soloBounds;
    juce::Rectangle<int> settingsBounds;
    std::uint64_t lastActivityCounter = 0;
    float flashAmount = 0.0f;
    bool auditioning = false;
    bool dropHighlight = false;
    bool selected = false;
};

class SVDrummerTransientTooltip final : public juce::Component
{
public:
    SVDrummerTransientTooltip()
    {
        setInterceptsMouseClicks (false, false);
        setAlwaysOnTop (true);
    }

    void setMessage (const juce::String& newMessage, float newFontHeight)
    {
        message = newMessage;
        fontHeight = newFontHeight;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0xff202327).withAlpha (0.97f));
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.34f));
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.96f));
        g.setFont (juce::FontOptions (fontHeight, juce::Font::bold));
        g.drawText (message, getLocalBounds().reduced (7, 1),
                    juce::Justification::centred, false);
    }

private:
    juce::String message;
    float fontHeight = 12.0f;
};

class SVDrummerWaveformEditor final : public juce::Component
{
    enum class Marker
    {
        none,
        sampleStart,
        sampleEnd,
        loopStart,
        loopEnd
    };

public:
    explicit SVDrummerWaveformEditor (SVDrummerAudioProcessor& owner)
        : processor (owner)
    {
    }

    void setPadIndex (int newPadIndex)
    {
        const int newIndex = juce::jlimit (
            0, SVDrummerAudioProcessor::numberOfPads - 1, newPadIndex);

        if (padIndex != newIndex)
        {
            padIndex = newIndex;
            resetView();
            displayedSample.reset();
        }

        repaint();
    }

    void setMarkerHeaderLeftInset (float inset)
    {
        markerHeaderLeftInset = juce::jmax (0.0f, inset);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (raisedPanelColour);
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (lineColour);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);

        const float sampleStart = markerPosition (Marker::sampleStart);
        const float sampleEnd = markerPosition (Marker::sampleEnd);
        const bool loopEnabled = processor.isPadLoopEnabled (padIndex);
        const float loopStart = markerPosition (Marker::loopStart);
        const float loopEnd = markerPosition (Marker::loopEnd);
        const auto drawMarkerSetting = [&] (Marker marker,
                                             const juce::String& label,
                                             juce::Colour colour,
                                             bool enabled)
        {
            const auto settingBounds = markerSettingBounds (marker);
            auto labelBounds = settingBounds;
            auto valueBounds = markerValueBounds (marker);
            labelBounds.setRight (valueBounds.getX() - 4.0f);

            g.setColour (enabled ? colour : mutedTextColour.darker (0.20f));
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (label, labelBounds.toNearestInt(),
                        juce::Justification::centredRight, false);
            g.setColour (raisedPanelColour.darker (0.24f));
            g.fillRoundedRectangle (valueBounds, 2.5f);
            g.setColour ((enabled ? colour : mutedTextColour).withAlpha (0.72f));
            g.drawRoundedRectangle (valueBounds.reduced (0.5f), 2.5f, 1.0f);
            g.setColour (enabled ? textColour : mutedTextColour.darker (0.16f));
            g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            g.drawText (juce::String (markerSamplePosition (marker)),
                        valueBounds.toNearestInt(),
                        juce::Justification::centred, false);
        };

        drawMarkerSetting (Marker::sampleStart, "START", trimMarkerColour, true);
        drawMarkerSetting (Marker::sampleEnd, "END", trimMarkerColour, true);
        drawMarkerSetting (Marker::loopStart, "L-START", loopMarkerColour,
                           loopEnabled);
        drawMarkerSetting (Marker::loopEnd, "L-END", loopMarkerColour,
                           loopEnabled);

        const auto waveformBounds = getWaveformBounds();
        const auto overviewBounds = getOverviewBounds();
        const auto sample = processor.getPadSample (padIndex);

        if (sample != displayedSample)
        {
            displayedSample = sample;
            resetView();
        }

        if (sample == nullptr || sample->waveform.empty() || waveformBounds.isEmpty())
        {
            g.setColour (mutedTextColour);
            g.setFont (12.0f);
            g.drawText ("NO SAMPLE LOADED", waveformBounds,
                        juce::Justification::centred);
            return;
        }

        const auto accent = getPadColour (padIndex);
        const float visibleSelectionStart = juce::jmax (viewStart, sampleStart);
        const float visibleSelectionEnd = juce::jmin (viewEnd, sampleEnd);

        if (visibleSelectionEnd > visibleSelectionStart)
        {
            const float selectedStartX = samplePositionToX (
                visibleSelectionStart, waveformBounds);
            const float selectedEndX = samplePositionToX (
                visibleSelectionEnd, waveformBounds);
            g.setColour (accent.withAlpha (0.09f));
            g.fillRect (juce::Rectangle<float> (
                selectedStartX, waveformBounds.getY(),
                juce::jmax (0.0f, selectedEndX - selectedStartX),
                waveformBounds.getHeight()));
        }

        if (loopEnabled)
        {
            const float visibleLoopStart = juce::jmax (viewStart, loopStart);
            const float visibleLoopEnd = juce::jmin (viewEnd, loopEnd);

            if (visibleLoopEnd > visibleLoopStart)
            {
                const float loopStartX = samplePositionToX (
                    visibleLoopStart, waveformBounds);
                const float loopEndX = samplePositionToX (
                    visibleLoopEnd, waveformBounds);
                const auto loopArea = juce::Rectangle<float> (
                    loopStartX, waveformBounds.getY(),
                    juce::jmax (0.0f, loopEndX - loopStartX),
                    waveformBounds.getHeight());
                g.setColour (loopMarkerColour.withAlpha (0.10f));
                g.fillRect (loopArea);
                g.setColour (loopMarkerColour.withAlpha (0.54f));
                g.drawHorizontalLine (
                    juce::roundToInt (waveformBounds.getY() + 1.0f),
                    loopArea.getX(), loopArea.getRight());
            }
        }

        g.setColour (lineColour.withAlpha (0.34f));

        for (int guide = 1; guide < 4; ++guide)
        {
            const float x = waveformBounds.getX()
                          + waveformBounds.getWidth() * static_cast<float> (guide) / 4.0f;
            g.drawVerticalLine (juce::roundToInt (x),
                                waveformBounds.getY(), waveformBounds.getBottom());
        }

        drawFilledWaveform (g, *sample, waveformBounds,
                            viewStart, viewEnd, accent, 0.42f, 0.94f);

        g.setColour (backgroundColour.withAlpha (0.58f));

        if (sampleStart > viewStart)
            g.fillRect (waveformBounds.withRight (
                juce::jmin (waveformBounds.getRight(),
                            samplePositionToX (sampleStart, waveformBounds))));

        if (sampleEnd < viewEnd)
            g.fillRect (waveformBounds.withLeft (
                juce::jmax (waveformBounds.getX(),
                            samplePositionToX (sampleEnd, waveformBounds))));

        g.setColour (juce::Colours::white.withAlpha (0.42f));
        g.drawLine (waveformBounds.getX(), waveformBounds.getCentreY(),
                    waveformBounds.getRight(), waveformBounds.getCentreY(),
                    1.15f);

        drawAmplitudeEnvelope (g, *sample, waveformBounds,
                               sampleStart, sampleEnd, accent);

        const auto drawMarker = [&] (Marker marker,
                                     const juce::String& text,
                                     juce::Colour markerColour)
        {
            const float samplePosition = markerPosition (marker);

            if (samplePosition < viewStart || samplePosition > viewEnd)
                return;

            const float markerX = samplePositionToX (samplePosition, waveformBounds);
            const auto flag = markerFlagBounds (marker);
            g.setColour (markerColour);
            g.drawVerticalLine (juce::roundToInt (markerX),
                                waveformBounds.getY(), waveformBounds.getBottom());
            g.fillRoundedRectangle (flag, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.96f));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText (text, flag, juce::Justification::centred);
        };

        drawMarker (Marker::sampleStart, "S", trimMarkerColour);
        drawMarker (Marker::sampleEnd, "E", trimMarkerColour);

        if (loopEnabled)
        {
            drawMarker (Marker::loopStart, "LS", loopMarkerColour);
            drawMarker (Marker::loopEnd, "LE", loopMarkerColour);
        }

        g.setColour (backgroundColour.darker (0.18f));
        g.fillRoundedRectangle (overviewBounds, 2.0f);
        g.setColour (lineColour.withAlpha (0.64f));
        g.drawRoundedRectangle (overviewBounds.reduced (0.5f), 2.0f, 1.0f);
        drawFilledWaveform (g, *sample, overviewBounds.reduced (2.0f),
                            0.0f, 1.0f,
                            mutedTextColour.brighter (0.15f), 0.35f, 0.62f);

        const auto viewport = getViewportBounds();
        g.setColour (accent.withAlpha (0.12f));
        g.fillRect (viewport);
        g.setColour (accent.withAlpha (0.92f));
        g.drawRect (viewport, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.46f));
        g.drawLine (overviewBounds.getX(), overviewBounds.getCentreY(),
                    overviewBounds.getRight(), overviewBounds.getCentreY(),
                    1.0f);

        constexpr float handleWidth = 3.0f;
        const auto leftHandle = juce::Rectangle<float> (
            viewport.getX() - handleWidth * 0.5f,
            overviewBounds.getY(), handleWidth, overviewBounds.getHeight());
        const auto rightHandle = juce::Rectangle<float> (
            viewport.getRight() - handleWidth * 0.5f,
            overviewBounds.getY(), handleWidth, overviewBounds.getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.72f));
        g.fillRoundedRectangle (leftHandle, 1.0f);
        g.fillRoundedRectangle (rightHandle, 1.0f);
    }

    void mouseMove (const juce::MouseEvent& event) override
    {
        if (processor.getPadSample (padIndex) == nullptr)
        {
            setMouseCursor (juce::MouseCursor::NormalCursor);
            return;
        }

        if (markerValueAt (event.position) != Marker::none)
        {
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            return;
        }

        if (getOverviewBounds().contains (event.position))
        {
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            return;
        }

        if (getWaveformBounds().contains (event.position))
        {
            setMouseCursor (markerAt (event.position) != Marker::none
                                ? juce::MouseCursor::LeftRightResizeCursor
                                : juce::MouseCursor::PointingHandCursor);
            return;
        }

        setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        auditioning = false;

        if (processor.getPadSample (padIndex) == nullptr
            || ! event.mods.isLeftButtonDown())
            return;

        const auto overview = getOverviewBounds();

        if (overview.contains (event.position))
        {
            draggingMarker = false;
            activeMarker = Marker::none;
            draggingOverview = true;
            const auto overviewContent = getOverviewContentBounds();

            const float relativeMouse = juce::jlimit (
                0.0f, 1.0f,
                (event.position.x - overviewContent.getX())
                    / overviewContent.getWidth());
            const float viewLength = viewEnd - viewStart;

            if (getViewportBounds().contains (event.position))
            {
                overviewDragOffset = relativeMouse - viewStart;
            }
            else
            {
                overviewDragOffset = viewLength * 0.5f;
                moveViewToOverviewPosition (relativeMouse);
            }

            repaint();
            return;
        }

        const auto bounds = getWaveformBounds();

        if (! bounds.contains (event.position))
            return;

        if (event.getNumberOfClicks() > 1)
            return;

        activeMarker = markerAt (event.position);

        if (activeMarker != Marker::none)
        {
            draggingMarker = true;
            updateMarker (event.position.x);
        }
        else
        {
            draggingMarker = false;
            auditioning = true;
            processor.triggerPadFromInterface (padIndex, 1.0f);
        }
    }

    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (draggingOverview)
        {
            const auto overview = getOverviewContentBounds();
            const float relativeMouse = juce::jlimit (
                0.0f, 1.0f,
                (event.position.x - overview.getX()) / overview.getWidth());
            moveViewToOverviewPosition (relativeMouse);
        }
        else if (draggingMarker)
            updateMarker (event.position.x);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (auditioning)
            processor.releasePadFromInterface (padIndex);

        auditioning = false;
        draggingMarker = false;
        draggingOverview = false;
        activeMarker = Marker::none;
    }

    void mouseWheelMove (const juce::MouseEvent& event,
                         const juce::MouseWheelDetails& wheel) override
    {
        const auto waveformBounds = getWaveformBounds();

        if (processor.getPadSample (padIndex) != nullptr
            && waveformBounds.contains (event.position)
            && std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
        {
            float horizontalMovement = wheel.deltaX;

            if (wheel.isReversed)
                horizontalMovement = -horizontalMovement;

            const float viewLength = viewEnd - viewStart;

            if (viewLength < 0.995f && horizontalMovement != 0.0f)
            {
                const float direction = horizontalMovement < 0.0f
                                          ? 1.0f : -1.0f;
                const float nudge = juce::jmax (0.0025f,
                                                viewLength * 0.06f);
                viewStart = juce::jlimit (0.0f, 1.0f - viewLength,
                                          viewStart + direction * nudge);
                viewEnd = viewStart + viewLength;
                repaint();
            }

            return;
        }

        const auto valueMarker = markerValueAt (event.position);

        if (valueMarker != Marker::none && wheel.deltaY != 0.0f)
        {
            nudgeMarker (valueMarker, wheel.deltaY > 0.0f ? 1 : -1);
            repaint();
            return;
        }

        const auto bounds = waveformBounds;

        if (processor.getPadSample (padIndex) == nullptr
            || wheel.deltaY == 0.0f
            || ! bounds.contains (event.position))
        {
            juce::Component::mouseWheelMove (event, wheel);
            return;
        }

        const float oldLength = viewEnd - viewStart;
        const float newLength = juce::jlimit (
            minimumViewLength, 1.0f,
            oldLength * (wheel.deltaY > 0.0f ? 0.80f : 1.25f));
        const float relativeMouse = juce::jlimit (
            0.0f, 1.0f,
            (event.position.x - bounds.getX()) / bounds.getWidth());
        const float anchor = viewStart + oldLength * relativeMouse;
        viewStart = juce::jlimit (
            0.0f, 1.0f - newLength, anchor - newLength * relativeMouse);
        viewEnd = viewStart + newLength;

        if (newLength > 0.995f)
            resetView();

        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& event) override
    {
        if (! getWaveformBounds().contains (event.position)
            && ! getOverviewBounds().contains (event.position))
            return;

        processor.resetPadSampleMarkers (padIndex);
        resetView();
        repaint();
    }

private:
    juce::Rectangle<float> getMarkerHeaderBounds() const
    {
        auto area = getLocalBounds().toFloat().reduced (8.0f);
        auto header = area.removeFromTop (markerHeaderHeight);
        header.translate (0.0f, -3.0f);
        header.removeFromLeft (juce::jmin (
            markerHeaderLeftInset,
            juce::jmax (0.0f, header.getWidth() - 420.0f)));
        return header;
    }

    juce::Rectangle<float> markerSettingBounds (Marker marker) const
    {
        const int index = marker == Marker::sampleStart ? 0
                        : marker == Marker::sampleEnd ? 1
                        : marker == Marker::loopStart ? 2 : 3;
        const auto header = getMarkerHeaderBounds();
        const float settingWidth = header.getWidth() * 0.25f;
        return { header.getX() + settingWidth * static_cast<float> (index),
                 header.getY(), settingWidth, header.getHeight() };
    }

    juce::Rectangle<float> markerValueBounds (Marker marker) const
    {
        auto setting = markerSettingBounds (marker).reduced (3.0f, 2.0f);
        const float valueWidth = juce::jlimit (
            74.0f, 108.0f, setting.getWidth() * 0.52f);
        return setting.removeFromRight (valueWidth);
    }

    juce::Rectangle<float> getWaveformBounds() const
    {
        auto area = getLocalBounds().toFloat().reduced (8.0f);
        area.removeFromTop (markerHeaderHeight + 2.0f);
        area.removeFromBottom (overviewHeight + overviewGap);
        return area;
    }

    juce::Rectangle<float> getOverviewBounds() const
    {
        auto area = getLocalBounds().toFloat().reduced (8.0f);
        area.removeFromTop (markerHeaderHeight + 2.0f);
        return area.removeFromBottom (overviewHeight);
    }

    juce::Rectangle<float> getOverviewContentBounds() const
    {
        return getOverviewBounds().reduced (2.0f);
    }

    juce::Rectangle<float> getViewportBounds() const
    {
        const auto overview = getOverviewContentBounds();
        return { overview.getX() + overview.getWidth() * viewStart,
                 overview.getY(),
                 overview.getWidth() * (viewEnd - viewStart),
                 overview.getHeight() };
    }

    static void drawFilledWaveform (
        juce::Graphics& g,
        const SVDrummerAudioProcessor::SampleData& sample,
        juce::Rectangle<float> bounds,
        float normalisedStart,
        float normalisedEnd,
        juce::Colour colour,
        float fillAlpha,
        float lineAlpha)
    {
        const auto& audio = sample.audio;
        const int sampleCount = audio.getNumSamples();
        const int channelCount = audio.getNumChannels();

        if (sampleCount <= 0 || channelCount <= 0 || bounds.isEmpty())
            return;

        const float start = juce::jlimit (0.0f, 1.0f, normalisedStart);
        const float end = juce::jlimit (start, 1.0f, normalisedEnd);
        const int pointCount = juce::jmax (
            2, juce::roundToInt (bounds.getWidth() * 2.0f));
        const float centreY = bounds.getCentreY();
        const float halfHeight = bounds.getHeight() * 0.46f;

        juce::Path fillPath;
        juce::Path linePath;
        float finalX = bounds.getX();

        for (int point = 0; point < pointCount; ++point)
        {
            const float position = static_cast<float> (point)
                                 / static_cast<float> (pointCount - 1);
            const double sourcePosition = static_cast<double> (
                start + (end - start) * position)
                * static_cast<double> (sampleCount - 1);
            const int firstSample = juce::jlimit (
                0, sampleCount - 1,
                static_cast<int> (std::floor (sourcePosition)));
            const int secondSample = juce::jmin (sampleCount - 1,
                                                 firstSample + 1);
            const float fraction = static_cast<float> (
                sourcePosition - static_cast<double> (firstSample));
            float value = 0.0f;

            for (int channel = 0; channel < channelCount; ++channel)
            {
                value += juce::jmap (
                    fraction,
                    audio.getSample (channel, firstSample),
                    audio.getSample (channel, secondSample));
            }

            value = juce::jlimit (
                -1.0f, 1.0f, value / static_cast<float> (channelCount));
            const float x = bounds.getX() + bounds.getWidth() * position;
            const float y = centreY - value * halfHeight;

            if (point == 0)
            {
                fillPath.startNewSubPath (x, centreY);
                fillPath.lineTo (x, y);
                linePath.startNewSubPath (x, y);
            }
            else
            {
                fillPath.lineTo (x, y);
                linePath.lineTo (x, y);
            }

            finalX = x;
        }

        fillPath.lineTo (finalX, centreY);
        fillPath.closeSubPath();

        g.setColour (colour.withAlpha (fillAlpha));
        g.fillPath (fillPath);
        g.setColour (colour.withAlpha (lineAlpha));
        g.strokePath (linePath, juce::PathStrokeType (1.0f));
    }

    void drawAmplitudeEnvelope (
        juce::Graphics& g,
        const SVDrummerAudioProcessor::SampleData& sample,
        juce::Rectangle<float> bounds,
        float normalisedStart,
        float normalisedEnd,
        juce::Colour accent) const
    {
        const float rangeLength = juce::jmax (
            1.0f / static_cast<float> (
                juce::jmax (1, sample.audio.getNumSamples() - 1)),
            normalisedEnd - normalisedStart);
        const double sourceSamples = rangeLength
                                   * static_cast<double> (
                                         juce::jmax (1, sample.audio.getNumSamples() - 1));
        const double tuneRatio = std::pow (
            2.0, static_cast<double> (
                     processor.getPadTuneSemitones (padIndex)) / 12.0);
        const double durationMs = sourceSamples
                                / juce::jmax (1.0, sample.sourceSampleRate * tuneRatio)
                                * 1000.0;
        const double attackMs = processor.getPadAmpAttackMs (padIndex);
        const float attackCurve = juce::jlimit (
            -1.0f, 1.0f, processor.getPadAmpCurve (padIndex));
        const float decayCurve = juce::jlimit (
            -1.0f, 1.0f, processor.getPadAmpDecayCurve (padIndex));
        const float releaseCurve = juce::jlimit (
            -1.0f, 1.0f, processor.getPadAmpReleaseCurve (padIndex));
        const double decayMs = processor.getPadAmpDecayMs (padIndex);
        const double releaseMs = processor.getPadAmpReleaseMs (padIndex);
        const float sustain = juce::jlimit (
            0.0f, 1.0f, processor.getPadAmpSustain (padIndex));
        const float attackEnd = juce::jlimit (
            0.0f, 1.0f,
            static_cast<float> (attackMs / juce::jmax (1.0, durationMs)));
        const float decayEnd = juce::jlimit (
            attackEnd, 1.0f,
            attackEnd + static_cast<float> (
                decayMs / juce::jmax (1.0, durationMs)));
        const float releaseStart = juce::jlimit (
            decayEnd, 1.0f,
            juce::jmax (decayEnd,
                        1.0f - static_cast<float> (
                            releaseMs / juce::jmax (1.0, durationMs))));
        const auto envelopePosition = [normalisedStart, rangeLength] (float phase)
        {
            return normalisedStart + rangeLength * phase;
        };
        const auto envelopePoint = [this, bounds, &envelopePosition] (
            float phase, float level)
        {
            constexpr float verticalPadding = 6.0f;
            return juce::Point<float> (
                samplePositionToX (envelopePosition (phase), bounds),
                bounds.getBottom() - verticalPadding
                    - juce::jlimit (0.0f, 1.0f, level)
                        * (bounds.getHeight() - verticalPadding * 2.0f));
        };

        const auto startPoint = envelopePoint (
            0.0f, attackMs > 0.0 ? 0.0f : 1.0f);
        const auto attackPoint = envelopePoint (attackEnd, 1.0f);
        const auto decayPoint = envelopePoint (decayEnd, sustain);
        const auto sustainPoint = envelopePoint (releaseStart, sustain);
        const auto releasePoint = envelopePoint (1.0f, 0.0f);
        juce::Path envelope;
        envelope.startNewSubPath (startPoint);

        if (attackMs > 0.0 && attackEnd > 0.0f)
        {
            constexpr int curveSegments = 40;

            for (int segment = 1; segment <= curveSegments; ++segment)
            {
                const float phase = static_cast<float> (segment)
                                  / static_cast<float> (curveSegments);
                envelope.lineTo (envelopePoint (
                    attackEnd * phase,
                    shapeAttackPhase (phase, attackCurve)));
            }
        }
        else
        {
            envelope.lineTo (attackPoint);
        }

        if (decayMs > 0.0 && decayEnd > attackEnd)
        {
            constexpr int curveSegments = 40;

            for (int segment = 1; segment <= curveSegments; ++segment)
            {
                const float phase = static_cast<float> (segment)
                                  / static_cast<float> (curveSegments);
                const float linearLevel = 1.0f
                                        + (sustain - 1.0f) * phase;
                envelope.lineTo (envelopePoint (
                    attackEnd + (decayEnd - attackEnd) * phase,
                    shapeDecayLevel (linearLevel, sustain, decayCurve)));
            }
        }
        else
        {
            envelope.lineTo (decayPoint);
        }

        envelope.lineTo (sustainPoint);

        if (releaseMs > 0.0 && releaseStart < 1.0f)
        {
            constexpr int curveSegments = 40;

            for (int segment = 1; segment <= curveSegments; ++segment)
            {
                const float phase = static_cast<float> (segment)
                                  / static_cast<float> (curveSegments);
                const float remaining = shapeAttackPhase (
                    1.0f - phase, releaseCurve);
                envelope.lineTo (envelopePoint (
                    releaseStart + (1.0f - releaseStart) * phase,
                    sustain * remaining));
            }
        }
        else
        {
            envelope.lineTo (releasePoint);
        }

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (bounds.toNearestInt());
        g.setColour (accent.brighter (0.32f).withAlpha (0.28f));
        g.strokePath (envelope, juce::PathStrokeType (
            4.0f, juce::PathStrokeType::curved,
            juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white.withAlpha (0.90f));
        g.strokePath (envelope, juce::PathStrokeType (
            1.35f, juce::PathStrokeType::curved,
            juce::PathStrokeType::rounded));

        for (const auto point : { attackPoint, decayPoint,
                                  sustainPoint, releasePoint })
        {
            g.setColour (accent.brighter (0.30f).withAlpha (0.96f));
            g.fillEllipse (point.x - 2.8f, point.y - 2.8f, 5.6f, 5.6f);
            g.setColour (juce::Colours::white.withAlpha (0.82f));
            g.drawEllipse (point.x - 2.8f, point.y - 2.8f, 5.6f, 5.6f, 0.8f);
        }

    }

    void moveViewToOverviewPosition (float relativeMouse)
    {
        const float viewLength = viewEnd - viewStart;
        viewStart = juce::jlimit (
            0.0f, 1.0f - viewLength,
            relativeMouse - overviewDragOffset);
        viewEnd = viewStart + viewLength;
        repaint();
    }

    void updateMarker (float mouseX)
    {
        const auto bounds = getWaveformBounds();

        if (bounds.isEmpty())
            return;

        const float normalisedPosition = juce::jlimit (
            0.0f, 1.0f,
            viewStart + (viewEnd - viewStart)
                            * (mouseX - bounds.getX()) / bounds.getWidth());
        const int lastSample = juce::jmax (
            0, processor.getPadSampleLength (padIndex) - 1);
        const int samplePosition = juce::jlimit (
            0, lastSample,
            juce::roundToInt (
                normalisedPosition * static_cast<float> (lastSample)));

        switch (activeMarker)
        {
            case Marker::sampleStart:
                processor.setPadSampleStart (padIndex, samplePosition);
                break;
            case Marker::sampleEnd:
                processor.setPadSampleEnd (padIndex, samplePosition);
                break;
            case Marker::loopStart:
                processor.setPadLoopStart (padIndex, samplePosition);
                break;
            case Marker::loopEnd:
                processor.setPadLoopEnd (padIndex, samplePosition);
                break;
            case Marker::none:
            default:
                break;
        }

        repaint();
    }

    Marker markerValueAt (juce::Point<float> position) const
    {
        for (const auto marker : { Marker::sampleStart, Marker::sampleEnd,
                                   Marker::loopStart, Marker::loopEnd })
            if (markerValueBounds (marker).contains (position))
                return marker;

        return Marker::none;
    }

    void nudgeMarker (Marker marker, int direction)
    {
        const int amount = direction >= 0 ? 1 : -1;
        const int requested = markerSamplePosition (marker) + amount;

        switch (marker)
        {
            case Marker::sampleStart:
                processor.setPadSampleStart (
                    padIndex, requested, amount);
                break;
            case Marker::sampleEnd:
                processor.setPadSampleEnd (
                    padIndex, requested, amount);
                break;
            case Marker::loopStart:
                processor.setPadLoopStart (
                    padIndex, requested, amount);
                break;
            case Marker::loopEnd:
                processor.setPadLoopEnd (
                    padIndex, requested, amount);
                break;
            case Marker::none:
            default:
                break;
        }
    }

    int markerSamplePosition (Marker marker) const
    {
        switch (marker)
        {
            case Marker::sampleStart:
                return processor.getPadSampleStart (padIndex);
            case Marker::sampleEnd:
                return processor.getPadSampleEnd (padIndex);
            case Marker::loopStart:
                return processor.getPadLoopStart (padIndex);
            case Marker::loopEnd:
                return processor.getPadLoopEnd (padIndex);
            case Marker::none:
            default:
                return 0;
        }
    }

    float markerPosition (Marker marker) const
    {
        const int lastSample = processor.getPadSampleLength (padIndex) - 1;

        if (lastSample <= 0)
            return 0.0f;

        return static_cast<float> (markerSamplePosition (marker))
             / static_cast<float> (lastSample);
    }

    juce::Rectangle<float> markerFlagBounds (Marker marker) const
    {
        if (marker == Marker::none
            || ((marker == Marker::loopStart || marker == Marker::loopEnd)
                && ! processor.isPadLoopEnabled (padIndex)))
            return {};

        const auto waveformBounds = getWaveformBounds();
        const float position = markerPosition (marker);

        if (position < viewStart || position > viewEnd)
            return {};

        const float markerX = samplePositionToX (position, waveformBounds);
        const bool startMarker = marker == Marker::sampleStart
                              || marker == Marker::loopStart;
        const bool topMarker = marker == Marker::loopStart
                            || marker == Marker::loopEnd;
        const float flagX = startMarker
                              ? juce::jmin (
                                    markerX,
                                    waveformBounds.getRight() - markerFlagWidth)
                              : juce::jmax (
                                    waveformBounds.getX(),
                                    markerX - markerFlagWidth);

        return { flagX,
                 topMarker ? waveformBounds.getY()
                           : waveformBounds.getBottom() - markerFlagHeight,
                 markerFlagWidth,
                 markerFlagHeight };
    }

    Marker markerAt (juce::Point<float> position) const
    {
        const auto bounds = getWaveformBounds();
        Marker closestFlag = Marker::none;
        float closestFlagDistance = (std::numeric_limits<float>::max)();

        for (const auto marker : { Marker::sampleStart, Marker::sampleEnd,
                                   Marker::loopStart, Marker::loopEnd })
        {
            if (! markerFlagBounds (marker).contains (position))
                continue;

            const float distance = std::abs (
                position.x - samplePositionToX (markerPosition (marker), bounds));

            if (distance < closestFlagDistance)
            {
                closestFlagDistance = distance;
                closestFlag = marker;
            }
        }

        if (closestFlag != Marker::none)
            return closestFlag;

        const bool chooseLoopMarker = processor.isPadLoopEnabled (padIndex)
                                   && position.y < bounds.getCentreY();

        if (chooseLoopMarker)
        {
            const float loopStartDistance = std::abs (
                position.x - samplePositionToX (
                    markerPosition (Marker::loopStart), bounds));
            const float loopEndDistance = std::abs (
                position.x - samplePositionToX (
                    markerPosition (Marker::loopEnd), bounds));

            if (juce::jmin (loopStartDistance, loopEndDistance)
                <= markerGrabWidth)
            {
                return loopStartDistance <= loopEndDistance
                         ? Marker::loopStart : Marker::loopEnd;
            }
        }

        const float startX = samplePositionToX (
            markerPosition (Marker::sampleStart), bounds);
        const float endX = samplePositionToX (
            markerPosition (Marker::sampleEnd), bounds);
        const float startDistance = std::abs (position.x - startX);
        const float endDistance = std::abs (position.x - endX);

        if (juce::jmin (startDistance, endDistance) <= markerGrabWidth)
            return startDistance <= endDistance
                     ? Marker::sampleStart : Marker::sampleEnd;

        return Marker::none;
    }

    float samplePositionToX (float samplePosition,
                             juce::Rectangle<float> bounds) const
    {
        return bounds.getX()
             + bounds.getWidth() * (samplePosition - viewStart)
                                   / juce::jmax (minimumViewLength,
                                                 viewEnd - viewStart);
    }

    void resetView()
    {
        viewStart = 0.0f;
        viewEnd = 1.0f;
    }

    SVDrummerAudioProcessor& processor;
    static constexpr float markerGrabWidth = 9.0f;
    static constexpr float markerFlagWidth = 22.0f;
    static constexpr float markerFlagHeight = 14.0f;
    static constexpr float markerHeaderHeight = 24.0f;
    static constexpr float minimumViewLength = 0.01f;
    static constexpr float overviewHeight = 28.0f;
    static constexpr float overviewGap = 5.0f;
    std::shared_ptr<const SVDrummerAudioProcessor::SampleData> displayedSample;
    int padIndex = 0;
    float viewStart = 0.0f;
    float viewEnd = 1.0f;
    float overviewDragOffset = 0.5f;
    float markerHeaderLeftInset = 0.0f;
    Marker activeMarker = Marker::none;
    bool auditioning = false;
    bool draggingMarker = false;
    bool draggingOverview = false;
};

class SVDrummerPadSettingsPanel final : public juce::Component
{
public:
    explicit SVDrummerPadSettingsPanel (SVDrummerAudioProcessor& owner)
        : processor (owner), waveformEditor (owner)
    {
        configureSlider (curveSlider, curveLabel, "CURVE", -1.0, 1.0, 0.01);
        configureSlider (decayCurveSlider, decayCurveLabel,
                         "CURVE", -1.0, 1.0, 0.01);
        configureSlider (releaseCurveSlider, releaseCurveLabel,
                         "CURVE", -1.0, 1.0, 0.01);
        configureSlider (panSlider, panLabel, "PAN", -1.0, 1.0, 0.01);
        configureSlider (tuneSlider, tuneLabel, "TUNE", -24.0, 24.0, 0.01);
        configureSlider (chokeSlider, chokeLabel, "CHOKE", 0.0,
                         static_cast<double> (SVDrummerAudioProcessor::numberOfPads),
                         1.0);
        chokeSlider.setNumDecimalPlacesToDisplay (0);
        chokeSlider.textFromValueFunction = [] (double value)
        {
            const int group = juce::roundToInt (value);
            return group <= 0 ? juce::String ("OFF") : juce::String (group);
        };

        configureSlider (attackSlider, attackLabel, "A", 0.0, 2000.0, 1.0);
        configureSlider (decaySlider, decayLabel, "D", 0.0, 5000.0, 0.0);
        configureSlider (sustainSlider, sustainLabel, "S", 0.0, 1.0, 0.01);
        configureSlider (releaseSlider, releaseLabel, "R", 0.0, 5000.0, 1.0);
        configureSlider (velocitySemitonesSlider, velocitySemitonesLabel,
                         "VEL SEMI", -12.0, 12.0, 1.0);
        configureSlider (velocityCentsSlider, velocityCentsLabel,
                         "VEL CENTS", -100.0, 100.0, 1.0);
        configureSlider (velocityCutoffSlider, velocityCutoffLabel,
                         "VEL CUTOFF", -4.0, 4.0, 0.1);
        configureSlider (randomSemitonesSlider, randomSemitonesLabel,
                         "RAND SEMI", -12.0, 12.0, 1.0);
        configureSlider (randomCentsSlider, randomCentsLabel,
                         "RAND CENTS", -100.0, 100.0, 1.0);
        configureSlider (randomCutoffSlider, randomCutoffLabel,
                         "RAND CUTOFF", -4.0, 4.0, 0.1);
        configureSlider (filterCutoffSlider, filterCutoffLabel, "CUT",
                         20.0, 20000.0, 1.0);
        configureSlider (filterResonanceSlider, filterResonanceLabel, "RES",
                         0.0, 1.0, 0.01);
        configureSlider (filterDriveSlider, filterDriveLabel, "DRIVE",
                         0.0, 24.0, 0.1);
        configureComboBox (filterTypeBox, filterTypeLabel, "TYPE");
        filterTypeBox.addItem ("LPF", 1);
        filterTypeBox.addItem ("BPF", 2);
        filterTypeBox.addItem ("HPF", 3);
        filterTypeBox.addItem ("NOTCH", 7);
        filterTypeBox.addItem ("COMB", 4);
        filterTypeBox.addItem ("FORMANT", 5);
        filterTypeBox.addItem ("LADDER", 6);
        configureComboBox (filterSlopeBox, filterSlopeLabel, "SLOPE");
        filterSlopeBox.addItem ("6 dB", 1);
        filterSlopeBox.addItem ("12 dB", 2);
        filterSlopeBox.addItem ("24 dB", 3);
        filterSlopeBox.addItem ("48 dB", 4);
        configureComboBox (outputBox, outputLabel, "OUTPUT");
        outputBox.addItem ("MAIN", 1);

        for (int output = 1;
             output <= SVDrummerAudioProcessor::numberOfPadOutputBuses;
             ++output)
        {
            outputBox.addItem (
                SVDrummerAudioProcessor::getPadOutputBusName (output),
                output + 1);
        }

        outputLabel.setJustificationType (juce::Justification::centredRight);
        outputLabel.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        configureSlider (highPassSlider, highPassLabel, "HPF",
                         0.0, 2000.0, 1.0);
        configureSlider (compressorThresholdSlider, compressorThresholdLabel,
                         "THRESH", -60.0, 0.0, 0.1);
        configureSlider (compressorRatioSlider, compressorRatioLabel,
                         "RATIO", 1.0, 20.0, 0.1);
        configureSlider (compressorAttackSlider, compressorAttackLabel,
                         "ATTACK", 0.1, 100.0, 0.1);
        configureSlider (compressorReleaseSlider, compressorReleaseLabel,
                         "RELEASE", 10.0, 1000.0, 1.0);
        configureSlider (compressorKneeSlider, compressorKneeLabel,
                         "KNEE", 0.0, 24.0, 0.1);
        configureSlider (compressorGainSlider, compressorGainLabel,
                         "GAIN", -24.0, 24.0, 0.1);
        configureSlider (saturationSlider, saturationLabel,
                         "SAT", 0.0, 1.0, 0.01);
        configureSlider (hardClipSlider, hardClipLabel,
                         "HARD CLIP", 0.0, 1.0, 0.01);
        setKnobAccent (curveSlider, curveKnobColour);
        setKnobAccent (decayCurveSlider, curveKnobColour);
        setKnobAccent (releaseCurveSlider, curveKnobColour);

        for (auto* slider : { &attackSlider, &decaySlider,
                              &sustainSlider, &releaseSlider,
                              &panSlider, &tuneSlider, &chokeSlider })
            setKnobAccent (*slider, ampKnobColour);

        for (auto* slider : { &velocitySemitonesSlider,
                              &velocityCentsSlider,
                              &velocityCutoffSlider,
                              &randomSemitonesSlider,
                              &randomCentsSlider,
                              &randomCutoffSlider })
            setKnobAccent (*slider, modulationKnobColour);

        setKnobAccent (saturationSlider, saturationKnobColour);
        setKnobAccent (hardClipSlider, saturationKnobColour);

        for (auto* slider : { &filterCutoffSlider,
                              &filterResonanceSlider,
                              &filterDriveSlider,
                              &highPassSlider })
            setKnobAccent (*slider, filterKnobColour);

        for (auto* slider : { &compressorThresholdSlider,
                              &compressorRatioSlider,
                              &compressorAttackSlider,
                              &compressorReleaseSlider,
                              &compressorKneeSlider,
                              &compressorGainSlider })
            setKnobAccent (*slider, compressorKnobColour);

        curveSlider.setMouseDragSensitivity (320);
        decayCurveSlider.setMouseDragSensitivity (320);
        releaseCurveSlider.setMouseDragSensitivity (320);
        panSlider.setMouseDragSensitivity (320);
        tuneSlider.setMouseDragSensitivity (400);
        attackSlider.setMouseDragSensitivity (450);
        decaySlider.setMouseDragSensitivity (450);
        sustainSlider.setMouseDragSensitivity (300);
        releaseSlider.setMouseDragSensitivity (450);
        velocitySemitonesSlider.setMouseDragSensitivity (360);
        velocityCentsSlider.setMouseDragSensitivity (420);
        velocityCutoffSlider.setMouseDragSensitivity (360);
        randomSemitonesSlider.setMouseDragSensitivity (360);
        randomCentsSlider.setMouseDragSensitivity (420);
        randomCutoffSlider.setMouseDragSensitivity (360);
        filterCutoffSlider.setMouseDragSensitivity (450);
        filterResonanceSlider.setMouseDragSensitivity (300);
        filterDriveSlider.setMouseDragSensitivity (300);
        highPassSlider.setMouseDragSensitivity (400);
        compressorThresholdSlider.setMouseDragSensitivity (400);
        compressorRatioSlider.setMouseDragSensitivity (320);
        compressorAttackSlider.setMouseDragSensitivity (400);
        compressorReleaseSlider.setMouseDragSensitivity (450);
        compressorKneeSlider.setMouseDragSensitivity (320);
        compressorGainSlider.setMouseDragSensitivity (360);
        saturationSlider.setMouseDragSensitivity (320);
        hardClipSlider.setMouseDragSensitivity (320);
        curveSlider.setWheelStep (0.02);
        decayCurveSlider.setWheelStep (0.02);
        releaseCurveSlider.setWheelStep (0.02);
        panSlider.setWheelStep (0.01);
        tuneSlider.setWheelStep (0.1);
        attackSlider.setWheelStep (5.0);
        decaySlider.setWheelStep (5.0);
        sustainSlider.setWheelStep (0.01);
        releaseSlider.setWheelStep (10.0);
        velocitySemitonesSlider.setWheelStep (1.0);
        velocityCentsSlider.setWheelStep (1.0);
        velocityCutoffSlider.setWheelStep (0.1);
        randomSemitonesSlider.setWheelStep (1.0);
        randomCentsSlider.setWheelStep (1.0);
        randomCutoffSlider.setWheelStep (0.1);
        filterCutoffSlider.setWheelStep (20.0);
        filterResonanceSlider.setWheelStep (0.01);
        filterDriveSlider.setWheelStep (0.1);
        highPassSlider.setWheelStep (5.0);
        compressorThresholdSlider.setWheelStep (0.5);
        compressorRatioSlider.setWheelStep (0.1);
        compressorAttackSlider.setWheelStep (0.5);
        compressorReleaseSlider.setWheelStep (5.0);
        compressorKneeSlider.setWheelStep (0.5);
        compressorGainSlider.setWheelStep (0.5);
        saturationSlider.setWheelStep (0.01);
        hardClipSlider.setWheelStep (0.01);
        filterCutoffSlider.setSkewFactorFromMidPoint (1000.0);
        filterResonanceSlider.setNormalisableRange (
            makeFilterResonanceRange<double>());
        highPassSlider.setSkewFactorFromMidPoint (180.0);
        compressorRatioSlider.setSkewFactorFromMidPoint (4.0);
        compressorAttackSlider.setSkewFactorFromMidPoint (10.0);
        compressorReleaseSlider.setSkewFactorFromMidPoint (100.0);
        decaySlider.setNormalisableRange (makeAmpDecayRange<double>());

        const auto formatEnvelopeTime = [] (double value)
        {
            if (value >= 1000.0)
                return juce::String (value / 1000.0, 2) + " s";

            return juce::String (juce::roundToInt (value)) + " ms";
        };

        attackSlider.textFromValueFunction = formatEnvelopeTime;
        decaySlider.textFromValueFunction = formatEnvelopeTime;
        releaseSlider.textFromValueFunction = formatEnvelopeTime;
        const auto formatSemitones = [] (double value)
        {
            return (value > 0.0 ? juce::String ("+") : juce::String())
                 + juce::String (juce::roundToInt (value)) + " st";
        };
        const auto formatCents = [] (double value)
        {
            return (value > 0.0 ? juce::String ("+") : juce::String())
                 + juce::String (juce::roundToInt (value)) + " ct";
        };
        const auto formatOctaves = [] (double value)
        {
            return (value > 0.0 ? juce::String ("+") : juce::String())
                 + juce::String (value, 1) + " oct";
        };
        velocitySemitonesSlider.textFromValueFunction = formatSemitones;
        velocityCentsSlider.textFromValueFunction = formatCents;
        velocityCutoffSlider.textFromValueFunction = formatOctaves;
        randomSemitonesSlider.textFromValueFunction = formatSemitones;
        randomCentsSlider.textFromValueFunction = formatCents;
        randomCutoffSlider.textFromValueFunction = formatOctaves;
        curveSlider.textFromValueFunction = [] (double value)
        {
            if (std::abs (value) < 0.005)
                return juce::String ("0.00");

            return (value > 0.0 ? juce::String ("+") : juce::String())
                 + juce::String (value, 2);
        };
        decayCurveSlider.textFromValueFunction =
            curveSlider.textFromValueFunction;
        releaseCurveSlider.textFromValueFunction =
            curveSlider.textFromValueFunction;
        panSlider.textFromValueFunction = [] (double value)
        {
            if (std::abs (value) < 0.005)
                return juce::String ("C");

            return value < 0.0 ? "L " + juce::String (std::abs (value), 2)
                               : "R " + juce::String (value, 2);
        };
        tuneSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + " st";
        };
        sustainSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (juce::roundToInt (value * 100.0)) + "%";
        };
        const auto formatFilterFrequency = [] (double value)
        {
            if (value < 1.0)
                return juce::String ("OFF");

            if (value >= 1000.0)
                return juce::String (value / 1000.0,
                                     value >= 10000.0 ? 1 : 2) + " kHz";

            return juce::String (juce::roundToInt (value)) + " Hz";
        };
        filterCutoffSlider.textFromValueFunction = formatFilterFrequency;
        filterResonanceSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (juce::roundToInt (value * 100.0)) + "%";
        };
        filterDriveSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + " dB";
        };
        highPassSlider.textFromValueFunction = formatFilterFrequency;
        compressorThresholdSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + " dB";
        };
        compressorRatioSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + ":1";
        };
        compressorAttackSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, value < 10.0 ? 1 : 0) + " ms";
        };
        compressorReleaseSlider.textFromValueFunction = [] (double value)
        {
            return formatCompactMilliseconds (value);
        };
        compressorKneeSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + " dB";
        };
        compressorGainSlider.textFromValueFunction = [] (double value)
        {
            return (value > 0.0 ? juce::String ("+") : juce::String())
                 + juce::String (value, 1) + " dB";
        };
        saturationSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (juce::roundToInt (value * 100.0)) + "%";
        };
        hardClipSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (juce::roundToInt (value * 100.0)) + "%";
        };
        curveSlider.updateText();
        decayCurveSlider.updateText();
        releaseCurveSlider.updateText();
        panSlider.updateText();
        tuneSlider.updateText();
        attackSlider.updateText();
        decaySlider.updateText();
        sustainSlider.updateText();
        releaseSlider.updateText();
        velocitySemitonesSlider.updateText();
        velocityCentsSlider.updateText();
        velocityCutoffSlider.updateText();
        randomSemitonesSlider.updateText();
        randomCentsSlider.updateText();
        randomCutoffSlider.updateText();
        filterCutoffSlider.updateText();
        filterResonanceSlider.updateText();
        filterDriveSlider.updateText();
        highPassSlider.updateText();
        compressorThresholdSlider.updateText();
        compressorRatioSlider.updateText();
        compressorAttackSlider.updateText();
        compressorReleaseSlider.updateText();
        compressorKneeSlider.updateText();
        compressorGainSlider.updateText();
        saturationSlider.updateText();
        hardClipSlider.updateText();
        curveSlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpCurve (
                    padIndex, static_cast<float> (curveSlider.getValue()));
                waveformEditor.repaint();
            }
        };
        decayCurveSlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpDecayCurve (
                    padIndex,
                    static_cast<float> (decayCurveSlider.getValue()));
                waveformEditor.repaint();
            }
        };
        releaseCurveSlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpReleaseCurve (
                    padIndex,
                    static_cast<float> (releaseCurveSlider.getValue()));
                waveformEditor.repaint();
            }
        };
        panSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadPan (
                    padIndex, static_cast<float> (panSlider.getValue()));
        };
        tuneSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadTuneSemitones (
                    padIndex, static_cast<float> (tuneSlider.getValue()));
        };
        chokeSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadChokeGroup (
                    padIndex, juce::roundToInt (chokeSlider.getValue()));
        };
        attackSlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpAttackMs (
                    padIndex, static_cast<float> (attackSlider.getValue()));
                waveformEditor.repaint();
            }
        };
        decaySlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpDecayMs (
                    padIndex, static_cast<float> (decaySlider.getValue()));
                waveformEditor.repaint();
            }
        };
        sustainSlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpSustain (
                    padIndex, static_cast<float> (sustainSlider.getValue()));
                waveformEditor.repaint();
            }
        };
        releaseSlider.onValueChange = [this]
        {
            if (! updating)
            {
                processor.setPadAmpReleaseMs (
                    padIndex, static_cast<float> (releaseSlider.getValue()));
                waveformEditor.repaint();
            }
        };
        velocitySemitonesSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadVelocityPitchSemitones (
                    padIndex,
                    static_cast<float> (velocitySemitonesSlider.getValue()));
        };
        velocityCentsSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadVelocityPitchCents (
                    padIndex,
                    static_cast<float> (velocityCentsSlider.getValue()));
        };
        velocityCutoffSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadVelocityFilterOctaves (
                    padIndex,
                    static_cast<float> (velocityCutoffSlider.getValue()));
        };
        randomSemitonesSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadRandomPitchSemitones (
                    padIndex,
                    static_cast<float> (randomSemitonesSlider.getValue()));
        };
        randomCentsSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadRandomPitchCents (
                    padIndex,
                    static_cast<float> (randomCentsSlider.getValue()));
        };
        randomCutoffSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadRandomFilterOctaves (
                    padIndex,
                    static_cast<float> (randomCutoffSlider.getValue()));
        };
        filterCutoffSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadFilterCutoffHz (
                    padIndex,
                    static_cast<float> (filterCutoffSlider.getValue()));
        };
        filterResonanceSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadFilterResonance (
                    padIndex,
                    static_cast<float> (filterResonanceSlider.getValue()));
        };
        filterDriveSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadFilterDriveDb (
                    padIndex,
                    static_cast<float> (filterDriveSlider.getValue()));
        };
        filterTypeBox.onChange = [this]
        {
            if (! updating)
                processor.setPadFilterType (
                    padIndex,
                    static_cast<SVDrummerAudioProcessor::PadFilterType> (
                        juce::jlimit (1, 7,
                                      filterTypeBox.getSelectedId())));
        };
        filterSlopeBox.onChange = [this]
        {
            if (! updating)
                processor.setPadFilterSlopeIndex (
                    padIndex, filterSlopeBox.getSelectedId() - 1);
        };
        outputBox.onChange = [this]
        {
            if (! updating)
                processor.setPadOutputBus (
                    padIndex, outputBox.getSelectedId() - 1);
        };
        highPassSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadHighPassCutoffHz (
                    padIndex,
                    static_cast<float> (highPassSlider.getValue()));
        };
        compressorThresholdSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadCompressorThresholdDb (
                    padIndex,
                    static_cast<float> (compressorThresholdSlider.getValue()));
        };
        compressorRatioSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadCompressorRatio (
                    padIndex,
                    static_cast<float> (compressorRatioSlider.getValue()));
        };
        compressorAttackSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadCompressorAttackMs (
                    padIndex,
                    static_cast<float> (compressorAttackSlider.getValue()));
        };
        compressorReleaseSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadCompressorReleaseMs (
                    padIndex,
                    static_cast<float> (compressorReleaseSlider.getValue()));
        };
        compressorKneeSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadCompressorKneeDb (
                    padIndex,
                    static_cast<float> (compressorKneeSlider.getValue()));
        };
        compressorGainSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadCompressorGainDb (
                    padIndex,
                    static_cast<float> (compressorGainSlider.getValue()));
        };
        saturationSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadSaturationAmount (
                    padIndex,
                    static_cast<float> (saturationSlider.getValue()));
        };
        hardClipSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setPadSaturationHardClipAmount (
                    padIndex,
                    static_cast<float> (hardClipSlider.getValue()));
        };

        filterEnableButton.onClick = [this]
        {
            if (! updating)
                processor.setPadFilterEnabled (
                    padIndex, filterEnableButton.getToggleState());
        };
        compressorButton.onClick = [this]
        {
            if (! updating)
                processor.setPadCompressorEnabled (
                    padIndex, compressorButton.getToggleState());
        };
        saturationEnableButton.onClick = [this]
        {
            if (! updating)
                processor.setPadSaturationEnabled (
                    padIndex, saturationEnableButton.getToggleState());
        };

        for (auto* label : { &ampPageLabel, &modPageLabel })
        {
            label->setColour (juce::Label::textColourId, knobLabelColour);
            label->setFont (juce::FontOptions (9.5f, juce::Font::bold));
            label->setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (*label);
        }
        ampPageLabel.setText ("ENV", juce::dontSendNotification);
        modPageLabel.setText ("MOD", juce::dontSendNotification);
        ampPageButton.setRadioGroupId (2401);
        modPageButton.setRadioGroupId (2401);
        ampPageButton.setToggleState (true, juce::dontSendNotification);
        ampPageButton.onClick = [this] { showAmpPage (true); };
        modPageButton.onClick = [this] { showAmpPage (false); };

        reverseButton.setClickingTogglesState (true);
        reverseButton.setColour (juce::TextButton::buttonColourId,
                                 raisedPanelColour.darker (0.18f));
        reverseButton.setColour (juce::TextButton::buttonOnColourId,
                                 trimMarkerColour.darker (0.30f));
        reverseButton.setColour (juce::TextButton::textColourOffId,
                                 mutedTextColour);
        reverseButton.setColour (juce::TextButton::textColourOnId,
                                 juce::Colours::white);
        reverseButton.onClick = [this]
        {
            if (! updating)
                processor.setPadReversed (padIndex, reverseButton.getToggleState());
        };
        loopButton.setClickingTogglesState (true);
        loopButton.setColour (juce::TextButton::buttonColourId,
                              raisedPanelColour.darker (0.18f));
        loopButton.setColour (juce::TextButton::buttonOnColourId,
                              loopMarkerColour);
        loopButton.setColour (juce::TextButton::textColourOffId,
                              mutedTextColour);
        loopButton.setColour (juce::TextButton::textColourOnId,
                              juce::Colours::white);
        loopButton.onClick = [this]
        {
            if (! updating)
            {
                processor.setPadLoopEnabled (padIndex,
                                             loopButton.getToggleState());
                waveformEditor.repaint();
            }
        };
        loopModeButton.setClickingTogglesState (false);
        loopModeButton.setColour (juce::TextButton::buttonColourId,
                                  raisedPanelColour.darker (0.18f));
        loopModeButton.setColour (juce::TextButton::textColourOffId,
                                  mutedTextColour.brighter (0.12f));
        loopModeButton.onClick = [this]
        {
            if (updating)
                return;

            const auto nextMode =
                processor.getPadLoopMode (padIndex)
                    == SVDrummerAudioProcessor::PadLoopMode::normal
                ? SVDrummerAudioProcessor::PadLoopMode::pingPong
                : SVDrummerAudioProcessor::PadLoopMode::normal;
            processor.setPadLoopMode (padIndex, nextMode);
            syncFromProcessor();
        };
        snapButton.setClickingTogglesState (true);
        snapButton.setColour (juce::TextButton::buttonColourId,
                              raisedPanelColour.darker (0.18f));
        snapButton.setColour (juce::TextButton::buttonOnColourId,
                              snapMarkerColour.darker (0.18f));
        snapButton.setColour (juce::TextButton::textColourOffId,
                              mutedTextColour);
        snapButton.setColour (juce::TextButton::textColourOnId,
                              juce::Colours::white);
        snapButton.onClick = [this]
        {
            if (! updating)
            {
                processor.setSampleMarkerSnapEnabled (
                    snapButton.getToggleState());
                waveformEditor.repaint();
            }
        };

        for (auto* button : { &reverseButton, &loopButton,
                              &loopModeButton, &snapButton })
            button->getProperties().set (
                juce::Identifier ("svDrummerBrightOutline"), true);

        clearButton.onClick = [this]
        {
            if (processor.getPadSample (padIndex) == nullptr)
                return;

            const int padToClear = padIndex;
            juce::Component::SafePointer<SVDrummerPadSettingsPanel> safeThis (this);
            juce::AlertWindow::showOkCancelBox (
                juce::MessageBoxIconType::QuestionIcon,
                "Clear Drum Pad",
                "Remove the sample from Pad " + juce::String (padToClear + 1)
                    + "?\n\nThe original audio file will not be deleted.",
                "Clear", "Cancel", this,
                juce::ModalCallbackFunction::create (
                    [safeThis, padToClear] (int result)
                    {
                        if (safeThis == nullptr || result == 0)
                            return;

                        safeThis->processor.clearPadSample (padToClear);

                        if (safeThis->padIndex == padToClear)
                            safeThis->syncFromProcessor();
                    }));
        };
        clearButton.setColour (juce::TextButton::buttonColourId,
                               raisedPanelColour.darker (0.12f));
        clearButton.setColour (juce::TextButton::textColourOffId,
                               juce::Colour (0xffe99696));

        addAndMakeVisible (titleLabel);
        addAndMakeVisible (pathLabel);
        addAndMakeVisible (waveformEditor);
        addAndMakeVisible (reverseButton);
        addAndMakeVisible (loopButton);
        addAndMakeVisible (loopModeButton);
        addAndMakeVisible (snapButton);
        addAndMakeVisible (filterEnableButton);
        addAndMakeVisible (compressorButton);
        addAndMakeVisible (saturationEnableButton);
        addAndMakeVisible (ampPageButton);
        addAndMakeVisible (modPageButton);
        addAndMakeVisible (clearButton);

        titleLabel.setColour (juce::Label::textColourId, textColour);
        titleLabel.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        titleLabel.setMinimumHorizontalScale (0.72f);
        pathLabel.setColour (juce::Label::textColourId, mutedTextColour);
        pathLabel.setJustificationType (juce::Justification::centredRight);
        pathLabel.setFont (juce::FontOptions (10.5f));
        pathLabel.setMinimumHorizontalScale (0.55f);
        waveformEditor.setMarkerHeaderLeftInset (360.0f);

        showAmpPage (true);
        setPadIndex (0);
    }

    void setPadIndex (int newPadIndex)
    {
        padIndex = juce::jlimit (0, SVDrummerAudioProcessor::numberOfPads - 1,
                                newPadIndex);
        waveformEditor.setPadIndex (padIndex);
        syncFromProcessor();
        repaint();
    }

    void syncFromProcessor()
    {
        const juce::ScopedValueSetter<bool> setter (updating, true);
        refreshPatternResetValues();
        curveSlider.setValue (processor.getPadAmpCurve (padIndex),
                              juce::dontSendNotification);
        decayCurveSlider.setValue (
            processor.getPadAmpDecayCurve (padIndex),
            juce::dontSendNotification);
        releaseCurveSlider.setValue (
            processor.getPadAmpReleaseCurve (padIndex),
            juce::dontSendNotification);
        panSlider.setValue (processor.getPadPan (padIndex),
                            juce::dontSendNotification);
        tuneSlider.setValue (processor.getPadTuneSemitones (padIndex),
                             juce::dontSendNotification);
        chokeSlider.setValue (processor.getPadChokeGroup (padIndex),
                              juce::dontSendNotification);
        chokeSlider.updateText();
        attackSlider.setValue (processor.getPadAmpAttackMs (padIndex),
                               juce::dontSendNotification);
        decaySlider.setValue (processor.getPadAmpDecayMs (padIndex),
                              juce::dontSendNotification);
        sustainSlider.setValue (processor.getPadAmpSustain (padIndex),
                                juce::dontSendNotification);
        releaseSlider.setValue (processor.getPadAmpReleaseMs (padIndex),
                                juce::dontSendNotification);
        velocitySemitonesSlider.setValue (
            processor.getPadVelocityPitchSemitones (padIndex),
            juce::dontSendNotification);
        velocityCentsSlider.setValue (
            processor.getPadVelocityPitchCents (padIndex),
            juce::dontSendNotification);
        velocityCutoffSlider.setValue (
            processor.getPadVelocityFilterOctaves (padIndex),
            juce::dontSendNotification);
        randomSemitonesSlider.setValue (
            processor.getPadRandomPitchSemitones (padIndex),
            juce::dontSendNotification);
        randomCentsSlider.setValue (
            processor.getPadRandomPitchCents (padIndex),
            juce::dontSendNotification);
        randomCutoffSlider.setValue (
            processor.getPadRandomFilterOctaves (padIndex),
            juce::dontSendNotification);
        filterCutoffSlider.setValue (
            processor.getPadFilterCutoffHz (padIndex),
            juce::dontSendNotification);
        filterResonanceSlider.setValue (
            processor.getPadFilterResonance (padIndex),
            juce::dontSendNotification);
        filterDriveSlider.setValue (
            processor.getPadFilterDriveDb (padIndex),
            juce::dontSendNotification);
        if (! filterTypeBox.isPopupActive())
            filterTypeBox.setSelectedId (
                static_cast<int> (processor.getPadFilterType (padIndex)),
                juce::dontSendNotification);
        if (! filterSlopeBox.isPopupActive())
            filterSlopeBox.setSelectedId (
                processor.getPadFilterSlopeIndex (padIndex) + 1,
                juce::dontSendNotification);
        if (! outputBox.isPopupActive())
            outputBox.setSelectedId (
                processor.getPadOutputBus (padIndex) + 1,
                juce::dontSendNotification);
        highPassSlider.setValue (
            processor.getPadHighPassCutoffHz (padIndex),
            juce::dontSendNotification);
        compressorThresholdSlider.setValue (
            processor.getPadCompressorThresholdDb (padIndex),
            juce::dontSendNotification);
        compressorRatioSlider.setValue (
            processor.getPadCompressorRatio (padIndex),
            juce::dontSendNotification);
        compressorAttackSlider.setValue (
            processor.getPadCompressorAttackMs (padIndex),
            juce::dontSendNotification);
        compressorReleaseSlider.setValue (
            processor.getPadCompressorReleaseMs (padIndex),
            juce::dontSendNotification);
        compressorKneeSlider.setValue (
            processor.getPadCompressorKneeDb (padIndex),
            juce::dontSendNotification);
        compressorGainSlider.setValue (
            processor.getPadCompressorGainDb (padIndex),
            juce::dontSendNotification);
        saturationSlider.setValue (
            processor.getPadSaturationAmount (padIndex),
            juce::dontSendNotification);
        hardClipSlider.setValue (
            processor.getPadSaturationHardClipAmount (padIndex),
            juce::dontSendNotification);
        filterEnableButton.setToggleState (
            processor.isPadFilterEnabled (padIndex),
            juce::dontSendNotification);
        compressorButton.setToggleState (
            processor.isPadCompressorEnabled (padIndex),
            juce::dontSendNotification);
        saturationEnableButton.setToggleState (
            processor.isPadSaturationEnabled (padIndex),
            juce::dontSendNotification);
        reverseButton.setToggleState (processor.isPadReversed (padIndex),
                                      juce::dontSendNotification);
        loopButton.setToggleState (processor.isPadLoopEnabled (padIndex),
                                   juce::dontSendNotification);
        const auto loopMode = processor.getPadLoopMode (padIndex);
        loopModeButton.setButtonText (
            SVDrummerAudioProcessor::getPadLoopModeName (loopMode));
        loopModeButton.setColour (
            juce::TextButton::buttonColourId,
            loopMode == SVDrummerAudioProcessor::PadLoopMode::pingPong
                ? loopMarkerColour.darker (0.38f)
                : raisedPanelColour.darker (0.18f));
        snapButton.setToggleState (processor.isSampleMarkerSnapEnabled(),
                                   juce::dontSendNotification);

        titleLabel.setText ("PAD " + juce::String (padIndex + 1)
                                + "  —  " + processor.getPadDisplayName (padIndex),
                            juce::dontSendNotification);

        auto path = processor.getPadSamplePath (padIndex);
        const bool hasSample = processor.getPadSample (padIndex) != nullptr;

        pathLabel.setText (path.isNotEmpty() ? path : "No sample loaded",
                           juce::dontSendNotification);
        clearButton.setEnabled (hasSample || path.isNotEmpty());
        loopButton.setEnabled (hasSample || path.isNotEmpty());
        loopModeButton.setEnabled (hasSample || path.isNotEmpty());
        waveformEditor.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (panelColour);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (lineColour);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5.0f, 1.0f);

        auto strip = getLocalBounds().toFloat().removeFromLeft (5.0f).reduced (1.0f);
        g.setColour (getPadColour (padIndex));
        g.fillRoundedRectangle (strip, 2.0f);

        const auto drawSectionTitle = [&g] (const juce::String& text,
                                            juce::Rectangle<int> bounds)
        {
            g.setColour (sectionHeadingColour);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            auto titleBounds = bounds.removeFromTop (18).reduced (4, 0);
            titleBounds.translate (0, -2);
            g.drawFittedText (text, titleBounds,
                              juce::Justification::centredLeft,
                              1, 0.78f);
        };

        drawSectionTitle ("AMP", ampSectionBounds);
        drawSectionTitle ("FILTER", filterSectionBounds);
        drawSectionTitle ("COMPRESSOR", compressorSectionBounds);
        drawSectionTitle ("SATURATION", saturationSectionBounds);

        g.setColour (lineColour.withAlpha (0.82f));

        for (const float x : {
                 (static_cast<float> (ampSectionBounds.getRight())
                    + static_cast<float> (filterSectionBounds.getX())) * 0.5f,
                 (static_cast<float> (filterSectionBounds.getRight())
                    + static_cast<float> (compressorSectionBounds.getX())) * 0.5f,
                 (static_cast<float> (compressorSectionBounds.getRight())
                    + static_cast<float> (saturationSectionBounds.getX())) * 0.5f })
        {
            g.drawLine (x, static_cast<float> (controlsBounds.getY()),
                        x, static_cast<float> (controlsBounds.getBottom()), 1.0f);
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (ampPageVisible)
        {
            const auto guideColour = lineColour.withAlpha (0.82f);
            const auto drawCurveGuide = [&g, guideColour] (
                const juce::Label& upperLabel,
                const juce::Label& lowerLabel,
                const juce::Slider& upperSlider,
                bool onRight)
            {
                const float upperY = static_cast<float> (
                    upperLabel.getBounds().getCentreY());
                const float lowerY = static_cast<float> (
                    lowerLabel.getBounds().getCentreY());
                const float guideX = static_cast<float> (
                    onRight ? upperSlider.getRight() - 2
                            : upperSlider.getX() + 2);
                const float upperX = static_cast<float> (
                    upperLabel.getBounds().getCentreX() + (onRight ? 7 : -7));
                const float lowerX = static_cast<float> (
                    lowerLabel.getBounds().getCentreX() + (onRight ? 22 : -22));
                constexpr float cornerRadius = 4.0f;
                const float upperDirection = guideX > upperX ? 1.0f : -1.0f;
                const float lowerDirection = lowerX > guideX ? 1.0f : -1.0f;

                juce::Path guide;
                guide.startNewSubPath (upperX, upperY);
                guide.lineTo (guideX - upperDirection * cornerRadius,
                              upperY);
                guide.quadraticTo (guideX, upperY,
                                   guideX, upperY + cornerRadius);
                guide.lineTo (guideX, lowerY - cornerRadius);
                guide.quadraticTo (guideX, lowerY,
                                   guideX + lowerDirection * cornerRadius,
                                   lowerY);
                guide.lineTo (lowerX, lowerY);
                g.setColour (guideColour);
                g.strokePath (guide, juce::PathStrokeType (
                    1.15f, juce::PathStrokeType::curved,
                    juce::PathStrokeType::rounded));
            };

            drawCurveGuide (attackLabel, curveLabel, attackSlider, false);
            drawCurveGuide (decayLabel, decayCurveLabel,
                            decaySlider, true);
            drawCurveGuide (releaseLabel, releaseCurveLabel,
                            releaseSlider, true);
        }

        if (loopButton.getBounds().isEmpty()
            || loopModeButton.getBounds().isEmpty())
            return;

        const float y = static_cast<float> (
            loopButton.getBounds().getCentreY());
        const bool highlighted = loopButton.isMouseOverOrDragging()
                              || loopModeButton.isMouseOverOrDragging();
        g.setColour (lineColour.brighter (highlighted ? 0.42f : 0.22f));
        g.drawLine (static_cast<float> (loopButton.getRight()), y,
                    static_cast<float> (loopModeButton.getX()), y,
                    1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (16, 10);
        auto titleRow = area.removeFromTop (26);
        const int titleWidth = juce::jlimit (
            220, 330, static_cast<int> (titleRow.getWidth() * 0.38f));
        titleLabel.setBounds (titleRow.removeFromLeft (titleWidth));
        titleRow.removeFromLeft (8);
        auto outputControls = titleRow.removeFromLeft (140);
        outputControls.translate (0, -2);
        outputLabel.setBounds (outputControls.removeFromLeft (52));
        outputBox.setBounds (
            outputControls.removeFromLeft (88).withSizeKeepingCentre (88, 24));
        titleRow.removeFromLeft (10);
        clearButton.setBounds (titleRow.removeFromRight (24).reduced (1));
        titleRow.removeFromRight (5);
        pathLabel.setBounds (titleRow);
        area.removeFromTop (4);

        controlsBounds = area.removeFromBottom (158);
        area.removeFromBottom (8);
        waveformEditor.setBounds (area);

        auto waveformHeaderButtons = juce::Rectangle<int> (
            area.getX() + 8, area.getY() + 5, 354, 24);
        reverseButton.setBounds (
            waveformHeaderButtons.removeFromLeft (92)
                                 .withSizeKeepingCentre (88, 24));
        waveformHeaderButtons.removeFromLeft (6);
        loopButton.setBounds (
            waveformHeaderButtons.removeFromLeft (72)
                                 .withSizeKeepingCentre (68, 24));
        waveformHeaderButtons.removeFromLeft (6);
        loopModeButton.setBounds (
            waveformHeaderButtons.removeFromLeft (100)
                                 .withSizeKeepingCentre (96, 24));
        waveformHeaderButtons.removeFromLeft (6);
        snapButton.setBounds (
            waveformHeaderButtons.removeFromLeft (72)
                                 .withSizeKeepingCentre (68, 24));

        constexpr int sectionGap = 14;
        auto sectionLayout = controlsBounds;
        const int usableWidth = sectionLayout.getWidth() - sectionGap * 3;
        const int ampWidth = usableWidth * 4 / 11;
        const int filterWidth = usableWidth * 3 / 11;
        const int compressorWidth = usableWidth * 3 / 11;
        ampSectionBounds = sectionLayout.removeFromLeft (ampWidth);
        sectionLayout.removeFromLeft (sectionGap);
        filterSectionBounds = sectionLayout.removeFromLeft (filterWidth);
        sectionLayout.removeFromLeft (sectionGap);
        compressorSectionBounds = sectionLayout.removeFromLeft (compressorWidth);
        sectionLayout.removeFromLeft (sectionGap);
        saturationSectionBounds = sectionLayout;

        const auto ledBoundsFor = [] (juce::Rectangle<int> section)
        {
            return juce::Rectangle<int> (section.getRight() - 18,
                                         section.getY(), 14, 14);
        };
        filterEnableButton.setBounds (ledBoundsFor (filterSectionBounds));
        compressorButton.setBounds (ledBoundsFor (compressorSectionBounds));
        saturationEnableButton.setBounds (
            saturationSectionBounds.getRight() + 1,
            saturationSectionBounds.getY(), 14, 14);

        auto ampPageControls = juce::Rectangle<int> (
            ampSectionBounds.getRight() - 100,
            ampSectionBounds.getY(), 100, 16);
        ampPageLabel.setBounds (ampPageControls.removeFromLeft (28));
        ampPageButton.setBounds (
            ampPageControls.removeFromLeft (16).withSizeKeepingCentre (14, 14));
        ampPageControls.removeFromLeft (6);
        modPageLabel.setBounds (ampPageControls.removeFromLeft (28));
        modPageButton.setBounds (
            ampPageControls.removeFromLeft (16).withSizeKeepingCentre (14, 14));

        const auto makeRows = [] (juce::Rectangle<int> section)
        {
            section.removeFromTop (18);
            section.reduce (2, 0);
            constexpr int rowGap = 10;
            const int rowHeight = (section.getHeight() - rowGap) / 2;
            std::array<juce::Rectangle<int>, 2> rows;
            rows[0] = section.removeFromTop (rowHeight);
            section.removeFromTop (rowGap);
            rows[1] = section;
            return rows;
        };

        const auto cellFor = [] (juce::Rectangle<int> row,
                                 int column, int columns)
        {
            const int left = row.getX() + row.getWidth() * column / columns;
            const int right = row.getX()
                            + row.getWidth() * (column + 1) / columns;
            return juce::Rectangle<int> (left, row.getY(), right - left,
                                         row.getHeight()).reduced (3, 0);
        };

        const auto ampRows = makeRows (ampSectionBounds);
        layoutKnob (attackLabel, attackSlider, cellFor (ampRows[0], 0, 4));
        layoutKnob (decayLabel, decaySlider, cellFor (ampRows[0], 1, 4));
        layoutKnob (sustainLabel, sustainSlider, cellFor (ampRows[0], 2, 4));
        layoutKnob (releaseLabel, releaseSlider, cellFor (ampRows[0], 3, 4));
        layoutKnob (curveLabel, curveSlider, cellFor (ampRows[1], 0, 4));
        layoutKnob (decayCurveLabel, decayCurveSlider,
                    cellFor (ampRows[1], 1, 4));
        layoutKnob (panLabel, panSlider, cellFor (ampRows[1], 2, 4));
        layoutKnob (releaseCurveLabel, releaseCurveSlider,
                    cellFor (ampRows[1], 3, 4));
        layoutKnob (velocitySemitonesLabel, velocitySemitonesSlider,
                    cellFor (ampRows[0], 0, 4));
        layoutKnob (velocityCentsLabel, velocityCentsSlider,
                    cellFor (ampRows[0], 1, 4));
        layoutKnob (velocityCutoffLabel, velocityCutoffSlider,
                    cellFor (ampRows[0], 2, 4));
        layoutKnob (tuneLabel, tuneSlider, cellFor (ampRows[0], 3, 4));
        layoutKnob (randomSemitonesLabel, randomSemitonesSlider,
                    cellFor (ampRows[1], 0, 4));
        layoutKnob (randomCentsLabel, randomCentsSlider,
                    cellFor (ampRows[1], 1, 4));
        layoutKnob (randomCutoffLabel, randomCutoffSlider,
                    cellFor (ampRows[1], 2, 4));
        layoutKnob (chokeLabel, chokeSlider, cellFor (ampRows[1], 3, 4));

        const auto filterRows = makeRows (filterSectionBounds);
        layoutKnob (filterCutoffLabel, filterCutoffSlider,
                    cellFor (filterRows[0], 0, 3));
        layoutKnob (filterResonanceLabel, filterResonanceSlider,
                    cellFor (filterRows[0], 1, 3));
        layoutKnob (filterDriveLabel, filterDriveSlider,
                    cellFor (filterRows[0], 2, 3));
        layoutCombo (filterTypeLabel, filterTypeBox,
                     cellFor (filterRows[1], 0, 3));
        layoutCombo (filterSlopeLabel, filterSlopeBox,
                     cellFor (filterRows[1], 1, 3));
        layoutKnob (highPassLabel, highPassSlider,
                    cellFor (filterRows[1], 2, 3));

        const auto compressorRows = makeRows (compressorSectionBounds);
        layoutKnob (compressorThresholdLabel, compressorThresholdSlider,
                    cellFor (compressorRows[0], 0, 3));
        layoutKnob (compressorRatioLabel, compressorRatioSlider,
                    cellFor (compressorRows[0], 1, 3));
        layoutKnob (compressorKneeLabel, compressorKneeSlider,
                    cellFor (compressorRows[0], 2, 3));
        layoutKnob (compressorAttackLabel, compressorAttackSlider,
                    cellFor (compressorRows[1], 0, 3));
        layoutKnob (compressorReleaseLabel, compressorReleaseSlider,
                    cellFor (compressorRows[1], 1, 3));
        layoutKnob (compressorGainLabel, compressorGainSlider,
                    cellFor (compressorRows[1], 2, 3));

        const auto saturationRows = makeRows (saturationSectionBounds);
        layoutKnob (saturationLabel, saturationSlider,
                    cellFor (saturationRows[0], 0, 1));
        layoutKnob (hardClipLabel, hardClipSlider,
                    cellFor (saturationRows[1], 0, 1));
    }

private:
    void showAmpPage (bool shouldShowAmp)
    {
        ampPageVisible = shouldShowAmp;
        ampPageButton.setToggleState (shouldShowAmp,
                                      juce::dontSendNotification);
        modPageButton.setToggleState (! shouldShowAmp,
                                      juce::dontSendNotification);

        for (auto* component : {
                 static_cast<juce::Component*> (&attackLabel),
                 static_cast<juce::Component*> (&attackSlider),
                 static_cast<juce::Component*> (&decayLabel),
                 static_cast<juce::Component*> (&decaySlider),
                 static_cast<juce::Component*> (&sustainLabel),
                 static_cast<juce::Component*> (&sustainSlider),
                 static_cast<juce::Component*> (&releaseLabel),
                 static_cast<juce::Component*> (&releaseSlider),
                 static_cast<juce::Component*> (&curveLabel),
                 static_cast<juce::Component*> (&curveSlider),
                 static_cast<juce::Component*> (&decayCurveLabel),
                 static_cast<juce::Component*> (&decayCurveSlider),
                 static_cast<juce::Component*> (&releaseCurveLabel),
                 static_cast<juce::Component*> (&releaseCurveSlider),
                 static_cast<juce::Component*> (&panLabel),
                 static_cast<juce::Component*> (&panSlider) })
            component->setVisible (shouldShowAmp);

        for (auto* component : {
                 static_cast<juce::Component*> (&velocitySemitonesLabel),
                 static_cast<juce::Component*> (&velocitySemitonesSlider),
                 static_cast<juce::Component*> (&velocityCentsLabel),
                 static_cast<juce::Component*> (&velocityCentsSlider),
                 static_cast<juce::Component*> (&velocityCutoffLabel),
                 static_cast<juce::Component*> (&velocityCutoffSlider),
                 static_cast<juce::Component*> (&tuneLabel),
                 static_cast<juce::Component*> (&tuneSlider),
                 static_cast<juce::Component*> (&randomSemitonesLabel),
                 static_cast<juce::Component*> (&randomSemitonesSlider),
                 static_cast<juce::Component*> (&randomCentsLabel),
                 static_cast<juce::Component*> (&randomCentsSlider),
                 static_cast<juce::Component*> (&randomCutoffLabel),
                 static_cast<juce::Component*> (&randomCutoffSlider),
                 static_cast<juce::Component*> (&chokeLabel),
                 static_cast<juce::Component*> (&chokeSlider) })
            component->setVisible (! shouldShowAmp);

        repaint (ampSectionBounds);
    }

    void refreshPatternResetValues()
    {
        const auto revision = processor.getPatternChangeRevision();

        if (revision != resetValuesRevision)
        {
            for (int index = 0;
                 index < SVDrummerAudioProcessor::numberOfPads;
                 ++index)
            {
                resetAmpCurves[static_cast<std::size_t> (index)]
                    = processor.getPadAmpCurve (index);
                resetAmpDecayCurves[static_cast<std::size_t> (index)]
                    = processor.getPadAmpDecayCurve (index);
                resetAmpReleaseCurves[static_cast<std::size_t> (index)]
                    = processor.getPadAmpReleaseCurve (index);
                resetPadPans[static_cast<std::size_t> (index)]
                    = processor.getPadPan (index);
                resetPadTunes[static_cast<std::size_t> (index)]
                    = processor.getPadTuneSemitones (index);
                resetChokeGroups[static_cast<std::size_t> (index)]
                    = processor.getPadChokeGroup (index);
                resetAttacks[static_cast<std::size_t> (index)]
                    = processor.getPadAmpAttackMs (index);
                resetDecays[static_cast<std::size_t> (index)]
                    = processor.getPadAmpDecayMs (index);
                resetSustains[static_cast<std::size_t> (index)]
                    = processor.getPadAmpSustain (index);
                resetReleases[static_cast<std::size_t> (index)]
                    = processor.getPadAmpReleaseMs (index);
                resetFilterCutoffs[static_cast<std::size_t> (index)]
                    = processor.getPadFilterCutoffHz (index);
                resetFilterResonances[static_cast<std::size_t> (index)]
                    = processor.getPadFilterResonance (index);
                resetFilterDrives[static_cast<std::size_t> (index)]
                    = processor.getPadFilterDriveDb (index);
                resetHighPassCutoffs[static_cast<std::size_t> (index)]
                    = processor.getPadHighPassCutoffHz (index);
                resetCompressorThresholds[static_cast<std::size_t> (index)]
                    = processor.getPadCompressorThresholdDb (index);
                resetCompressorRatios[static_cast<std::size_t> (index)]
                    = processor.getPadCompressorRatio (index);
                resetCompressorAttacks[static_cast<std::size_t> (index)]
                    = processor.getPadCompressorAttackMs (index);
                resetCompressorReleases[static_cast<std::size_t> (index)]
                    = processor.getPadCompressorReleaseMs (index);
                resetCompressorKnees[static_cast<std::size_t> (index)]
                    = processor.getPadCompressorKneeDb (index);
                resetCompressorGains[static_cast<std::size_t> (index)]
                    = processor.getPadCompressorGainDb (index);
                resetSaturationAmounts[static_cast<std::size_t> (index)]
                    = processor.getPadSaturationAmount (index);
                resetHardClipAmounts[static_cast<std::size_t> (index)]
                    = processor.getPadSaturationHardClipAmount (index);
            }

            resetValuesRevision = revision;
        }

        curveSlider.setDoubleClickReturnValue (
            true, resetAmpCurves[static_cast<std::size_t> (padIndex)]);
        decayCurveSlider.setDoubleClickReturnValue (
            true,
            resetAmpDecayCurves[static_cast<std::size_t> (padIndex)]);
        releaseCurveSlider.setDoubleClickReturnValue (
            true,
            resetAmpReleaseCurves[static_cast<std::size_t> (padIndex)]);
        panSlider.setDoubleClickReturnValue (
            true, resetPadPans[static_cast<std::size_t> (padIndex)]);
        tuneSlider.setDoubleClickReturnValue (
            true, resetPadTunes[static_cast<std::size_t> (padIndex)]);
        chokeSlider.setDoubleClickReturnValue (
            true, resetChokeGroups[static_cast<std::size_t> (padIndex)]);
        attackSlider.setDoubleClickReturnValue (
            true, resetAttacks[static_cast<std::size_t> (padIndex)]);
        decaySlider.setDoubleClickReturnValue (
            true, resetDecays[static_cast<std::size_t> (padIndex)]);
        sustainSlider.setDoubleClickReturnValue (
            true, resetSustains[static_cast<std::size_t> (padIndex)]);
        releaseSlider.setDoubleClickReturnValue (
            true, resetReleases[static_cast<std::size_t> (padIndex)]);
        velocitySemitonesSlider.setDoubleClickReturnValue (true, 0.0);
        velocityCentsSlider.setDoubleClickReturnValue (true, 0.0);
        velocityCutoffSlider.setDoubleClickReturnValue (true, 0.0);
        randomSemitonesSlider.setDoubleClickReturnValue (true, 0.0);
        randomCentsSlider.setDoubleClickReturnValue (true, 0.0);
        randomCutoffSlider.setDoubleClickReturnValue (true, 0.0);
        filterCutoffSlider.setDoubleClickReturnValue (
            true, resetFilterCutoffs[static_cast<std::size_t> (padIndex)]);
        filterResonanceSlider.setDoubleClickReturnValue (
            true, resetFilterResonances[static_cast<std::size_t> (padIndex)]);
        filterDriveSlider.setDoubleClickReturnValue (
            true, resetFilterDrives[static_cast<std::size_t> (padIndex)]);
        highPassSlider.setDoubleClickReturnValue (
            true, resetHighPassCutoffs[static_cast<std::size_t> (padIndex)]);
        compressorThresholdSlider.setDoubleClickReturnValue (
            true, resetCompressorThresholds[static_cast<std::size_t> (padIndex)]);
        compressorRatioSlider.setDoubleClickReturnValue (
            true, resetCompressorRatios[static_cast<std::size_t> (padIndex)]);
        compressorAttackSlider.setDoubleClickReturnValue (
            true, resetCompressorAttacks[static_cast<std::size_t> (padIndex)]);
        compressorReleaseSlider.setDoubleClickReturnValue (
            true, resetCompressorReleases[static_cast<std::size_t> (padIndex)]);
        compressorKneeSlider.setDoubleClickReturnValue (
            true, resetCompressorKnees[static_cast<std::size_t> (padIndex)]);
        compressorGainSlider.setDoubleClickReturnValue (
            true, resetCompressorGains[static_cast<std::size_t> (padIndex)]);
        saturationSlider.setDoubleClickReturnValue (
            true, resetSaturationAmounts[static_cast<std::size_t> (padIndex)]);
        hardClipSlider.setDoubleClickReturnValue (
            true, resetHardClipAmounts[static_cast<std::size_t> (padIndex)]);
    }

    void configureSlider (juce::Slider& slider,
                          juce::Label& label,
                          const juce::String& labelText,
                          double minimum,
                          double maximum,
        double interval)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 72, 14);
        slider.setRange (minimum, maximum, interval);
        slider.setMouseDragSensitivity (80);
        slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff5fa3d1));
        slider.setColour (juce::Slider::textBoxTextColourId,
                          knobValueColour);
        slider.setColour (juce::Slider::textBoxBackgroundColourId,
                          juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxOutlineColourId,
                          juce::Colours::transparentBlack);

        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centredTop);
        label.setColour (juce::Label::textColourId, knobLabelColour);
        label.setFont (makeKnobLabelFont());
        addAndMakeVisible (slider);
        addAndMakeVisible (label);
    }

    static void setKnobAccent (juce::Slider& slider, juce::Colour colour)
    {
        slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    }

    void configureComboBox (juce::ComboBox& combo,
                            juce::Label& label,
                            const juce::String& labelText)
    {
        combo.setJustificationType (juce::Justification::centred);
        combo.setColour (juce::ComboBox::backgroundColourId,
                         raisedPanelColour.darker (0.12f));
        combo.setColour (juce::ComboBox::textColourId,
                         mutedTextColour.brighter (0.18f));
        combo.setColour (juce::ComboBox::outlineColourId, lineColour);
        combo.setColour (juce::ComboBox::arrowColourId,
                         juce::Colour (0xff5fa3d1));
        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centredTop);
        label.setColour (juce::Label::textColourId, knobLabelColour);
        label.setFont (makeKnobLabelFont());
        addAndMakeVisible (combo);
        addAndMakeVisible (label);
    }

    static void layoutKnob (juce::Label& label,
                            juce::Slider& slider,
                            juce::Rectangle<int> bounds)
    {
        label.setBounds (bounds.removeFromTop (13));
        slider.setBounds (bounds);
    }

    static void layoutCombo (juce::Label& label,
                             juce::ComboBox& combo,
                             juce::Rectangle<int> bounds)
    {
        label.setBounds (bounds.removeFromTop (13));
        combo.setBounds (bounds.withSizeKeepingCentre (
            juce::jmax (50, bounds.getWidth()), 27));
    }

    SVDrummerAudioProcessor& processor;
    SVDrummerWaveformEditor waveformEditor;
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetAmpCurves {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads>
        resetAmpDecayCurves {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads>
        resetAmpReleaseCurves {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetPadPans {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetPadTunes {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetChokeGroups {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetAttacks {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetDecays {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetSustains {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetReleases {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetFilterCutoffs {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetFilterResonances {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetFilterDrives {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetHighPassCutoffs {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetCompressorThresholds {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetCompressorRatios {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetCompressorAttacks {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetCompressorReleases {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetCompressorKnees {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetCompressorGains {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetSaturationAmounts {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetHardClipAmounts {};
    std::uint64_t resetValuesRevision =
        (std::numeric_limits<std::uint64_t>::max)();
    int padIndex = 0;
    bool updating = false;
    juce::Label titleLabel;
    juce::Label pathLabel;
    juce::Label outputLabel;
    juce::Label curveLabel;
    juce::Label decayCurveLabel;
    juce::Label releaseCurveLabel;
    juce::Label panLabel;
    juce::Label tuneLabel;
    juce::Label chokeLabel;
    juce::Label attackLabel;
    juce::Label decayLabel;
    juce::Label sustainLabel;
    juce::Label releaseLabel;
    juce::Label velocitySemitonesLabel;
    juce::Label velocityCentsLabel;
    juce::Label velocityCutoffLabel;
    juce::Label randomSemitonesLabel;
    juce::Label randomCentsLabel;
    juce::Label randomCutoffLabel;
    juce::Label ampPageLabel;
    juce::Label modPageLabel;
    juce::Label filterCutoffLabel;
    juce::Label filterResonanceLabel;
    juce::Label filterDriveLabel;
    juce::Label filterTypeLabel;
    juce::Label filterSlopeLabel;
    juce::Label highPassLabel;
    juce::Label compressorThresholdLabel;
    juce::Label compressorRatioLabel;
    juce::Label compressorAttackLabel;
    juce::Label compressorReleaseLabel;
    juce::Label compressorKneeLabel;
    juce::Label compressorGainLabel;
    juce::Label saturationLabel;
    juce::Label hardClipLabel;
    SVDrummerEnvelopeSlider curveSlider;
    SVDrummerEnvelopeSlider decayCurveSlider;
    SVDrummerEnvelopeSlider releaseCurveSlider;
    SVDrummerEnvelopeSlider panSlider;
    SVDrummerEnvelopeSlider tuneSlider;
    SVDrummerEnvelopeSlider chokeSlider;
    SVDrummerEnvelopeSlider attackSlider;
    SVDrummerEnvelopeSlider decaySlider;
    SVDrummerEnvelopeSlider sustainSlider;
    SVDrummerEnvelopeSlider releaseSlider;
    SVDrummerEnvelopeSlider velocitySemitonesSlider;
    SVDrummerEnvelopeSlider velocityCentsSlider;
    SVDrummerEnvelopeSlider velocityCutoffSlider;
    SVDrummerEnvelopeSlider randomSemitonesSlider;
    SVDrummerEnvelopeSlider randomCentsSlider;
    SVDrummerEnvelopeSlider randomCutoffSlider;
    SVDrummerEnvelopeSlider filterCutoffSlider;
    SVDrummerEnvelopeSlider filterResonanceSlider;
    SVDrummerEnvelopeSlider filterDriveSlider;
    SVDrummerWheelComboBox filterTypeBox;
    SVDrummerWheelComboBox filterSlopeBox;
    SVDrummerWheelComboBox outputBox;
    SVDrummerEnvelopeSlider highPassSlider;
    SVDrummerEnvelopeSlider compressorThresholdSlider;
    SVDrummerEnvelopeSlider compressorRatioSlider;
    SVDrummerEnvelopeSlider compressorAttackSlider;
    SVDrummerEnvelopeSlider compressorReleaseSlider;
    SVDrummerEnvelopeSlider compressorKneeSlider;
    SVDrummerEnvelopeSlider compressorGainSlider;
    SVDrummerEnvelopeSlider saturationSlider;
    SVDrummerEnvelopeSlider hardClipSlider;
    juce::TextButton reverseButton { "REVERSE" };
    juce::TextButton loopButton { "LOOP" };
    juce::TextButton loopModeButton { "NORMAL" };
    juce::TextButton snapButton { "SNAP" };
    SVDrummerLedButton filterEnableButton { "Filter on or off" };
    SVDrummerLedButton compressorButton { "Compressor on or off" };
    SVDrummerLedButton saturationEnableButton { "Saturation on or off" };
    SVDrummerLedButton ampPageButton {
        "Show envelope controls", modulationKnobColour };
    SVDrummerLedButton modPageButton {
        "Show modulation controls", modulationKnobColour };
    juce::TextButton clearButton { "X" };
    juce::Rectangle<int> controlsBounds;
    juce::Rectangle<int> ampSectionBounds;
    juce::Rectangle<int> filterSectionBounds;
    juce::Rectangle<int> compressorSectionBounds;
    juce::Rectangle<int> saturationSectionBounds;
    bool ampPageVisible = true;
};

class SVDrummerMixerChannel final : public juce::Component
{
public:
    SVDrummerMixerChannel (SVDrummerAudioProcessor& owner, int padNumber)
        : processor (owner), padIndex (padNumber), accent (getPadColour (padNumber))
    {
        configureFader (volumeFader, "VOL", volumeLabel,
                        -60.0, 6.0, 0.1, 0.0);
        volumeFader.setSkewFactorFromMidPoint (-12.0);
        volumeFader.textFromValueFunction = [] (double value)
        {
            return value <= -59.95 ? juce::String ("-inf dB")
                                   : juce::String (value, 1) + " dB";
        };
        configureFader (panFader, "PAN", panLabel,
                        -1.0, 1.0, 0.01, 0.0);
        panFader.getProperties().set ("svMixerBipolar", true);
        panFader.textFromValueFunction = [] (double value)
        {
            if (std::abs (value) < 0.005)
                return juce::String ("Centre");

            return juce::String (juce::roundToInt (std::abs (value) * 100.0))
                 + (value < 0.0 ? "% L" : "% R");
        };
        configureFader (delaySendFader, "DLY", delaySendLabel,
                        0.0, 1.0, 0.01, 0.0);
        configureFader (reverbSendFader, "REV", reverbSendLabel,
                        0.0, 1.0, 0.01, 0.0);

        const auto percentageText = [] (double value)
        {
            return juce::String (juce::roundToInt (value * 100.0)) + "%";
        };
        delaySendFader.textFromValueFunction = percentageText;
        reverbSendFader.textFromValueFunction = percentageText;

        volumeFader.onValueChange = [this]
        {
            if (! updating)
                processor.setPadVolumeDb (
                    padIndex, static_cast<float> (volumeFader.getValue()));
        };
        panFader.onValueChange = [this]
        {
            if (! updating)
                processor.setPadPan (
                    padIndex, static_cast<float> (panFader.getValue()));
        };
        delaySendFader.onValueChange = [this]
        {
            if (! updating)
                processor.setPadDelaySend (
                    padIndex, static_cast<float> (delaySendFader.getValue()));
        };
        reverbSendFader.onValueChange = [this]
        {
            if (! updating)
                processor.setPadReverbSend (
                    padIndex, static_cast<float> (reverbSendFader.getValue()));
        };

        for (int output = 0;
             output <= SVDrummerAudioProcessor::numberOfPadOutputBuses;
             ++output)
        {
            outputBox.addItem (
                SVDrummerAudioProcessor::getPadOutputBusName (output),
                output + 1);
        }

        outputBox.setColour (juce::ComboBox::backgroundColourId,
                             raisedPanelColour.darker (0.28f));
        outputBox.setColour (juce::ComboBox::outlineColourId,
                             lineColour.brighter (0.08f));
        outputBox.setColour (juce::ComboBox::textColourId, textColour);
        outputBox.setColour (juce::ComboBox::arrowColourId,
                             accent.brighter (0.15f));
        outputBox.onChange = [this]
        {
            if (! updating)
                processor.setPadOutputBus (
                    padIndex, outputBox.getSelectedItemIndex());
        };
        addAndMakeVisible (outputBox);

        configureToggle (muteButton, "M");
        configureToggle (soloButton, "S");
        muteButton.onClick = [this]
        {
            if (! updating)
                processor.setPadMuted (padIndex, muteButton.getToggleState());
        };
        soloButton.onClick = [this]
        {
            if (! updating)
                processor.setPadSoloed (padIndex, soloButton.getToggleState());
        };

        syncFromProcessor();
    }

    void syncFromProcessor()
    {
        const juce::ScopedValueSetter<bool> setter (updating, true);
        volumeFader.setValue (processor.getPadVolumeDb (padIndex),
                              juce::dontSendNotification);
        panFader.setValue (processor.getPadPan (padIndex),
                           juce::dontSendNotification);
        delaySendFader.setValue (processor.getPadDelaySend (padIndex),
                                 juce::dontSendNotification);
        reverbSendFader.setValue (processor.getPadReverbSend (padIndex),
                                  juce::dontSendNotification);
        outputBox.setSelectedItemIndex (processor.getPadOutputBus (padIndex),
                                        juce::dontSendNotification);
        muteButton.setToggleState (processor.isPadMuted (padIndex),
                                   juce::dontSendNotification);
        soloButton.setToggleState (processor.isPadSoloed (padIndex),
                                   juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (raisedPanelColour.darker (0.30f));
        g.fillRoundedRectangle (bounds, 3.5f);
        g.setColour (lineColour.brighter (0.02f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.5f, 1.0f);

        auto header = getLocalBounds().removeFromTop (21).toFloat();
        g.setColour (accent.withAlpha (0.20f));
        g.fillRoundedRectangle (header.reduced (1.0f), 3.0f);
        g.setColour (accent.brighter (0.24f));
        g.fillRect (header.getX() + 1.0f, header.getBottom() - 2.0f,
                    header.getWidth() - 2.0f, 2.0f);
        g.setColour (textColour);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("PAD " + juce::String (padIndex + 1),
                    header.toNearestInt(), juce::Justification::centred,
                    false);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (processor.getPadSample (padIndex) != nullptr)
            return;

        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.5f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (5);
        area.removeFromTop (19);
        auto faderRow = area.removeFromTop (
            juce::jmax (55, area.getHeight() - 27));
        constexpr int gap = 2;
        const int cellWidth = (faderRow.getWidth() - gap * 3) / 4;
        const int faderContentWidth = cellWidth * 4 + gap * 3;
        faderRow = faderRow.withSizeKeepingCentre (
            faderContentWidth, faderRow.getHeight());

        layoutFader (faderRow.removeFromLeft (cellWidth),
                     volumeFader, volumeLabel);
        faderRow.removeFromLeft (gap);
        layoutFader (faderRow.removeFromLeft (cellWidth),
                     panFader, panLabel);
        faderRow.removeFromLeft (gap);
        layoutFader (faderRow.removeFromLeft (cellWidth),
                     delaySendFader, delaySendLabel);
        faderRow.removeFromLeft (gap);
        layoutFader (faderRow.removeFromLeft (cellWidth),
                     reverbSendFader, reverbSendLabel);

        area.removeFromTop (3);
        auto footer = area.removeFromTop (21);
        const int buttonWidth = 20;
        soloButton.setBounds (footer.removeFromRight (buttonWidth));
        footer.removeFromRight (3);
        muteButton.setBounds (footer.removeFromRight (buttonWidth));
        footer.removeFromRight (4);
        outputBox.setBounds (footer);
    }

private:
    void configureFader (juce::Slider& slider,
                         const juce::String& labelText,
                         juce::Label& label,
                         double minimum,
                         double maximum,
                         double interval,
                         double defaultValue)
    {
        slider.setSliderStyle (juce::Slider::LinearVertical);
        slider.getProperties().set ("svMixerThinTrack", true);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange (minimum, maximum, interval);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setPopupDisplayEnabled (true, false, nullptr);
        slider.setColour (juce::Slider::backgroundColourId,
                          panelColour.darker (0.25f));
        slider.setColour (juce::Slider::trackColourId,
                          accent.withAlpha (0.72f));
        slider.setColour (juce::Slider::thumbColourId,
                          accent.brighter (0.28f));
        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId,
                         mutedTextColour.brighter (0.18f));
        label.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        addAndMakeVisible (slider);
        addAndMakeVisible (label);
    }

    void configureToggle (juce::TextButton& button,
                          const juce::String& text)
    {
        button.setButtonText (text);
        button.setClickingTogglesState (true);
        button.getProperties().set ("svMixerCompact", true);
        button.setColour (juce::TextButton::buttonColourId,
                          raisedPanelColour.darker (0.12f));
        button.setColour (juce::TextButton::buttonOnColourId,
                          accent.darker (0.28f));
        button.setColour (juce::TextButton::textColourOffId,
                          mutedTextColour.brighter (0.08f));
        button.setColour (juce::TextButton::textColourOnId,
                          juce::Colours::white);
        addAndMakeVisible (button);
    }

    static void layoutFader (juce::Rectangle<int> cell,
                             juce::Slider& slider,
                             juce::Label& label)
    {
        label.setBounds (cell.removeFromBottom (12));
        slider.setBounds (cell);
    }

    SVDrummerAudioProcessor& processor;
    const int padIndex;
    const juce::Colour accent;
    SVDrummerFineWheelSlider volumeFader;
    SVDrummerFineWheelSlider panFader;
    SVDrummerFineWheelSlider delaySendFader;
    SVDrummerFineWheelSlider reverbSendFader;
    juce::Label volumeLabel;
    juce::Label panLabel;
    juce::Label delaySendLabel;
    juce::Label reverbSendLabel;
    SVDrummerWheelComboBox outputBox;
    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    bool updating = false;
};

class SVDrummerGlobalFxPanel final : public juce::Component
{
public:
    explicit SVDrummerGlobalFxPanel (SVDrummerAudioProcessor& owner)
        : processor (owner)
    {
        configureSlider (delayTimeSlider, delayTimeLabel, "TIME",
                         1.0, 2000.0, 1.0);
        configureSlider (delayFeedbackSlider, delayFeedbackLabel, "FEEDBACK",
                         0.0, 0.95, 0.01);
        configureSlider (delayMixSlider, delayMixLabel, "MIX",
                         0.0, 1.0, 0.01);
        configureSlider (delayDuckSlider, delayDuckLabel, "DUCK",
                         0.0, 1.0, 0.01);
        configureSlider (delayDuckAttackSlider, delayDuckAttackLabel,
                         "ATTACK", 0.1, 250.0, 0.1);
        configureSlider (delayDuckReleaseSlider, delayDuckReleaseLabel,
                         "RELEASE", 10.0, 2000.0, 1.0);
        configureSlider (reverbSizeSlider, reverbSizeLabel, "SIZE",
                         0.0, 1.0, 0.01);
        configureSlider (reverbDampingSlider, reverbDampingLabel, "DAMPING",
                         0.0, 1.0, 0.01);
        configureSlider (reverbWidthSlider, reverbWidthLabel, "WIDTH",
                         0.0, 1.0, 0.01);
        configureSlider (reverbMixSlider, reverbMixLabel, "MIX",
                         0.0, 1.0, 0.01);
        configureSlider (reverbDuckSlider, reverbDuckLabel, "DUCK",
                         0.0, 1.0, 0.01);

        for (auto* slider : { &delayTimeSlider, &delayFeedbackSlider,
                              &delayDuckSlider, &delayDuckAttackSlider,
                              &delayDuckReleaseSlider, &delayMixSlider })
            slider->setColour (juce::Slider::rotarySliderFillColourId,
                               delayKnobColour);

        for (auto* slider : { &reverbSizeSlider, &reverbDampingSlider,
                              &reverbWidthSlider, &reverbDuckSlider,
                              &reverbMixSlider })
            slider->setColour (juce::Slider::rotarySliderFillColourId,
                               reverbKnobColour);

        delayTimeSlider.setMouseDragSensitivity (500);

        for (auto* slider : { &delayFeedbackSlider, &delayMixSlider,
                              &delayDuckSlider, &reverbDuckSlider,
                              &reverbSizeSlider, &reverbDampingSlider,
                              &reverbWidthSlider, &reverbMixSlider })
        {
            slider->setMouseDragSensitivity (320);
            slider->setWheelStep (0.01);
            slider->textFromValueFunction = [] (double value)
            {
                return juce::String (juce::roundToInt (value * 100.0)) + "%";
            };
            slider->updateText();
        }

        delayDuckAttackSlider.setMouseDragSensitivity (400);
        delayDuckAttackSlider.setWheelStep (0.5);
        delayDuckAttackSlider.setSkewFactorFromMidPoint (10.0);
        delayDuckAttackSlider.setDoubleClickReturnValue (true, 10.0);
        delayDuckAttackSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, value < 10.0 ? 1 : 0) + " ms";
        };
        delayDuckAttackSlider.updateText();

        delayDuckReleaseSlider.setMouseDragSensitivity (500);
        delayDuckReleaseSlider.setWheelStep (5.0);
        delayDuckReleaseSlider.setSkewFactorFromMidPoint (250.0);
        delayDuckReleaseSlider.setDoubleClickReturnValue (true, 250.0);
        delayDuckReleaseSlider.textFromValueFunction = [] (double value)
        {
            return formatCompactMilliseconds (value);
        };
        delayDuckReleaseSlider.updateText();

        delayDuckSlider.setDoubleClickReturnValue (true, 0.0);
        reverbDuckSlider.setDoubleClickReturnValue (true, 0.0);

        delayEnableButton.onClick = [this]
        {
            if (! updating)
                processor.setGlobalDelayEnabled (
                    delayEnableButton.getToggleState());
        };
        reverbEnableButton.onClick = [this]
        {
            if (! updating)
                processor.setGlobalReverbEnabled (
                    reverbEnableButton.getToggleState());
        };
        delaySyncLabel.setText ("SYNC", juce::dontSendNotification);
        delaySyncLabel.setJustificationType (juce::Justification::centredTop);
        delaySyncLabel.setColour (juce::Label::textColourId, knobLabelColour);
        delaySyncLabel.setFont (makeKnobLabelFont());
        delaySyncButton.onClick = [this]
        {
            if (! updating)
                processor.setGlobalDelaySyncEnabled (
                    delaySyncButton.getToggleState());

            syncFromProcessor();
        };
        delayTimeSlider.onValueChange = [this]
        {
            if (! updating)
            {
                if (processor.isGlobalDelaySyncEnabled())
                    processor.setGlobalDelaySyncDivision (
                        juce::roundToInt (delayTimeSlider.getValue()));
                else
                    processor.setGlobalDelayTimeMs (
                        static_cast<float> (delayTimeSlider.getValue()));
            }
        };
        delayFeedbackSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalDelayFeedback (
                    static_cast<float> (delayFeedbackSlider.getValue()));
        };
        delayMixSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalDelayMix (
                    static_cast<float> (delayMixSlider.getValue()));
        };
        delayDuckSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalDelayDuck (
                    static_cast<float> (delayDuckSlider.getValue()));
        };
        delayDuckAttackSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalDelayDuckAttackMs (
                    static_cast<float> (delayDuckAttackSlider.getValue()));
        };
        delayDuckReleaseSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalDelayDuckReleaseMs (
                    static_cast<float> (delayDuckReleaseSlider.getValue()));
        };
        reverbSizeSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalReverbSize (
                    static_cast<float> (reverbSizeSlider.getValue()));
        };
        reverbDampingSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalReverbDamping (
                    static_cast<float> (reverbDampingSlider.getValue()));
        };
        reverbWidthSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalReverbWidth (
                    static_cast<float> (reverbWidthSlider.getValue()));
        };
        reverbMixSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalReverbMix (
                    static_cast<float> (reverbMixSlider.getValue()));
        };
        reverbDuckSlider.onValueChange = [this]
        {
            if (! updating)
                processor.setGlobalReverbDuck (
                    static_cast<float> (reverbDuckSlider.getValue()));
        };

        addAndMakeVisible (delayEnableButton);
        addAndMakeVisible (reverbEnableButton);
        addAndMakeVisible (delaySyncButton);
        addAndMakeVisible (delaySyncLabel);

        for (int padIndex = 0;
             padIndex < SVDrummerAudioProcessor::numberOfPads;
             ++padIndex)
        {
            auto channel = std::make_unique<SVDrummerMixerChannel> (
                processor, padIndex);
            addAndMakeVisible (*channel);
            mixerChannels[static_cast<std::size_t> (padIndex)] =
                std::move (channel);
        }

        syncFromProcessor();
    }

    void syncFromProcessor()
    {
        const juce::ScopedValueSetter<bool> setter (updating, true);
        delayEnableButton.setToggleState (processor.isGlobalDelayEnabled(),
                                          juce::dontSendNotification);
        const bool syncEnabled = processor.isGlobalDelaySyncEnabled();
        delaySyncButton.setToggleState (syncEnabled,
                                        juce::dontSendNotification);

        if (syncEnabled != displayedDelaySyncMode)
            configureDelayTimeMode (syncEnabled);

        delayTimeSlider.setValue (
            syncEnabled ? processor.getGlobalDelaySyncDivision()
                        : processor.getGlobalDelayTimeMs(),
            juce::dontSendNotification);
        delayFeedbackSlider.setValue (processor.getGlobalDelayFeedback(),
                                      juce::dontSendNotification);
        delayMixSlider.setValue (processor.getGlobalDelayMix(),
                                 juce::dontSendNotification);
        delayDuckSlider.setValue (processor.getGlobalDelayDuck(),
                                  juce::dontSendNotification);
        delayDuckAttackSlider.setValue (
            processor.getGlobalDelayDuckAttackMs(),
            juce::dontSendNotification);
        delayDuckReleaseSlider.setValue (
            processor.getGlobalDelayDuckReleaseMs(),
            juce::dontSendNotification);
        reverbEnableButton.setToggleState (processor.isGlobalReverbEnabled(),
                                           juce::dontSendNotification);
        reverbSizeSlider.setValue (processor.getGlobalReverbSize(),
                                   juce::dontSendNotification);
        reverbDampingSlider.setValue (processor.getGlobalReverbDamping(),
                                      juce::dontSendNotification);
        reverbWidthSlider.setValue (processor.getGlobalReverbWidth(),
                                    juce::dontSendNotification);
        reverbMixSlider.setValue (processor.getGlobalReverbMix(),
                                  juce::dontSendNotification);
        reverbDuckSlider.setValue (processor.getGlobalReverbDuck(),
                                   juce::dontSendNotification);

        for (auto& channel : mixerChannels)
            if (channel != nullptr)
                channel->syncFromProcessor();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (panelColour);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (lineColour);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f),
                                5.0f, 1.0f);

        const auto drawEffectPanel = [&g] (juce::Rectangle<int> bounds,
                                            const juce::String& title,
                                            int titleHeight,
                                            int titleOffsetY = 0)
        {
            g.setColour (raisedPanelColour.darker (0.20f));
            g.fillRoundedRectangle (bounds.toFloat(), 4.0f);
            g.setColour (lineColour.brighter (0.04f));
            g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f),
                                    4.0f, 1.0f);
            g.setColour (sectionHeadingColour);
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            auto titleBounds = bounds.removeFromTop (titleHeight).reduced (12, 0);
            titleBounds.translate (0, titleOffsetY);
            g.drawText (title,
                        titleBounds,
                        juce::Justification::centredLeft, false);
        };

        drawEffectPanel (delayPanelBounds, "DELAY", 18, 2);
        drawEffectPanel (reverbPanelBounds, "REVERB", 18, 2);
        drawEffectPanel (mixerPanelBounds, "MIXER", 28);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14);
        const int gap = 12;
        auto effectsRow = area.removeFromTop (92);
        area.removeFromTop (gap);
        mixerPanelBounds = area;
        const int panelWidth = (effectsRow.getWidth() - gap) / 2;
        delayPanelBounds = effectsRow.removeFromLeft (panelWidth);
        effectsRow.removeFromLeft (gap);
        reverbPanelBounds = effectsRow;

        delayEnableButton.setBounds (delayPanelBounds.getRight() - 28,
                                     delayPanelBounds.getY() + 4, 14, 14);
        reverbEnableButton.setBounds (reverbPanelBounds.getRight() - 28,
                                      reverbPanelBounds.getY() + 4, 14, 14);

        auto delayControls = delayPanelBounds;
        delayControls.removeFromTop (20);
        auto delayRow = juce::Rectangle<int> (458, 66).withCentre (
            { delayControls.getCentreX(), delayControls.getY() + 33 });
        auto syncControl = delayRow.removeFromLeft (49);
        delayRow.removeFromLeft (3);
        syncControl.translate (6, 0);
        auto syncLabelBounds = syncControl.removeFromTop (13);
        syncLabelBounds.translate (0, 7);
        delaySyncLabel.setBounds (syncLabelBounds);
        delaySyncButton.setBounds (
            syncControl.getCentreX() - 7, syncControl.getY() + 12, 14, 14);
        layoutKnobRow (delayRow,
                       { { &delayTimeLabel, &delayTimeSlider },
                         { &delayFeedbackLabel, &delayFeedbackSlider },
                         { &delayDuckLabel, &delayDuckSlider },
                         { &delayDuckAttackLabel, &delayDuckAttackSlider },
                         { &delayDuckReleaseLabel,
                           &delayDuckReleaseSlider },
                         { &delayMixLabel, &delayMixSlider } }, 2);

        auto reverbControls = reverbPanelBounds.reduced (18, 0);
        reverbControls.removeFromTop (20);
        layoutKnobRow (reverbControls,
                       { { &reverbSizeLabel, &reverbSizeSlider },
                         { &reverbDampingLabel, &reverbDampingSlider },
                         { &reverbWidthLabel, &reverbWidthSlider },
                         { &reverbDuckLabel, &reverbDuckSlider },
                         { &reverbMixLabel, &reverbMixSlider } });

        auto mixerArea = mixerPanelBounds.reduced (8);
        mixerArea.removeFromTop (25);
        constexpr int rowGap = 7;
        constexpr int channelGap = 4;
        const int rowHeight = (mixerArea.getHeight() - rowGap) / 2;

        for (int row = 0; row < 2; ++row)
        {
            auto channelRow = mixerArea.removeFromTop (rowHeight);

            if (row == 0)
                mixerArea.removeFromTop (rowGap);

            const int channelWidth =
                (channelRow.getWidth() - channelGap * 7) / 8;

            for (int column = 0; column < 8; ++column)
            {
                const int channelIndex = row * 8 + column;
                auto channelBounds = channelRow.removeFromLeft (
                    column == 7 ? channelRow.getWidth() : channelWidth);
                mixerChannels[static_cast<std::size_t> (channelIndex)]->setBounds (
                    channelBounds);

                if (column < 7)
                    channelRow.removeFromLeft (channelGap);
            }
        }
    }

private:
    struct Knob
    {
        juce::Label* label;
        juce::Slider* slider;
    };

    void configureDelayTimeMode (bool syncEnabled)
    {
        displayedDelaySyncMode = syncEnabled;

        if (syncEnabled)
        {
            delayTimeSlider.setRange (0.0, 11.0, 1.0);
            delayTimeSlider.setSkewFactor (1.0);
            delayTimeSlider.setWheelStep (1.0);
            delayTimeSlider.setDoubleClickReturnValue (true, 5.0);
            delayTimeSlider.textFromValueFunction = [] (double value)
            {
                return SVDrummerAudioProcessor::getDelaySyncDivisionName (
                    juce::roundToInt (value));
            };
        }
        else
        {
            delayTimeSlider.setRange (1.0, 2000.0, 1.0);
            delayTimeSlider.setSkewFactorFromMidPoint (250.0);
            delayTimeSlider.setWheelStep (5.0);
            delayTimeSlider.setDoubleClickReturnValue (true, 250.0);
            delayTimeSlider.textFromValueFunction = [] (double value)
            {
                return formatCompactMilliseconds (value);
            };
        }

        delayTimeSlider.updateText();
    }

    void configureSlider (SVDrummerEnvelopeSlider& slider,
                          juce::Label& label,
                          const juce::String& labelText,
                          double minimum,
                          double maximum,
                          double interval)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 64, 14);
        slider.setRange (minimum, maximum, interval);
        slider.setColour (juce::Slider::rotarySliderFillColourId,
                          juce::Colour (0xff5fa3d1));
        slider.setColour (juce::Slider::textBoxTextColourId,
                          knobValueColour);
        slider.setColour (juce::Slider::textBoxBackgroundColourId,
                          juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxOutlineColourId,
                          juce::Colours::transparentBlack);
        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centredTop);
        label.setColour (juce::Label::textColourId, knobLabelColour);
        label.setFont (makeKnobLabelFont());
        addAndMakeVisible (slider);
        addAndMakeVisible (label);
    }

    static void layoutKnobRow (juce::Rectangle<int> bounds,
                               std::initializer_list<Knob> knobs,
                               int knobGap = 4)
    {
        const int count = static_cast<int> (knobs.size());
        auto row = getKnobRowBounds (bounds, count, knobGap);

        for (const auto& knob : knobs)
        {
            auto cell = row.removeFromLeft (66);
            knob.label->setBounds (cell.removeFromTop (13));
            knob.slider->setBounds (cell);
            row.removeFromLeft (knobGap);
        }
    }

    static juce::Rectangle<int> getKnobRowBounds (
        juce::Rectangle<int> bounds, int count, int knobGap = 4)
    {
        constexpr int knobWidth = 66;
        constexpr int knobHeight = 66;
        const int rowWidth = knobWidth * count
                           + knobGap * juce::jmax (0, count - 1);
        return juce::Rectangle<int> (
            rowWidth, knobHeight).withCentre (
                { bounds.getCentreX(), bounds.getY() + knobHeight / 2 });
    }

    SVDrummerAudioProcessor& processor;
    SVDrummerLedButton delayEnableButton { "Delay on or off" };
    SVDrummerLedButton reverbEnableButton { "Reverb on or off" };
    SVDrummerLedButton delaySyncButton { "Delay tempo sync on or off" };
    juce::Label delaySyncLabel;
    juce::Label delayTimeLabel;
    juce::Label delayFeedbackLabel;
    juce::Label delayMixLabel;
    juce::Label delayDuckLabel;
    juce::Label delayDuckAttackLabel;
    juce::Label delayDuckReleaseLabel;
    juce::Label reverbSizeLabel;
    juce::Label reverbDampingLabel;
    juce::Label reverbWidthLabel;
    juce::Label reverbMixLabel;
    juce::Label reverbDuckLabel;
    SVDrummerEnvelopeSlider delayTimeSlider;
    SVDrummerEnvelopeSlider delayFeedbackSlider;
    SVDrummerEnvelopeSlider delayMixSlider;
    SVDrummerEnvelopeSlider delayDuckSlider;
    SVDrummerEnvelopeSlider delayDuckAttackSlider;
    SVDrummerEnvelopeSlider delayDuckReleaseSlider;
    SVDrummerEnvelopeSlider reverbSizeSlider;
    SVDrummerEnvelopeSlider reverbDampingSlider;
    SVDrummerEnvelopeSlider reverbWidthSlider;
    SVDrummerEnvelopeSlider reverbMixSlider;
    SVDrummerEnvelopeSlider reverbDuckSlider;
    juce::Rectangle<int> delayPanelBounds;
    juce::Rectangle<int> reverbPanelBounds;
    juce::Rectangle<int> mixerPanelBounds;
    std::array<std::unique_ptr<SVDrummerMixerChannel>,
               SVDrummerAudioProcessor::numberOfPads> mixerChannels;
    bool displayedDelaySyncMode = true;
    bool updating = false;
};

class SVDrummerTransportButton final : public juce::Button
{
public:
    SVDrummerTransportButton() : juce::Button ("Sequencer transport")
    {
        setClickingTogglesState (true);
    }

    void mouseUp (const juce::MouseEvent& event) override
    {
        juce::Button::mouseUp (event);

        if (event.getNumberOfClicks() >= 2 && onDoubleClick)
            onDoubleClick();
    }

    void paintButton (juce::Graphics& g,
                      bool highlighted,
                      bool down) override
    {
        const float diameter = static_cast<float> (
            juce::jmin (getWidth(), getHeight())) - 1.0f;
        auto bounds = juce::Rectangle<float> (diameter, diameter)
                          .withCentre (getLocalBounds().toFloat().getCentre());
        auto background = getToggleState() ? juce::Colour (0xff3c9fc1)
                                            : raisedPanelColour;

        if (down)
            background = background.brighter (0.18f);
        else if (highlighted)
            background = background.brighter (0.09f);

        g.setColour (background);
        g.fillEllipse (bounds);
        g.setColour (lineColour.brighter (highlighted ? 0.22f : 0.0f));
        g.drawEllipse (bounds.reduced (0.5f), 1.2f);

        const auto icon = bounds.reduced (bounds.getWidth() * 0.31f);
        g.setColour (textColour);

        if (getToggleState())
        {
            const float side = juce::jmin (icon.getWidth(), icon.getHeight());
            g.fillRoundedRectangle (
                juce::Rectangle<float> (side, side).withCentre (icon.getCentre()), 1.0f);
        }
        else
        {
            const auto centre = icon.getCentre();
            const float iconSize = juce::jmin (icon.getWidth(), icon.getHeight());
            juce::Path triangle;
            triangle.addTriangle (
                centre.x - iconSize / 3.0f, centre.y - iconSize * 0.5f,
                centre.x - iconSize / 3.0f, centre.y + iconSize * 0.5f,
                centre.x + iconSize * 2.0f / 3.0f, centre.y);
            g.fillPath (triangle);
        }
    }

    std::function<void()> onDoubleClick;
};

class SVDrummerPatternSlot final : public juce::Component,
                                   public juce::FileDragAndDropTarget,
                                   public juce::DragAndDropTarget
{
public:
    SVDrummerPatternSlot (SVDrummerAudioProcessor& owner,
                          int slotIndex,
                          std::function<void()> libraryChanged,
                          std::function<void()> loadCompletedCallback)
        : processor (owner),
          patternIndex (slotIndex),
          onPatternLibraryChanged (std::move (libraryChanged)),
          onLoadCompleted (std::move (loadCompletedCallback))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        const bool selected = processor.getCurrentPatternIndex() == patternIndex;
        const bool hasSteps = processor.patternHasSteps (patternIndex);
        const int midiNote = processor.getPatternMidiNote (patternIndex);
        const bool hasMidiAssignment = midiNote >= 0;
        auto background = hasMidiAssignment
                            ? (selected ? juce::Colour (0xff405a73)
                                        : raisedPanelColour)
                            : panelColour.darker (0.12f);

        if (dropHighlight)
            background = background.brighter (0.24f);

        g.setColour (background);
        g.fillRoundedRectangle (bounds, 2.5f);
        g.setColour (selected ? juce::Colour (0xff72b8e5) : lineColour);
        g.drawRoundedRectangle (bounds, 2.5f, selected ? 1.6f : 1.0f);

        auto textArea = getLocalBounds().reduced (2, 1);
        auto numberArea = textArea.removeFromTop (textArea.getHeight() * 56 / 100);
        g.setColour ((hasMidiAssignment || hasSteps)
                         ? textColour
                         : mutedTextColour.withAlpha (0.55f));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (juce::String (patternIndex + 1),
                    numberArea, juce::Justification::centred);

        g.setColour (midiNote >= 0 ? textColour.withAlpha (0.90f)
                                   : mutedTextColour.withAlpha (0.88f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawFittedText (
            midiNote >= 0
                ? juce::MidiMessage::getMidiNoteName (midiNote, true, true, 4)
                : juce::String ("OFF"),
            textArea, juce::Justification::centred, 1);

        if (hasSteps)
        {
            constexpr float dotSize = 5.5f;
            g.setColour (juce::Colour (0xffdc7d83));
            g.fillEllipse (bounds.getRight() - dotSize - 2.5f,
                           bounds.getY() + 2.5f, dotSize, dotSize);
        }
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        if (event.mods.isRightButtonDown())
        {
            showMenu();
            return;
        }

        processor.selectPattern (patternIndex);
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& event,
                         const juce::MouseWheelDetails& wheel) override
    {
        if (wheel.deltaY == 0.0f)
        {
            juce::Component::mouseWheelMove (event, wheel);
            return;
        }

        int note = processor.getPatternMidiNote (patternIndex);

        if (note < 0)
            note = 60 + patternIndex;
        else
            note += wheel.deltaY > 0.0f ? 1 : -1;

        processor.setPatternMidiNote (patternIndex, juce::jlimit (0, 127, note));
        repaint();
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() > 0
            && (SVDrummerAudioProcessor::isSupportedPatternFile (
                    juce::File (files[0]))
                || SVDrummerAudioProcessor::isSupportedPatternSetFile (
                    juce::File (files[0]))
                || SVDrummerAudioProcessor::isSupportedProjectFile (
                    juce::File (files[0])));
    }

    void fileDragEnter (const juce::StringArray&, int, int) override
    {
        dropHighlight = true;
        repaint();
    }

    void fileDragExit (const juce::StringArray&) override
    {
        dropHighlight = false;
        repaint();
    }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropHighlight = false;

        if (files.size() > 0)
            loadPattern (juce::File (files[0]));
    }

    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        const juce::File file (details.description.toString());
        return SVDrummerAudioProcessor::isSupportedPatternFile (file)
            || SVDrummerAudioProcessor::isSupportedPatternSetFile (file)
            || SVDrummerAudioProcessor::isSupportedProjectFile (file);
    }

    void itemDragEnter (const SourceDetails&) override
    {
        dropHighlight = true;
        repaint();
    }

    void itemDragExit (const SourceDetails&) override
    {
        dropHighlight = false;
        repaint();
    }

    void itemDropped (const SourceDetails& details) override
    {
        dropHighlight = false;
        loadPattern (juce::File (details.description.toString()));
    }

private:
    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Save Pattern",
                      processor.isPatternAssigned (patternIndex), false);
        menu.addItem (9, "Save Pattern As...",
                      processor.isPatternAssigned (patternIndex), false);
        menu.addSeparator();
        menu.addItem (4, "Copy",
                      processor.isPatternAssigned (patternIndex));
        menu.addItem (5, "Paste",
                      processor.canPastePatternSlot());
        menu.addItem (8, "Random");
        menu.addItem (6, "Clear",
                      processor.patternHasSteps (patternIndex));
        menu.addItem (7, "Undo Last Operation",
                      processor.canUndoPatternOperation (patternIndex));
        if (processor.patternHasSteps (patternIndex))
        {
            menu.addSeparator();
            menu.addItem (10, "Export Pattern as MIDI...");
        }
        menu.addSeparator();
        menu.addItem (2, "MIDI Note Off", true,
                      processor.getPatternMidiNote (patternIndex) < 0);
        menu.addItem (3, "Use Default MIDI Note");

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        menu.showMenuAsync (
            juce::PopupMenu::Options().withTargetComponent (this),
            [safeThis] (int result)
            {
                if (safeThis == nullptr || result == 0)
                    return;

                if (result == 1)
                    safeThis->saveToLibrary (false);
                else if (result == 9)
                    safeThis->saveToLibrary (true);
                else if (result == 4)
                    safeThis->processor.copyPatternSlot (
                        safeThis->patternIndex);
                else if (result == 5)
                    safeThis->pastePatternWithConfirmation();
                else if (result == 8)
                    safeThis->processor.randomisePatternSlot (
                        safeThis->patternIndex);
                else if (result == 6)
                    safeThis->clearPatternWithConfirmation();
                else if (result == 7)
                    safeThis->processor.undoPatternOperation (
                        safeThis->patternIndex);
                else if (result == 10)
                    safeThis->exportPatternAsMidi();
                else if (result == 2)
                    safeThis->processor.setPatternMidiNote (
                        safeThis->patternIndex, -1);
                else if (result == 3)
                    safeThis->processor.setPatternMidiNote (
                        safeThis->patternIndex, 60 + safeThis->patternIndex);

                safeThis->repaint();
            });
    }

    void exportPatternAsMidi()
    {
        auto midiDirectory = processor.getPortableMidiDirectory();
        midiDirectory.createDirectory();
        const auto initialFile = midiDirectory.getChildFile (
            "Pattern " + juce::String (patternIndex + 1) + ".mid");

        midiExportChooser = std::make_unique<juce::FileChooser> (
            "Export SV-Drummer Pattern as MIDI", initialFile, "*.mid", true);

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        midiExportChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("mid"))
                    resultFile = resultFile.withFileExtension ("mid");

                const auto result = safeThis->processor.exportPatternToMidiFile (
                    safeThis->patternIndex, resultFile);

                if (result.failed())
                {
                    juce::AlertWindow::showMessageBoxAsync (
                        juce::MessageBoxIconType::WarningIcon,
                        "SV-Drummer MIDI Export Failed",
                        result.getErrorMessage());
                }
            });
    }

    void saveToLibrary (bool saveAs)
    {
        const auto currentFile = processor.getPatternFile (patternIndex);

        if (! saveAs && currentFile != juce::File())
        {
            savePatternFile (currentFile);
            return;
        }

        auto patternsDirectory = processor.getPortablePatternsDirectory()
                                          .getChildFile ("Patterns");
        patternsDirectory.createDirectory();
        const auto genericName = "Pattern "
            + juce::String (patternIndex + 1).paddedLeft ('0', 2);
        auto initialName = processor.getPatternName (patternIndex);

        if (initialName.isEmpty())
            initialName = genericName;

        auto initialFile = saveAs ? juce::File() : currentFile;

        if (initialFile == juce::File())
            initialFile = patternsDirectory.getChildFile (
                initialName + ".svpattern");

        patternSaveChooser = std::make_unique<juce::FileChooser> (
            "Save SV-Drummer Pattern", initialFile, "*.svpattern", true);

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        patternSaveChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("svpattern"))
                    resultFile = resultFile.withFileExtension ("svpattern");

                safeThis->savePatternFile (resultFile);
            });
    }

    void savePatternFile (const juce::File& file)
    {
        const auto result = processor.savePatternSlotToFile (
            patternIndex, file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer Pattern Not Saved",
                result.getErrorMessage());
        }
        else if (onPatternLibraryChanged)
        {
            onPatternLibraryChanged();
        }
    }

    void loadPattern (const juce::File& file)
    {
        if (SVDrummerAudioProcessor::isSupportedProjectFile (file))
        {
            loadProjectWithConfirmation (file);
            return;
        }

        if (SVDrummerAudioProcessor::isSupportedPatternSetFile (file))
        {
            loadPatternSetWithConfirmation (file);
            return;
        }

        if (! processor.patternHasSteps (patternIndex))
        {
            finishLoadingPattern (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Pattern?",
            "Pattern " + juce::String (patternIndex + 1)
                + " already contains steps. Replace it?\n\n"
                + file.getFileNameWithoutExtension(),
            "Replace", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingPattern (file);
                }));
    }

    void finishLoadingPattern (const juce::File& file)
    {
        const auto result = processor.loadPatternIntoSlot (patternIndex, file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Pattern:\n\n" + result.getErrorMessage());
        }

        repaint();
    }

    void loadProjectWithConfirmation (const juce::File& file)
    {
        if (! processor.kitHasSamples() && ! processor.patternSetHasSteps())
        {
            finishLoadingProject (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Current Project?",
            "Loading this Project will replace the complete Kit and Pattern Set.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Project", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingProject (file);
                }));
    }

    void finishLoadingProject (const juce::File& file)
    {
        const auto result = processor.loadProjectFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Project:\n\n" + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }

        repaint();
    }

    void pastePatternWithConfirmation()
    {
        if (! processor.patternHasSteps (patternIndex))
        {
            processor.pastePatternSlot (patternIndex);
            repaint();
            return;
        }

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Pattern?",
            "Pattern " + juce::String (patternIndex + 1)
                + " already contains steps. Replace it?",
            "Replace", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                    {
                        safeThis->processor.pastePatternSlot (
                            safeThis->patternIndex);
                        safeThis->repaint();
                    }
                }));
    }

    void clearPatternWithConfirmation()
    {
        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Clear Pattern?",
            "Clear all sixteen Sequences from Pattern "
                + juce::String (patternIndex + 1)
                + "?\n\nLane timing and the Pattern MIDI note will remain unchanged.",
            "Clear", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                    {
                        safeThis->processor.clearPatternSlot (
                            safeThis->patternIndex);
                        safeThis->repaint();
                    }
                }));
    }

    void loadPatternSetWithConfirmation (const juce::File& file)
    {
        if (! processor.patternSetHasSteps())
        {
            finishLoadingPatternSet (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerPatternSlot> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Pattern Set?",
            "Loading this Pattern Set will replace all sixteen Patterns.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Pattern Set", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingPatternSet (file);
                }));
    }

    void finishLoadingPatternSet (const juce::File& file)
    {
        const auto result = processor.loadPatternSetFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Pattern Set:\n\n" + result.getErrorMessage());
        }
        repaint();
    }

    SVDrummerAudioProcessor& processor;
    int patternIndex = 0;
    std::function<void()> onPatternLibraryChanged;
    std::function<void()> onLoadCompleted;
    std::unique_ptr<juce::FileChooser> patternSaveChooser;
    std::unique_ptr<juce::FileChooser> midiExportChooser;
    bool dropHighlight = false;
};

class SVDrummerSequencerPanel final : public juce::Component
{
public:
    SVDrummerSequencerPanel (SVDrummerAudioProcessor& owner,
                             std::function<void()> patternLibraryChanged,
                             std::function<void (int)> laneSelectionChanged,
                             std::function<void()> loadCompletedCallback)
        : processor (owner),
          onPatternLibraryChanged (std::move (patternLibraryChanged)),
          onLaneSelectionChanged (std::move (laneSelectionChanged)),
          onLoadCompleted (std::move (loadCompletedCallback))
    {
        enableButton.onClick = [this]
        {
            const auto midiMode = processor.getPatternMidiMode();

            if (midiMode != SVDrummerAudioProcessor::PatternMidiMode::select)
            {
                if (processor.isSequencerEnabled())
                    processor.stopPatternMidiPlayback();

                syncFromProcessor();
                return;
            }

            processor.setSequencerEnabled (enableButton.getToggleState());
            syncFromProcessor();
        };
        enableButton.onDoubleClick = [this]
        {
            processor.stopAllPlayback();
            syncFromProcessor();
        };

        configureLabel (midiModeLabel, "MIDI MODE");
        midiModeButton.setClickingTogglesState (false);
        midiModeButton.setColour (juce::TextButton::buttonColourId,
                                  raisedPanelColour);
        midiModeButton.setColour (juce::TextButton::buttonOnColourId,
                                  juce::Colour (0xff3e536a));
        midiModeButton.onClick = [this]
        {
            const int nextMode =
                (static_cast<int> (processor.getPatternMidiMode()) + 1) % 3;
            processor.setPatternMidiMode (
                static_cast<SVDrummerAudioProcessor::PatternMidiMode> (nextMode));
            syncFromProcessor();
        };

        configureLabel (syncModeLabel, "SYNC MODE");
        syncModeButton.setClickingTogglesState (false);
        syncModeButton.setColour (juce::TextButton::textColourOffId,
                                  juce::Colours::white);
        syncModeButton.onClick = [this]
        {
            const int nextMode =
                (static_cast<int> (processor.getPatternSyncMode()) + 1) % 3;
            processor.setPatternSyncMode (
                static_cast<SVDrummerAudioProcessor::PatternSyncMode> (
                    nextMode));
            syncFromProcessor();
        };

        configureSequencerKnob (lengthSlider, 1.0,
                                static_cast<double> (SVDrummerAudioProcessor::maximumPatternBars));
        lengthSlider.setColour (juce::Slider::textBoxTextColourId,
                                juce::Colours::transparentBlack);
        lengthSlider.textFromValueFunction = [] (double value)
        {
            const int bars = juce::roundToInt (value);
            return juce::String (bars) + (bars == 1 ? " Bar" : " Bars");
        };
        lengthSlider.onValueChange = [this]
        {
            if (updatingControls)
                return;

            processor.setPatternBars (juce::roundToInt (lengthSlider.getValue()));
            updateScrollRange();
            syncLaneControls();
            repaint();
        };

        configureSequencerKnob (viewSlider, 0.0, 2.0);
        viewSlider.setColour (juce::Slider::textBoxTextColourId,
                              juce::Colours::transparentBlack);
        viewSlider.setDoubleClickReturnValue (true, 0.0);
        viewSlider.textFromValueFunction = [] (double value)
        {
            const int index = juce::jlimit (0, 2, juce::roundToInt (value));
            const int bars = index == 0 ? 1 : index == 1 ? 2 : 4;
            return juce::String (bars) + (bars == 1 ? " Bar" : " Bars");
        };
        viewSlider.onValueChange = [this]
        {
            if (! updatingControls)
            {
                const int index = juce::jlimit (
                    0, 2, juce::roundToInt (viewSlider.getValue()));
                visibleBars = index == 0 ? 1 : index == 1 ? 2 : 4;
                updateScrollRange();
                repaint();
            }
        };

        configureSequencerKnob (
            divisionSlider, 0.0,
            static_cast<double> (SVDrummerAudioProcessor::sequencerDivisionCount - 1));
        divisionSlider.setColour (juce::Slider::textBoxTextColourId,
                                  juce::Colours::transparentBlack);
        divisionSlider.textFromValueFunction = [] (double value)
        {
            return SVDrummerAudioProcessor::getSequencerDivisionName (
                juce::roundToInt (value));
        };
        divisionSlider.onValueChange = [this]
        {
            if (updatingControls)
                return;

            processor.setLaneDivision (
                selectedLane, juce::roundToInt (divisionSlider.getValue()));
            syncLaneControls();
            repaint();
        };

        configureSequencerKnob (loopLengthSlider, 1.0, 16.0);
        loopLengthSlider.setColour (juce::Slider::textBoxTextColourId,
                                    juce::Colours::transparentBlack);
        loopLengthSlider.textFromValueFunction = [] (double value)
        {
            const int steps = juce::roundToInt (value);
            return juce::String (steps) + (steps == 1 ? " Step" : " Steps");
        };
        loopLengthSlider.onValueChange = [this]
        {
            if (! updatingControls)
            {
                processor.setLaneLoopLength (
                    selectedLane, juce::roundToInt (loopLengthSlider.getValue()));
                repaint();
            }
        };

        configureSequencerKnob (padVolumeSlider, -60.0, 6.0, 0.1);
        padVolumeSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        padVolumeSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + " dB";
        };
        padVolumeSlider.onValueChange = [this]
        {
            if (! updatingControls)
                processor.setPadVolumeDb (
                    selectedLane, static_cast<float> (padVolumeSlider.getValue()));
            repaint (padVolumeValueBounds);
        };

        configureSequencerKnob (padPanSlider, -1.0, 1.0, 0.01);
        padPanSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        padPanSlider.textFromValueFunction = [] (double value)
        {
            if (std::abs (value) < 0.005)
                return juce::String ("C");

            return value < 0.0 ? "L " + juce::String (std::abs (value), 2)
                               : "R " + juce::String (value, 2);
        };
        padPanSlider.onValueChange = [this]
        {
            if (! updatingControls)
                processor.setPadPan (
                    selectedLane, static_cast<float> (padPanSlider.getValue()));
            repaint (padPanValueBounds);
        };

        configureSequencerKnob (padTuneSlider, -24.0, 24.0, 0.01);
        padTuneSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        padTuneSlider.textFromValueFunction = [] (double value)
        {
            return juce::String (value, 1) + " st";
        };
        padTuneSlider.onValueChange = [this]
        {
            if (! updatingControls)
                processor.setPadTuneSemitones (
                    selectedLane, static_cast<float> (padTuneSlider.getValue()));
            repaint (padTuneValueBounds);
        };

        configureLabel (lengthLabel, "LENGTH");
        configureLabel (viewLabel, "VIEW");
        configureLabel (divisionLabel, "DIV");
        configureLabel (loopLabel, "LOOP");
        configureLabel (nudgeLabel, "NUDGE");
        configureLabel (padVolumeLabel, "PAD VOL");
        configureLabel (padPanLabel, "PAD PAN");
        configureLabel (padTuneLabel, "PAD TUNE");
        configureLabel (padPlaybackModeLabel, "PAD MODE");
        padPlaybackModeButton.setClickingTogglesState (false);
        padPlaybackModeButton.setColour (
            juce::TextButton::textColourOffId, juce::Colours::white);
        padPlaybackModeButton.onClick = [this]
        {
            if (updatingControls)
                return;

            processor.setPadSequencerGated (
                selectedLane,
                ! processor.isPadSequencerGated (selectedLane));
            syncLaneControls();
        };

        for (auto* button : { &nudgeLeftButton, &nudgeRightButton })
        {
            button->setColour (juce::TextButton::buttonColourId,
                               raisedPanelColour);
            button->setColour (juce::TextButton::textColourOffId,
                               knobLabelColour);
            button->getProperties().set ("svNudgeArrow", true);
            button->getProperties().set (
                juce::Identifier ("svDrummerDynamicOutline"), true);
        }

        nudgeLeftButton.onClick = [this]
        {
            processor.nudgeSequenceLane (selectedLane, -1);
            repaint();
        };
        nudgeRightButton.onClick = [this]
        {
            processor.nudgeSequenceLane (selectedLane, 1);
            repaint();
        };

        for (auto* button : { &midiModeButton, &syncModeButton,
                              &laneButton, &nudgeLeftButton,
                              &nudgeRightButton, &padPlaybackModeButton })
            button->getProperties().set (
                juce::Identifier ("svDrummerBrightOutline"), true);

        patternMenuButton.onClick = [this] { showPatternMenu(); };
        patternChainEnableButton.onClick = [this]
        {
            processor.setPatternPlaybackChainEnabled (
                patternChainEnableButton.getToggleState());
            syncFromProcessor();
            repaint();
        };

        laneButton.setInterceptsMouseClicks (false, false);
        laneButton.setColour (juce::TextButton::buttonColourId,
                              getPadColour (selectedLane).withAlpha (0.58f));

        barScroll.setAutoHide (false);
        barScroll.setSingleStepSize (1.0);
        barScroll.setColour (juce::ScrollBar::backgroundColourId, panelColour);
        barScroll.setColour (juce::ScrollBar::thumbColourId,
                             juce::Colour (0xff3c9fc1));
        barScroll.setColour (juce::ScrollBar::trackColourId,
                             raisedPanelColour.darker (0.28f));
        barScroll.onPositionChanged = [this] { repaint(); };

        addAndMakeVisible (enableButton);
        addAndMakeVisible (midiModeLabel);
        addAndMakeVisible (midiModeButton);
        addAndMakeVisible (syncModeLabel);
        addAndMakeVisible (syncModeButton);
        addAndMakeVisible (lengthLabel);
        addAndMakeVisible (lengthSlider);
        addAndMakeVisible (viewLabel);
        addAndMakeVisible (viewSlider);
        addAndMakeVisible (laneButton);
        addAndMakeVisible (divisionLabel);
        addAndMakeVisible (divisionSlider);
        addAndMakeVisible (loopLabel);
        addAndMakeVisible (loopLengthSlider);
        addAndMakeVisible (nudgeLabel);
        addAndMakeVisible (nudgeLeftButton);
        addAndMakeVisible (nudgeRightButton);
        addAndMakeVisible (padVolumeLabel);
        addAndMakeVisible (padVolumeSlider);
        addAndMakeVisible (padPanLabel);
        addAndMakeVisible (padPanSlider);
        addAndMakeVisible (padTuneLabel);
        addAndMakeVisible (padTuneSlider);
        addAndMakeVisible (padPlaybackModeLabel);
        addAndMakeVisible (padPlaybackModeButton);
        addAndMakeVisible (barScroll);
        addAndMakeVisible (patternMenuButton);
        addAndMakeVisible (patternChainEnableButton);

        for (int patternIndex = 0;
             patternIndex < SVDrummerAudioProcessor::numberOfPatterns;
             ++patternIndex)
        {
            patternSlots[static_cast<std::size_t> (patternIndex)]
                = std::make_unique<SVDrummerPatternSlot> (
                    processor, patternIndex, onPatternLibraryChanged,
                    onLoadCompleted);
            addAndMakeVisible (*patternSlots[static_cast<std::size_t> (patternIndex)]);
        }

        updatingControls = true;
        viewSlider.setValue (0.0, juce::dontSendNotification);
        viewSlider.updateText();
        updatingControls = false;
        syncFromProcessor();
    }

    void refresh()
    {
        syncFromProcessor();

        for (auto& slot : patternSlots)
            slot->repaint();

        repaint();
    }

    int getSelectedLane() const noexcept
    {
        return selectedLane;
    }

    void setSelectedLane (int lane)
    {
        selectLane (lane);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (panelColour);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (lineColour);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5.0f, 1.0f);

        auto area = getLocalBounds().reduced (10);

        if (! rulerBounds.isEmpty())
        {
            auto rulerSteps = rulerBounds;
            auto rulerLabel = rulerSteps.removeFromLeft (laneLabelWidth);
            rulerSteps.removeFromLeft (4);
            const int startBar = getStartBar();
            const int barsShown = getBarsShown();
            const float barWidth = static_cast<float> (rulerSteps.getWidth())
                                 / static_cast<float> (juce::jmax (1, barsShown));

            g.setColour (lineColour.brighter (0.08f));
            g.drawHorizontalLine (rulerBounds.getY(),
                                  0.5f, static_cast<float> (getWidth()) - 0.5f);
            g.drawHorizontalLine (rulerBounds.getBottom() - 1,
                                  0.5f, static_cast<float> (getWidth()) - 0.5f);

            g.setColour (mutedTextColour.brighter (0.12f));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText ("LANE", rulerLabel.reduced (4, 0),
                        juce::Justification::centred);

            for (int bar = 0; bar < barsShown; ++bar)
            {
                auto barBounds = juce::Rectangle<float> (
                    static_cast<float> (rulerSteps.getX()) + barWidth * static_cast<float> (bar),
                    static_cast<float> (rulerSteps.getY()), barWidth,
                    static_cast<float> (rulerSteps.getHeight()));
                g.drawText ("BAR " + juce::String (startBar + bar + 1),
                            barBounds.toNearestInt(), juce::Justification::centred);
            }
        }

        drawBeatGrid (g);
        drawSequenceRows (g);
        drawPlayhead (g);
        drawSequencerKnobValues (g);

        auto patternArea = patternBounds;
        auto patternLabel = patternArea.removeFromLeft (laneLabelWidth);
        g.setColour (mutedTextColour);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ("PATTERNS", patternLabel.removeFromTop (18),
                    juce::Justification::centred);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (10);

        auto controls = area.removeFromTop (66);
        controls.translate (0, -3);
        constexpr int transportSize = 45;
        const int controlY = controls.getY()
                           + (controls.getHeight() - transportSize) / 2;
        enableButton.setBounds (
            controls.removeFromLeft (49).withY (controlY).withHeight (transportSize)
                    .withSizeKeepingCentre (transportSize, transportSize));
        controls.removeFromLeft (8);

        auto midiModeGroup = controls.removeFromLeft (74);
        midiModeLabel.setBounds (midiModeGroup.removeFromTop (13));
        midiModeButton.setBounds (
            midiModeGroup.withY (controlY + 6).withHeight (27).reduced (3, 0));
        controls.removeFromLeft (6);

        auto syncModeGroup = controls.removeFromLeft (82);
        syncModeLabel.setBounds (syncModeGroup.removeFromTop (13));
        syncModeButton.setBounds (
            syncModeGroup.withY (controlY + 6).withHeight (27).reduced (3, 0));
        controls.removeFromLeft (6);

        auto placeKnob = [&controls] (juce::Label& label,
                                      juce::Slider& slider,
                                      juce::Rectangle<int>& valueBounds)
        {
            auto group = controls.removeFromLeft (66);
            label.setBounds (group.removeFromTop (13));
            slider.setBounds (group);
            valueBounds = slider.getBounds().removeFromBottom (14);
            controls.removeFromLeft (4);
        };

        placeKnob (lengthLabel, lengthSlider, lengthValueBounds);
        placeKnob (viewLabel, viewSlider, viewValueBounds);
        laneButton.setBounds (controls.removeFromLeft (72)
                                      .withY (controlY + 6).withHeight (27));
        controls.removeFromLeft (8);
        placeKnob (divisionLabel, divisionSlider, divisionValueBounds);
        placeKnob (loopLabel, loopLengthSlider, loopValueBounds);

        auto nudgeGroup = controls.removeFromLeft (58);
        nudgeLabel.setBounds (nudgeGroup.removeFromTop (13));
        auto nudgeButtons = nudgeGroup.withY (controlY + 6).withHeight (27);
        nudgeLeftButton.setBounds (nudgeButtons.removeFromLeft (27));
        nudgeButtons.removeFromLeft (4);
        nudgeRightButton.setBounds (nudgeButtons.removeFromLeft (27));
        controls.removeFromLeft (4);

        auto placePadKnob = [&controls] (juce::Label& label,
                                         juce::Slider& slider,
                                         juce::Rectangle<int>& valueBounds)
        {
            auto group = controls.removeFromLeft (66);
            label.setBounds (group.removeFromTop (13));
            valueBounds = group.removeFromBottom (14);
            slider.setBounds (group);
            controls.removeFromLeft (4);
        };

        placePadKnob (padVolumeLabel, padVolumeSlider, padVolumeValueBounds);
        placePadKnob (padPanLabel, padPanSlider, padPanValueBounds);
        placePadKnob (padTuneLabel, padTuneSlider, padTuneValueBounds);

        auto padModeGroup = controls.removeFromLeft (84);
        padPlaybackModeLabel.setBounds (padModeGroup.removeFromTop (13));
        padPlaybackModeButton.setBounds (
            padModeGroup.withY (controlY + 6).withHeight (27).reduced (2, 0));

        area.removeFromTop (1);
        patternBounds = area.removeFromBottom (46);
        area.removeFromBottom (4);
        auto scrollRow = area.removeFromBottom (8);
        scrollRow.removeFromLeft (laneLabelWidth + 4);
        barScroll.setBounds (scrollRow);
        area.removeFromBottom (3);
        rulerBounds = area.removeFromTop (17);
        sequenceRowsBounds = area;

        const float sequenceRowHeight = static_cast<float> (
                                            sequenceRowsBounds.getHeight())
                                      / static_cast<float> (displayedLaneCount);
        const int patternRowTop = juce::roundToInt (
            static_cast<float> (sequenceRowsBounds.getY())
            + sequenceRowHeight
                * static_cast<float> (patternPlaybackLaneIndex));
        const int patternRowHeight = juce::jmax (
            1, juce::roundToInt (sequenceRowHeight));
        patternChainEnableButton.setBounds (
            sequenceRowsBounds.getX() + 3,
            patternRowTop + juce::jmax (0, (patternRowHeight - 14) / 2),
            14, 14);

        auto patternLayout = patternBounds;
        auto patternLabelArea = patternLayout.removeFromLeft (laneLabelWidth);
        patternLabelArea.removeFromTop (19);
        patternMenuButton.setBounds (
            patternLabelArea.removeFromTop (23).reduced (8, 1));

        auto slotsArea = patternLayout;
        slotsArea.removeFromLeft (4);
        slotsArea = slotsArea.withSizeKeepingCentre (
            slotsArea.getWidth(), juce::jmin (36, slotsArea.getHeight()));
        const float slotWidth = static_cast<float> (slotsArea.getWidth())
                              / static_cast<float> (SVDrummerAudioProcessor::numberOfPatterns);

        for (int patternIndex = 0;
             patternIndex < SVDrummerAudioProcessor::numberOfPatterns;
             ++patternIndex)
        {
            const int left = juce::roundToInt (
                static_cast<float> (slotsArea.getX())
                + slotWidth * static_cast<float> (patternIndex));
            const int right = juce::roundToInt (
                static_cast<float> (slotsArea.getX())
                + slotWidth * static_cast<float> (patternIndex + 1));
            patternSlots[static_cast<std::size_t> (patternIndex)]->setBounds (
                left, slotsArea.getY(), juce::jmax (1, right - left - 2),
                slotsArea.getHeight());
        }
    }

    void mouseDown (const juce::MouseEvent& event) override
    {
        stepGestureActive = false;
        gestureLane = -1;
        lastGestureVisibleStep = -1;

        if (! sequenceRowsBounds.contains (event.getPosition()))
            return;

        const int lane = laneAt (event.position.y);

        if (lane < 0)
            return;

        const bool inLaneHeader =
            event.position.x
                < static_cast<float> (
                    sequenceRowsBounds.getX() + laneLabelWidth);

        if (event.mods.isRightButtonDown() && inLaneHeader)
        {
            if (lane != patternPlaybackLaneIndex)
                selectLane (lane);

            showLaneHeaderMenu (lane, event.getScreenPosition());
            return;
        }

        if (lane == patternPlaybackLaneIndex)
            return;

        selectLane (lane);

        const int visibleStep = visibleStepAt (event.position.x, lane);

        if (visibleStep < 0)
            return;

        if (! event.mods.isLeftButtonDown() && ! event.mods.isRightButtonDown())
            return;

        gestureLane = lane;
        gestureVelocity = event.mods.isRightButtonDown()
                            ? 0
                            : lastDrawVelocity;
        lastGestureVisibleStep = visibleStep;
        stepGestureActive = true;
        applyStepGesture (gestureLane, visibleStep);
    }

    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (! stepGestureActive || gestureLane < 0)
            return;

        const int visibleStep = visibleStepAt (event.position.x, gestureLane);

        if (visibleStep < 0 || visibleStep == lastGestureVisibleStep)
            return;

        const int first = juce::jmin (lastGestureVisibleStep, visibleStep);
        const int last = juce::jmax (lastGestureVisibleStep, visibleStep);

        for (int step = first; step <= last; ++step)
            applyStepGesture (gestureLane, step);

        lastGestureVisibleStep = visibleStep;
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        stepGestureActive = false;
        gestureLane = -1;
        lastGestureVisibleStep = -1;
    }

    void mouseWheelMove (const juce::MouseEvent& event,
                         const juce::MouseWheelDetails& wheel) override
    {
        if (wheel.deltaX != 0.0f
            && sequenceRowsBounds.contains (event.getPosition()))
        {
            float movement = wheel.deltaX;

            if (wheel.isReversed)
                movement = -movement;

            const int direction = movement < 0.0f ? 1 : -1;
            const double now = juce::Time::getMillisecondCounterHiRes();

            if (direction != lastHorizontalWheelDirection
                || now - lastHorizontalWheelStepMilliseconds >= 90.0)
            {
                lastHorizontalWheelDirection = direction;
                lastHorizontalWheelStepMilliseconds = now;
                nudgeVisibleBar (direction);
            }

            return;
        }

        if (wheel.deltaY != 0.0f
            && laneButton.getBounds().contains (event.getPosition()))
        {
            selectLane (selectedLane + (wheel.deltaY < 0.0f ? 1 : -1));
            return;
        }

        if (wheel.deltaY == 0.0f || ! sequenceRowsBounds.contains (event.getPosition()))
        {
            juce::Component::mouseWheelMove (event, wheel);
            return;
        }

        const int lane = laneAt (event.position.y);
        const int visibleStep = visibleStepAt (event.position.x, lane);

        if (lane < 0 || visibleStep < 0)
        {
            juce::Component::mouseWheelMove (event, wheel);
            return;
        }

        const int dataStep = dataStepForVisibleStep (lane, visibleStep);

        if (lane == patternPlaybackLaneIndex)
        {
            const int currentPattern =
                processor.getPatternPlaybackStep (dataStep);
            const int newPattern = juce::jlimit (
                -1, SVDrummerAudioProcessor::numberOfPatterns - 1,
                currentPattern + (wheel.deltaY > 0.0f ? 1 : -1));
            processor.setPatternPlaybackStep (dataStep, newPattern);
            repaint();
            return;
        }

        const int currentVelocity = processor.getSequenceStepVelocity (lane, dataStep);

        if (currentVelocity <= 0)
            return;

        const int wheelStep = event.mods.isShiftDown() ? 1 : 5;
        const int newVelocity = juce::jlimit (
            1, 127,
            currentVelocity + (wheel.deltaY > 0.0f ? wheelStep : -wheelStep));
        processor.setSequenceStepVelocity (lane, dataStep, newVelocity);
        lastDrawVelocity = newVelocity;
        selectLane (lane);
        repaint();
    }

private:
    void showLaneHeaderMenu (int lane, juce::Point<int> screenPosition)
    {
        juce::PopupMenu menu;
        const bool patternLane = lane == patternPlaybackLaneIndex;

        if (patternLane)
        {
            const bool loopEnabled =
                processor.isPatternPlaybackLoopEnabled();
            juce::PopupMenu loopMenu;
            loopMenu.addItem (6, "On", true, loopEnabled);
            loopMenu.addItem (7, "Off", true, ! loopEnabled);
            menu.addSubMenu ("Loop", loopMenu);
            menu.addSeparator();
        }
        else
        {
            menu.addItem (1, "Copy");
            menu.addItem (2, "Paste", processor.canPasteSequenceLane());
            menu.addItem (3, "Random");
            menu.addSeparator();
        }

        menu.addItem (4, "Clear");
        menu.addItem (
            5, "Undo",
            patternLane ? processor.canUndoPatternPlaybackChain()
                        : processor.canUndoSequenceLaneOperation (lane));

        if (! patternLane && processor.sequenceLaneHasSteps (lane))
        {
            menu.addSeparator();
            menu.addItem (8, "Export Lane as MIDI...");
        }

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        menu.showMenuAsync (
            juce::PopupMenu::Options().withTargetScreenArea (
                juce::Rectangle<int> (screenPosition.x, screenPosition.y,
                                      1, 1)),
            [safeThis, lane, patternLane] (int result)
            {
                if (safeThis == nullptr || result == 0)
                    return;

                if (patternLane)
                {
                    if (result == 4)
                        safeThis->processor.clearPatternPlaybackChain();
                    else if (result == 5)
                        safeThis->processor.undoPatternPlaybackChain();
                    else if (result == 6)
                        safeThis->processor.setPatternPlaybackLoopEnabled (
                            true);
                    else if (result == 7)
                        safeThis->processor.setPatternPlaybackLoopEnabled (
                            false);
                }
                else
                {
                    if (result == 1)
                        safeThis->processor.copySequenceLane (lane);
                    else if (result == 2)
                        safeThis->processor.pasteSequenceLane (lane);
                    else if (result == 3)
                        safeThis->processor.randomiseSequenceLane (lane);
                    else if (result == 4)
                        safeThis->processor.clearSequenceLane (lane);
                    else if (result == 5)
                        safeThis->processor.undoSequenceLaneOperation (lane);
                    else if (result == 8)
                        safeThis->chooseLaneMidiExport (lane);

                    safeThis->syncLaneControls();
                }

                safeThis->repaint();
            });
    }

    void showPatternMenu()
    {
        juce::PopupMenu menu;
        bool hasPatternsToExport = false;

        for (int pattern = 0;
             pattern < SVDrummerAudioProcessor::numberOfPatterns;
             ++pattern)
        {
            if (processor.patternHasSteps (pattern))
            {
                hasPatternsToExport = true;
                break;
            }
        }

        menu.addItem (1, "Save Pattern Set");
        menu.addItem (2, "Save Pattern Set As...");
        menu.addSeparator();
        menu.addItem (3, "Load Pattern Set");

        if (hasPatternsToExport)
        {
            menu.addSeparator();
            menu.addItem (4, "Export All Patterns as MIDI...");
        }

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        menu.showMenuAsync (
            juce::PopupMenu::Options().withTargetComponent (&patternMenuButton),
            [safeThis] (int result)
            {
                if (safeThis == nullptr)
                    return;

                if (result == 1)
                    safeThis->savePatternSetToLibrary (false);
                else if (result == 2)
                    safeThis->savePatternSetToLibrary (true);
                else if (result == 3)
                    safeThis->choosePatternSetToLoad();
                else if (result == 4)
                    safeThis->chooseAllPatternsMidiExport();
            });
    }

    void chooseLaneMidiExport (int lane)
    {
        auto midiDirectory = processor.getPortableMidiDirectory();
        midiDirectory.createDirectory();
        const auto initialFile = midiDirectory.getChildFile (
            "Pattern " + juce::String (processor.getCurrentPatternIndex() + 1)
                + " - Lane " + juce::String (lane + 1) + ".mid");

        laneMidiExportChooser = std::make_unique<juce::FileChooser> (
            "Export SV-Drummer Lane as MIDI", initialFile, "*.mid", true);

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        laneMidiExportChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis, lane] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("mid"))
                    resultFile = resultFile.withFileExtension ("mid");

                const auto result =
                    safeThis->processor.exportSequenceLaneToMidiFile (
                        lane, resultFile);

                if (result.failed())
                {
                    juce::AlertWindow::showMessageBoxAsync (
                        juce::MessageBoxIconType::WarningIcon,
                        "SV-Drummer MIDI Export Failed",
                        result.getErrorMessage());
                }
            });
    }

    void chooseAllPatternsMidiExport()
    {
        auto midiDirectory = processor.getPortableMidiDirectory();
        midiDirectory.createDirectory();
        allPatternsMidiExportChooser = std::make_unique<juce::FileChooser> (
            "Choose a Folder for the Exported MIDI Patterns",
            midiDirectory, juce::String(), true);

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        allPatternsMidiExportChooser->launchAsync (
            juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                const auto directory = chooser.getResult();

                if (directory == juce::File())
                    return;

                bool willOverwrite = false;

                for (int pattern = 1;
                     pattern <= SVDrummerAudioProcessor::numberOfPatterns;
                     ++pattern)
                {
                    if (! safeThis->processor.patternHasSteps (pattern - 1))
                        continue;

                    if (directory.getChildFile (
                            "Pattern " + juce::String (pattern) + ".mid")
                            .existsAsFile())
                    {
                        willOverwrite = true;
                        break;
                    }
                }

                if (! willOverwrite)
                {
                    safeThis->finishExportingAllPatterns (directory);
                    return;
                }

                juce::AlertWindow::showOkCancelBox (
                    juce::MessageBoxIconType::QuestionIcon,
                    "Replace Existing MIDI Files?",
                    "One or more non-empty Pattern MIDI files already exist "
                    "in this folder. Replace them?",
                    "Replace", "Cancel", safeThis,
                    juce::ModalCallbackFunction::create (
                        [safeThis, directory] (int result)
                        {
                            if (safeThis != nullptr && result != 0)
                                safeThis->finishExportingAllPatterns (
                                    directory);
                        }));
            });
    }

    void finishExportingAllPatterns (const juce::File& directory)
    {
        const auto result = processor.exportAllPatternsToMidiFiles (directory);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer MIDI Export Failed",
                result.getErrorMessage());
            return;
        }

        int exportedPatterns = 0;

        for (int pattern = 0;
             pattern < SVDrummerAudioProcessor::numberOfPatterns;
             ++pattern)
            if (processor.patternHasSteps (pattern))
                ++exportedPatterns;

        juce::AlertWindow::showMessageBoxAsync (
            juce::MessageBoxIconType::InfoIcon,
            "SV-Drummer MIDI Export Complete",
            juce::String (exportedPatterns)
                + (exportedPatterns == 1
                       ? " non-empty Pattern was exported to:\n\n"
                       : " non-empty Patterns were exported to:\n\n")
                + directory.getFullPathName());
    }

    void savePatternSetToLibrary (bool saveAs)
    {
        const auto currentFile = processor.getCurrentPatternSetFile();

        if (! saveAs && currentFile != juce::File())
        {
            savePatternSetFile (currentFile);
            return;
        }

        auto patternSetsDirectory = processor.getPortablePatternsDirectory()
                                            .getChildFile ("Pattern Sets");
        patternSetsDirectory.createDirectory();
        auto initialName = processor.getCurrentPatternSetName();

        if (initialName.isEmpty())
            initialName = "New Pattern Set";

        auto initialFile = saveAs ? juce::File() : currentFile;

        if (initialFile == juce::File())
            initialFile = patternSetsDirectory.getChildFile (
                initialName + ".svpatternset");

        patternSetSaveChooser = std::make_unique<juce::FileChooser> (
            "Save SV-Drummer Pattern Set", initialFile, "*.svpatternset", true);

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        patternSetSaveChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                auto resultFile = chooser.getResult();

                if (resultFile == juce::File())
                    return;

                if (! resultFile.hasFileExtension ("svpatternset"))
                    resultFile = resultFile.withFileExtension ("svpatternset");

                safeThis->savePatternSetFile (resultFile);
            });
    }

    void savePatternSetFile (const juce::File& file)
    {
        const auto result = processor.savePatternSetToFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer Pattern Set Not Saved",
                result.getErrorMessage());
        }
        else if (onPatternLibraryChanged)
        {
            onPatternLibraryChanged();
        }
    }

    void choosePatternSetToLoad()
    {
        auto patternSetsDirectory = processor.getPortablePatternsDirectory()
                                            .getChildFile ("Pattern Sets");
        patternSetsDirectory.createDirectory();
        patternSetLoadChooser = std::make_unique<juce::FileChooser> (
            "Load SV-Drummer Pattern Set", patternSetsDirectory,
            "*.svpatternset", true);

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        patternSetLoadChooser->launchAsync (
            juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectFiles,
            [safeThis] (const juce::FileChooser& chooser)
            {
                if (safeThis == nullptr)
                    return;

                const auto file = chooser.getResult();

                if (file.existsAsFile())
                    safeThis->loadPatternSetWithConfirmation (file);
            });
    }

    void loadPatternSetWithConfirmation (const juce::File& file)
    {
        if (! processor.patternSetHasSteps())
        {
            finishLoadingPatternSet (file);
            return;
        }

        juce::Component::SafePointer<SVDrummerSequencerPanel> safeThis (this);
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Replace Pattern Set?",
            "Loading this Pattern Set will replace all sixteen Patterns.\n\n"
                + file.getFileNameWithoutExtension(),
            "Load Pattern Set", "Cancel", this,
            juce::ModalCallbackFunction::create (
                [safeThis, file] (int result)
                {
                    if (safeThis != nullptr && result != 0)
                        safeThis->finishLoadingPatternSet (file);
                }));
    }

    void finishLoadingPatternSet (const juce::File& file)
    {
        const auto result = processor.loadPatternSetFromFile (file);

        if (result.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "SV-Drummer",
                "Could not load the Pattern Set:\n\n"
                    + result.getErrorMessage());
        }
        else if (onLoadCompleted)
        {
            onLoadCompleted();
        }
    }

    void drawSequencerKnobValues (juce::Graphics& g)
    {
        g.setColour (knobValueColour);
        g.setFont (makeKnobValueFont());
        g.drawText (lengthSlider.getTextFromValue (lengthSlider.getValue()),
                    lengthValueBounds, juce::Justification::centred, false);
        g.drawText (viewSlider.getTextFromValue (viewSlider.getValue()),
                    viewValueBounds, juce::Justification::centred, false);
        g.drawText (divisionSlider.getTextFromValue (divisionSlider.getValue()),
                    divisionValueBounds, juce::Justification::centred, false);
        g.drawText (loopLengthSlider.getTextFromValue (
                        loopLengthSlider.getValue()),
                    loopValueBounds, juce::Justification::centred, false);
        g.drawText (padVolumeSlider.getTextFromValue (
                        padVolumeSlider.getValue()),
                    padVolumeValueBounds, juce::Justification::centred, false);
        g.drawText (padPanSlider.getTextFromValue (padPanSlider.getValue()),
                    padPanValueBounds, juce::Justification::centred, false);
        g.drawText (padTuneSlider.getTextFromValue (padTuneSlider.getValue()),
                    padTuneValueBounds, juce::Justification::centred, false);
    }

    void configureSequencerKnob (juce::Slider& slider,
                                 double minimum,
                                 double maximum,
                                 double interval = 1.0)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 64, 14);
        slider.setNumDecimalPlacesToDisplay (
            interval < 0.1 ? 2 : interval < 1.0 ? 1 : 0);
        slider.setRange (minimum, maximum, interval);
        slider.setMouseDragSensitivity (80);
        slider.setColour (juce::Slider::rotarySliderFillColourId,
                          juce::Colour (0xff5fa3d1));
        slider.setColour (juce::Slider::textBoxTextColourId,
                          knobValueColour);
        slider.setColour (juce::Slider::textBoxBackgroundColourId,
                          juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxOutlineColourId,
                          juce::Colours::transparentBlack);
    }

    void configureLabel (juce::Label& label, const juce::String& text)
    {
        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, knobLabelColour);
        label.setFont (makeKnobLabelFont());
    }

    void syncFromProcessor()
    {
        updatingControls = true;
        refreshPatternResetValues();
        const bool enabled = processor.isSequencerEnabled();
        const auto midiMode = processor.getPatternMidiMode();
        const bool triggeredMode =
            midiMode != SVDrummerAudioProcessor::PatternMidiMode::select;
        enableButton.setToggleState (enabled, juce::dontSendNotification);

        enableButton.repaint();
        midiModeButton.setToggleState (triggeredMode, juce::dontSendNotification);
        midiModeButton.setColour (
            juce::TextButton::buttonOnColourId,
            midiMode == SVDrummerAudioProcessor::PatternMidiMode::hold
                ? juce::Colour (0xff6a4f7e)
                : juce::Colour (0xff3e536a));
        midiModeButton.setButtonText (
            midiMode == SVDrummerAudioProcessor::PatternMidiMode::gate ? "GATE"
          : midiMode == SVDrummerAudioProcessor::PatternMidiMode::hold ? "HOLD"
                                                                       : "MANUAL");
        const auto syncMode = processor.getPatternSyncMode();
        syncModeButton.setButtonText (
            syncMode == SVDrummerAudioProcessor::PatternSyncMode::bar ? "BAR"
          : syncMode == SVDrummerAudioProcessor::PatternSyncMode::beat ? "BEAT"
                                                                       : "PLAYED");
        syncModeButton.setColour (
            juce::TextButton::buttonColourId,
            syncMode == SVDrummerAudioProcessor::PatternSyncMode::bar
                ? juce::Colour (0xff286f73)
              : syncMode == SVDrummerAudioProcessor::PatternSyncMode::beat
                ? juce::Colour (0xff4f5f86)
                : raisedPanelColour);
        patternChainEnableButton.setToggleState (
            processor.isPatternPlaybackChainEnabled(),
            juce::dontSendNotification);
        lengthSlider.setValue (processor.getPatternBars(), juce::dontSendNotification);
        lengthSlider.updateText();
        viewSlider.updateText();
        updatingControls = false;
        updateScrollRange();
        syncLaneControls();
    }

    void syncLaneControls()
    {
        updatingControls = true;
        refreshPatternResetValues();
        const int division = processor.getLaneDivision (selectedLane);
        divisionSlider.setValue (division, juce::dontSendNotification);
        divisionSlider.updateText();
        loopLengthSlider.setRange (1.0,
                                   static_cast<double> (
                                       processor.getLaneMaximumLoopLength (selectedLane)),
                                   1.0);
        loopLengthSlider.setValue (processor.getLaneLoopLength (selectedLane),
                                   juce::dontSendNotification);
        loopLengthSlider.updateText();
        padVolumeSlider.setValue (processor.getPadVolumeDb (selectedLane),
                                  juce::dontSendNotification);
        padPanSlider.setValue (processor.getPadPan (selectedLane),
                               juce::dontSendNotification);
        padTuneSlider.setValue (processor.getPadTuneSemitones (selectedLane),
                                juce::dontSendNotification);
        padPlaybackModeButton.setButtonText (
            processor.isPadSequencerGated (selectedLane)
                ? "GATED" : "TRIGGER");
        laneButton.setButtonText ("LANE " + juce::String (selectedLane + 1));
        const auto padAccent = getPadColour (selectedLane);
        laneButton.setColour (juce::TextButton::buttonColourId,
                              padAccent.withAlpha (0.58f));
        padPlaybackModeButton.setColour (
            juce::TextButton::buttonColourId,
            padAccent.withAlpha (0.72f));

        for (auto* slider : { &divisionSlider, &loopLengthSlider,
                              &padVolumeSlider, &padPanSlider,
                              &padTuneSlider })
            slider->setColour (juce::Slider::rotarySliderFillColourId,
                               padAccent);

        for (auto* label : { &divisionLabel, &loopLabel, &nudgeLabel,
                             &padVolumeLabel, &padPanLabel, &padTuneLabel,
                             &padPlaybackModeLabel })
            label->setColour (juce::Label::textColourId,
                              knobLabelColour);

        for (auto* button : { &nudgeLeftButton, &nudgeRightButton })
        {
            button->setColour (juce::TextButton::textColourOffId,
                               knobLabelColour);
            button->setColour (juce::TextButton::buttonOnColourId,
                               padAccent);
            button->repaint();
        }
        updatingControls = false;
    }

    void refreshPatternResetValues()
    {
        const auto revision = processor.getPatternChangeRevision();

        if (revision != resetValuesRevision)
        {
            resetLength = processor.getPatternBars();

            for (int lane = 0;
                 lane < SVDrummerAudioProcessor::numberOfPads;
                 ++lane)
            {
                resetDivisions[static_cast<std::size_t> (lane)]
                    = processor.getLaneDivision (lane);
                resetLoopLengths[static_cast<std::size_t> (lane)]
                    = processor.getLaneLoopLength (lane);
                resetPadVolumes[static_cast<std::size_t> (lane)]
                    = processor.getPadVolumeDb (lane);
                resetPadPans[static_cast<std::size_t> (lane)]
                    = processor.getPadPan (lane);
                resetPadTunes[static_cast<std::size_t> (lane)]
                    = processor.getPadTuneSemitones (lane);
            }

            resetValuesRevision = revision;
        }

        lengthSlider.setDoubleClickReturnValue (true, resetLength);
        divisionSlider.setDoubleClickReturnValue (
            true, resetDivisions[static_cast<std::size_t> (selectedLane)]);
        loopLengthSlider.setDoubleClickReturnValue (
            true, resetLoopLengths[static_cast<std::size_t> (selectedLane)]);
        padVolumeSlider.setDoubleClickReturnValue (
            true, resetPadVolumes[static_cast<std::size_t> (selectedLane)]);
        padPanSlider.setDoubleClickReturnValue (
            true, resetPadPans[static_cast<std::size_t> (selectedLane)]);
        padTuneSlider.setDoubleClickReturnValue (
            true, resetPadTunes[static_cast<std::size_t> (selectedLane)]);
    }

    void updateScrollRange()
    {
        const double totalBars = static_cast<double> (getTotalBars());
        const double shown = static_cast<double> (getBarsShown());
        const double oldStart = barScroll.getCurrentRangeStart();
        const double maximumStart = juce::jmax (0.0, totalBars - shown);
        barScroll.setRangeLimits (0.0, totalBars, juce::dontSendNotification);
        barScroll.setCurrentRange (juce::jlimit (0.0, maximumStart, oldStart),
                                   shown, juce::dontSendNotification);
    }

    void nudgeVisibleBar (int direction)
    {
        const int totalBars = getTotalBars();
        const int shownBars = getBarsShown();

        if (totalBars <= shownBars || direction == 0)
            return;

        const int maximumStart = totalBars - shownBars;
        const int currentStart = juce::roundToInt (
            barScroll.getCurrentRangeStart());
        const int newStart = juce::jlimit (
            0, maximumStart, currentStart + (direction > 0 ? 1 : -1));
        barScroll.setCurrentRangeStart (
            static_cast<double> (newStart), juce::sendNotificationSync);
    }

    int getBarsShown() const
    {
        return juce::jmin (visibleBars, getTotalBars());
    }

    int getStartBar() const
    {
        return juce::jlimit (0,
                             juce::jmax (0, getTotalBars() - getBarsShown()),
                             juce::roundToInt (barScroll.getCurrentRangeStart()));
    }

    int getTotalBars() const
    {
        return processor.getPatternBars();
    }

    int laneAt (float y) const
    {
        if (sequenceRowsBounds.isEmpty())
            return -1;

        const float relativeY = y - static_cast<float> (sequenceRowsBounds.getY());
        const float rowHeight = static_cast<float> (sequenceRowsBounds.getHeight())
                              / static_cast<float> (displayedLaneCount);
        return juce::jlimit (
            0, displayedLaneCount - 1,
            static_cast<int> (std::floor (relativeY / rowHeight)));
    }

    void selectLane (int lane)
    {
        const int newLane = juce::jlimit (0, 15, lane);

        if (newLane != selectedLane)
        {
            selectedLane = newLane;
            syncLaneControls();

            if (onLaneSelectionChanged)
                onLaneSelectionChanged (selectedLane);

            repaint();
        }
    }

    int visibleStepAt (float x, int lane) const
    {
        if (lane < 0 || lane >= displayedLaneCount)
            return -1;

        auto stepsBounds = sequenceRowsBounds;
        stepsBounds.removeFromLeft (laneLabelWidth + 4);

        if (x < static_cast<float> (stepsBounds.getX())
            || x >= static_cast<float> (stepsBounds.getRight()))
            return -1;

        const int visibleSteps = lane == patternPlaybackLaneIndex
            ? SVDrummerAudioProcessor::maximumPatternPlaybackSteps
            : juce::jmax (
                  1, getBarsShown()
                       * SVDrummerAudioProcessor::getSequencerStepsPerBar (
                           processor.getLaneDivision (lane)));
        const float relativeX = x - static_cast<float> (stepsBounds.getX());
        return juce::jlimit (
            0, visibleSteps - 1,
            static_cast<int> (std::floor (
                relativeX * static_cast<float> (visibleSteps)
                / static_cast<float> (juce::jmax (1, stepsBounds.getWidth())))));
    }

    int dataStepForVisibleStep (int lane, int visibleStep) const
    {
        if (lane == patternPlaybackLaneIndex)
            return juce::jlimit (
                0, SVDrummerAudioProcessor::maximumPatternPlaybackSteps - 1,
                visibleStep);

        const int division = processor.getLaneDivision (lane);
        const int stepsPerBar = SVDrummerAudioProcessor::getSequencerStepsPerBar (division);
        const int globalStep = getStartBar() * stepsPerBar + visibleStep;
        const int loopLength = juce::jmax (1, processor.getLaneLoopLength (lane));
        return globalStep % loopLength;
    }

    void applyStepGesture (int lane, int visibleStep)
    {
        if (lane < 0 || lane >= SVDrummerAudioProcessor::numberOfPads)
            return;

        const int dataStep = dataStepForVisibleStep (lane, visibleStep);
        const int currentVelocity = processor.getSequenceStepVelocity (lane, dataStep);

        if (gestureVelocity == 0 || currentVelocity <= 0)
            processor.setSequenceStepVelocity (lane, dataStep, gestureVelocity);

        repaint();
    }

    void drawSequenceRows (juce::Graphics& g)
    {
        if (sequenceRowsBounds.isEmpty())
            return;

        const float rowHeight = static_cast<float> (sequenceRowsBounds.getHeight())
                              / static_cast<float> (displayedLaneCount);
        const int startBar = getStartBar();
        const int barsShown = getBarsShown();
        bool anyPadSoloed = false;

        for (int pad = 0;
             pad < SVDrummerAudioProcessor::numberOfPads;
             ++pad)
        {
            if (processor.isPadSoloed (pad))
            {
                anyPadSoloed = true;
                break;
            }
        }

        for (int lane = 0;
             lane < SVDrummerAudioProcessor::numberOfPads;
             ++lane)
        {
            const float rowY = static_cast<float> (sequenceRowsBounds.getY())
                             + rowHeight * static_cast<float> (lane);
            auto row = juce::Rectangle<float> (
                static_cast<float> (sequenceRowsBounds.getX()), rowY,
                static_cast<float> (sequenceRowsBounds.getWidth()), rowHeight);
            auto label = row.removeFromLeft (static_cast<float> (laneLabelWidth));
            row.removeFromLeft (4.0f);
            const bool visuallyMuted = anyPadSoloed
                ? ! processor.isPadSoloed (lane)
                : processor.isPadMuted (lane);
            const auto baseAccent = getPadColour (lane);
            const auto accent = visuallyMuted
                ? baseAccent.withSaturation (0.18f).darker (0.20f)
                : baseAccent;
            const float muteScale = visuallyMuted ? 0.48f : 1.0f;
            const int division = processor.getLaneDivision (lane);
            const int stepsPerBar =
                SVDrummerAudioProcessor::getSequencerStepsPerBar (division);
            const int loopLength = juce::jmax (
                1, processor.getLaneLoopLength (lane));

            g.setColour (lane == selectedLane
                           ? accent.withAlpha (0.72f * muteScale)
                           : accent.withAlpha (0.38f * muteScale));
            g.fillRoundedRectangle (label.reduced (0.0f, 0.6f), 1.5f);

            auto laneNumber = label.reduced (2.0f, 1.8f);
            laneNumber.setWidth (23.0f);
            auto laneDetails = label;
            laneDetails.setLeft (laneNumber.getRight() + 4.0f);
            laneDetails.reduce (1.0f, 0.0f);
            auto lengthText = laneDetails.removeFromRight (29.0f);
            laneDetails.removeFromRight (4.0f);
            const auto divisionText = laneDetails;
            g.setColour (juce::Colours::black.withAlpha (0.50f));
            g.fillRoundedRectangle (laneNumber, 1.5f);
            g.setColour (juce::Colours::white.withAlpha (
                visuallyMuted ? 0.48f : 0.90f));
            g.setFont (juce::FontOptions (
                juce::jmax (9.0f, juce::jmin (10.5f, rowHeight * 0.62f)),
                juce::Font::bold));
            g.drawText (juce::String (lane + 1), laneNumber.toNearestInt(),
                        juce::Justification::centred, false);
            g.drawText (
                SVDrummerAudioProcessor::getSequencerDivisionName (
                    division),
                divisionText.toNearestInt().reduced (2, 0),
                juce::Justification::centred, false);

            juce::String barsText;

            if (loopLength % stepsPerBar == 0)
            {
                barsText = juce::String (loopLength / stepsPerBar) + "b";
            }
            else
            {
                barsText = juce::String (
                    static_cast<double> (loopLength)
                        / static_cast<double> (stepsPerBar),
                    2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".")
                    + "b";
            }

            g.drawText (barsText, lengthText.toNearestInt(),
                        juce::Justification::centred, false);

            const int visibleSteps = juce::jmax (1, barsShown * stepsPerBar);
            const float cellWidth = row.getWidth() / static_cast<float> (visibleSteps);
            for (int visibleStep = 0; visibleStep < visibleSteps; ++visibleStep)
            {
                const int globalStep = startBar * stepsPerBar + visibleStep;
                const int dataStep = globalStep % loopLength;
                const int velocity = processor.getSequenceStepVelocity (lane, dataStep);
                const bool repeatedOccurrence = globalStep >= loopLength;
                const float repeatScale = repeatedOccurrence ? 0.34f : 1.0f;
                auto cell = juce::Rectangle<float> (
                    row.getX() + cellWidth * static_cast<float> (visibleStep),
                    row.getY(), juce::jmax (0.75f, cellWidth - 0.7f), row.getHeight());
                auto inner = cell.reduced (0.0f, 0.7f);

                const float backgroundAlpha = dataStep == 0 ? 0.20f : 0.10f;
                g.setColour (accent.withAlpha (
                    backgroundAlpha * repeatScale * muteScale));
                g.fillRoundedRectangle (inner, 1.0f);

                if (velocity > 0)
                {
                    const float amount = static_cast<float> (velocity) / 127.0f;
                    auto velocityFill = inner;
                    velocityFill.setTop (velocityFill.getBottom()
                                         - velocityFill.getHeight() * amount);
                    g.setColour (accent.withAlpha (
                        (0.48f + amount * 0.48f)
                            * repeatScale * muteScale));
                    g.fillRoundedRectangle (velocityFill, 1.0f);
                }

                if (dataStep == 0 && globalStep > 0
                    && visibleStep % stepsPerBar != 0)
                {
                    g.setColour (accent.withAlpha (
                        (repeatedOccurrence ? 0.26f : 0.50f) * muteScale));
                    g.drawVerticalLine (juce::roundToInt (cell.getX()),
                                        row.getY(), row.getBottom());
                }
            }
        }

        drawPatternPlaybackRow (g, rowHeight);
    }

    void drawPatternPlaybackRow (juce::Graphics& g,
                                 float rowHeight)
    {
        const float rowY = static_cast<float> (sequenceRowsBounds.getY())
                         + rowHeight
                             * static_cast<float> (patternPlaybackLaneIndex);
        auto row = juce::Rectangle<float> (
            static_cast<float> (sequenceRowsBounds.getX()), rowY,
            static_cast<float> (sequenceRowsBounds.getWidth()), rowHeight);
        auto label = row.removeFromLeft (static_cast<float> (laneLabelWidth));
        row.removeFromLeft (4.0f);
        const auto accent = processor.isPatternPlaybackLoopEnabled()
                              ? juce::Colour (0xff286f73)
                              : juce::Colour (0xffdc7d83);

        const bool chainEnabled = processor.isPatternPlaybackChainEnabled();
        g.setColour (accent.withAlpha (chainEnabled ? 0.48f : 0.28f));
        g.fillRoundedRectangle (label.reduced (0.0f, 0.6f), 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.94f));
        g.setFont (juce::FontOptions (
            juce::jmax (8.5f, juce::jmin (10.0f, rowHeight * 0.58f)),
            juce::Font::bold));
        auto patternLabelBounds = label.toNearestInt().reduced (3, 0);
        patternLabelBounds.removeFromLeft (16);
        g.drawFittedText ("PATTERN", patternLabelBounds,
                          juce::Justification::centred, 1, 0.78f);

        const int visibleSteps =
            SVDrummerAudioProcessor::maximumPatternPlaybackSteps;
        const float cellWidth = row.getWidth()
                              / static_cast<float> (visibleSteps);
        const int activeStep = processor.getActivePatternPlaybackStep();

        for (int visibleStep = 0; visibleStep < visibleSteps; ++visibleStep)
        {
            const int dataStep = visibleStep;
            const int patternIndex = processor.getPatternPlaybackStep (dataStep);
            const bool active = dataStep == activeStep;
            auto cell = juce::Rectangle<float> (
                row.getX() + cellWidth * static_cast<float> (visibleStep),
                row.getY(), juce::jmax (0.75f, cellWidth - 0.7f),
                row.getHeight());
            auto inner = cell.reduced (0.0f, 0.7f);

            g.setColour (patternIndex >= 0
                             ? accent.withAlpha (active ? 0.92f : 0.62f)
                             : raisedPanelColour.darker (0.18f));
            g.fillRoundedRectangle (inner, 1.0f);

            if (active)
            {
                g.setColour (juce::Colours::white.withAlpha (0.82f));
                g.drawRoundedRectangle (inner.reduced (0.45f), 1.0f, 1.1f);
            }

            g.setColour (patternIndex >= 0
                             ? juce::Colours::white.withAlpha (0.96f)
                             : mutedTextColour.withAlpha (0.74f));
            g.setFont (juce::FontOptions (
                juce::jmax (7.0f, juce::jmin (9.5f, rowHeight * 0.52f)),
                juce::Font::bold));
            g.drawFittedText (
                patternIndex >= 0 ? juce::String (patternIndex + 1)
                                  : juce::String ("OFF"),
                inner.toNearestInt().reduced (1, 0),
                juce::Justification::centred, 1, 0.55f);
        }
    }

    void drawBeatGrid (juce::Graphics& g)
    {
        if (sequenceRowsBounds.isEmpty())
            return;

        auto stepArea = sequenceRowsBounds.toFloat();
        stepArea.removeFromLeft (static_cast<float> (laneLabelWidth + 4));
        const float rowHeight = static_cast<float> (
                                    sequenceRowsBounds.getHeight())
                              / static_cast<float> (displayedLaneCount);
        stepArea.setBottom (
            static_cast<float> (sequenceRowsBounds.getY())
            + rowHeight * static_cast<float> (patternPlaybackLaneIndex));
        const int totalBeats = juce::jmax (1, getBarsShown() * 4);

        for (int beat = 0; beat <= totalBeats; ++beat)
        {
            const bool barLine = beat % 4 == 0;
            const float x = stepArea.getX()
                          + stepArea.getWidth() * static_cast<float> (beat)
                                                   / static_cast<float> (totalBeats);
            g.setColour (barLine ? textColour.withAlpha (0.46f)
                                 : lineColour.brighter (0.32f));
            g.drawLine (x, stepArea.getY(), x, stepArea.getBottom(),
                        barLine ? 1.8f : 1.0f);
        }
    }

    void drawPlayhead (juce::Graphics& g)
    {
        if (! processor.isSequencerEnabled()
            || processor.getActiveSequenceStep (0) < 0
            || sequenceRowsBounds.isEmpty())
            return;

        auto stepArea = sequenceRowsBounds;
        stepArea.removeFromLeft (laneLabelWidth + 4);
        const float rowHeight = static_cast<float> (
                                    sequenceRowsBounds.getHeight())
                              / static_cast<float> (displayedLaneCount);
        stepArea.setBottom (juce::roundToInt (
            static_cast<float> (sequenceRowsBounds.getY())
            + rowHeight * static_cast<float> (patternPlaybackLaneIndex)));
        const double visibleStart = static_cast<double> (getStartBar()) * 4.0;
        const double visibleLength = static_cast<double> (getBarsShown()) * 4.0;
        const double position = processor.getSequencerPatternPositionQuarterNotes();

        if (position < visibleStart || position >= visibleStart + visibleLength)
            return;

        const int sixteenthColumns = juce::jmax (1, getBarsShown() * 16);
        const int column = juce::jlimit (
            0, sixteenthColumns - 1,
            static_cast<int> (std::floor ((position - visibleStart) / 0.25)));
        const float columnWidth = static_cast<float> (stepArea.getWidth())
                                / static_cast<float> (sixteenthColumns);
        auto playhead = juce::Rectangle<float> (
            static_cast<float> (stepArea.getX())
                + columnWidth * static_cast<float> (column),
            static_cast<float> (stepArea.getY()),
            columnWidth,
            static_cast<float> (stepArea.getHeight()));

        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.fillRect (playhead);
        g.setColour (juce::Colours::white.withAlpha (0.68f));
        g.drawRect (playhead.reduced (0.45f), 1.15f);
    }

    static constexpr int patternPlaybackLaneIndex =
        SVDrummerAudioProcessor::numberOfPads;
    static constexpr int displayedLaneCount =
        SVDrummerAudioProcessor::numberOfPads + 1;

    SVDrummerAudioProcessor& processor;
    std::function<void()> onPatternLibraryChanged;
    std::function<void (int)> onLaneSelectionChanged;
    std::function<void()> onLoadCompleted;
    SVDrummerTransportButton enableButton;
    juce::Label midiModeLabel;
    juce::TextButton midiModeButton { "MANUAL" };
    juce::Label syncModeLabel;
    juce::TextButton syncModeButton { "PLAYED" };
    juce::Label lengthLabel;
    SVDrummerFineWheelSlider lengthSlider;
    juce::Label viewLabel;
    SVDrummerFineWheelSlider viewSlider;
    juce::TextButton laneButton { "LANE 01" };
    juce::Label divisionLabel;
    SVDrummerFineWheelSlider divisionSlider;
    juce::Label loopLabel;
    SVDrummerFineWheelSlider loopLengthSlider;
    juce::Label nudgeLabel;
    juce::TextButton nudgeLeftButton { "<" };
    juce::TextButton nudgeRightButton { ">" };
    juce::Label padVolumeLabel;
    SVDrummerFineWheelSlider padVolumeSlider;
    juce::Label padPanLabel;
    SVDrummerFineWheelSlider padPanSlider;
    juce::Label padTuneLabel;
    SVDrummerFineWheelSlider padTuneSlider;
    juce::Label padPlaybackModeLabel;
    juce::TextButton padPlaybackModeButton { "TRIGGER" };
    juce::TextButton patternMenuButton { "MENU" };
    SVDrummerLedButton patternChainEnableButton {
        "Pattern chain on or off"
    };
    SVDrummerBarScroll barScroll;
    std::unique_ptr<juce::FileChooser> patternSetSaveChooser;
    std::unique_ptr<juce::FileChooser> patternSetLoadChooser;
    std::unique_ptr<juce::FileChooser> laneMidiExportChooser;
    std::unique_ptr<juce::FileChooser> allPatternsMidiExportChooser;
    std::array<std::unique_ptr<SVDrummerPatternSlot>,
               SVDrummerAudioProcessor::numberOfPatterns> patternSlots;
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetDivisions {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetLoopLengths {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetPadVolumes {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetPadPans {};
    std::array<double, SVDrummerAudioProcessor::numberOfPads> resetPadTunes {};
    juce::Rectangle<int> rulerBounds;
    juce::Rectangle<int> sequenceRowsBounds;
    juce::Rectangle<int> patternBounds;
    juce::Rectangle<int> lengthValueBounds;
    juce::Rectangle<int> viewValueBounds;
    juce::Rectangle<int> divisionValueBounds;
    juce::Rectangle<int> loopValueBounds;
    juce::Rectangle<int> padVolumeValueBounds;
    juce::Rectangle<int> padPanValueBounds;
    juce::Rectangle<int> padTuneValueBounds;
    int selectedLane = 0;
    int visibleBars = 1;
    int laneLabelWidth = 104;
    int gestureLane = -1;
    int gestureVelocity = 0;
    int lastGestureVisibleStep = -1;
    int lastDrawVelocity = 100;
    double resetLength = 1.0;
    double lastHorizontalWheelStepMilliseconds = -1000.0;
    std::uint64_t resetValuesRevision =
        (std::numeric_limits<std::uint64_t>::max)();
    bool stepGestureActive = false;
    bool updatingControls = false;
    int lastHorizontalWheelDirection = 0;
};

SVDrummerAudioProcessorEditor::SVDrummerAudioProcessorEditor (
    SVDrummerAudioProcessor& owner)
    : AudioProcessorEditor (&owner), processor (owner)
{
    lookAndFeel = std::make_unique<SVDrummerLookAndFeel>();
    zoomMenuLookAndFeel = std::make_unique<SVDrummerLookAndFeel> (true);
    setLookAndFeel (lookAndFeel.get());
    tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 650);
    padVolumeTooltip = std::make_unique<SVDrummerTransientTooltip>();
    addChildComponent (*padVolumeTooltip);
    setOpaque (true);

    logoImage = juce::ImageFileFormat::loadFrom (
        BinaryData::logo_png, BinaryData::logo_pngSize);
    logoHitArea.setName ("Zoom");
    logoHitArea.setTooltip ("Choose the interface zoom percentage");
    logoHitArea.setInterceptsMouseClicks (true, false);
    logoHitArea.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    logoHitArea.setTriggeredOnMouseDown (false);
    logoHitArea.onClick = [this] { showZoomMenu(); };
    addAndMakeVisible (logoHitArea);

    swingLabel.setText ("SWING", juce::dontSendNotification);
    swingLabel.setJustificationType (juce::Justification::centredRight);
    swingLabel.setColour (juce::Label::textColourId, knobLabelColour);
    swingLabel.setFont (makeKnobLabelFont());
    swingValueLabel.setJustificationType (juce::Justification::centredRight);
    swingValueLabel.setColour (juce::Label::textColourId, knobValueColour);
    swingValueLabel.setFont (makeKnobValueFont());
    swingSlider.setSliderStyle (
        juce::Slider::RotaryHorizontalVerticalDrag);
    swingSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    swingSlider.setRange (0.0, 1.0, 0.01);
    swingSlider.setMouseDragSensitivity (160);
    swingSlider.setDoubleClickReturnValue (true, 0.0);
    swingSlider.setColour (
        juce::Slider::rotarySliderFillColourId,
        juce::Colour (0xff5fa3d1));
    swingSlider.onValueChange = [this]
    {
        swingValueLabel.setText (
            juce::String (juce::roundToInt (
                swingSlider.getValue() * 100.0)) + "%",
            juce::dontSendNotification);

        if (! updatingSwing)
            processor.setSequencerSwing (
                static_cast<float> (swingSlider.getValue()));
    };
    swingSlider.setValue (processor.getSequencerSwing(),
                          juce::dontSendNotification);
    swingValueLabel.setText (
        juce::String (juce::roundToInt (
            swingSlider.getValue() * 100.0)) + "%",
        juce::dontSendNotification);
    addAndMakeVisible (swingLabel);
    addAndMakeVisible (swingValueLabel);
    addAndMakeVisible (swingSlider);

    masterVolumeLabel.setText ("VOLUME", juce::dontSendNotification);
    masterVolumeLabel.setJustificationType (juce::Justification::centredRight);
    masterVolumeLabel.setColour (juce::Label::textColourId, knobLabelColour);
    masterVolumeLabel.setFont (makeKnobLabelFont());
    masterVolumeSlider.setLookAndFeel (lookAndFeel.get());
    masterVolumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    masterVolumeSlider.getProperties().set (
        "svMasterVolumeTrack", true);
    masterVolumeSlider.setTextBoxStyle (
        juce::Slider::TextBoxRight, true, 66, 20);
    masterVolumeSlider.setRange (-60.0, 6.0, 0.1);
    masterVolumeSlider.setSkewFactorFromMidPoint (-12.0);
    masterVolumeSlider.setDoubleClickReturnValue (true, 0.0);
    masterVolumeSlider.setColour (
        juce::Slider::trackColourId, juce::Colour (0xff5fa3d1));
    masterVolumeSlider.setColour (
        juce::Slider::thumbColourId, juce::Colour (0xff86c8ee));
    masterVolumeSlider.setColour (
        juce::Slider::backgroundColourId, raisedPanelColour);
    masterVolumeSlider.setColour (
        juce::Slider::textBoxTextColourId, knobValueColour);
    masterVolumeSlider.setColour (
        juce::Slider::textBoxBackgroundColourId,
        juce::Colours::transparentBlack);
    masterVolumeSlider.setColour (
        juce::Slider::textBoxOutlineColourId,
        juce::Colours::transparentBlack);
    masterVolumeSlider.textFromValueFunction = [] (double value)
    {
        return value <= -59.95 ? juce::String ("-INF dB")
                               : juce::String (value, 1) + " dB";
    };
    masterVolumeSlider.onValueChange = [this]
    {
        if (! updatingMasterVolume)
            processor.setMasterVolumeDb (
                static_cast<float> (masterVolumeSlider.getValue()));
    };
    masterVolumeSlider.setValue (processor.getMasterVolumeDb(),
                                 juce::dontSendNotification);
    masterVolumeSlider.updateText();
    addAndMakeVisible (masterVolumeLabel);
    addAndMakeVisible (masterVolumeSlider);

    browserPanel = std::make_unique<SVDrummerBrowserPanel> (
        processor,
        [this] { return saveAllSettings(); },
        [this]
        {
            return processor.hasUnsavedPortableChanges();
        },
        [this] { handleLibraryLoadCompleted(); });
    browserVisible = processor.isEditorBrowserVisible();
    browserPanel->setVisible (browserVisible);
    addAndMakeVisible (*browserPanel);

    for (int padIndex = 0; padIndex < SVDrummerAudioProcessor::numberOfPads; ++padIndex)
    {
        padComponents[static_cast<std::size_t> (padIndex)]
            = std::make_unique<SVDrummerPadComponent> (
                processor, padIndex,
                [this] (int selected) { showPadSettings (selected); },
                [this] (int selected) { selectPadFromIndicator (selected); },
                [this] { handleLibraryLoadCompleted(); },
                [this] (juce::Point<int> screenPosition,
                        const juce::String& text)
                {
                    showPadVolumeTooltip (screenPosition, text);
                });
        addAndMakeVisible (*padComponents[static_cast<std::size_t> (padIndex)]);
    }

    padSettingsPanel = std::make_unique<SVDrummerPadSettingsPanel> (processor);
    globalFxPanel = std::make_unique<SVDrummerGlobalFxPanel> (processor);
    sequencerPanel = std::make_unique<SVDrummerSequencerPanel> (
        processor,
        [this]
        {
            if (browserPanel != nullptr)
                browserPanel->refresh();
        },
        [this] (int lane) { updatePadSelection (lane); },
        [this] { handleLibraryLoadCompleted(); });
    addAndMakeVisible (*padSettingsPanel);
    addAndMakeVisible (*sequencerPanel);
    addAndMakeVisible (*globalFxPanel);

    sequencerViewButton.onClick = [this] { showSequencerView(); };
    settingsViewButton.onClick = [this] { showPadSettings (selectedPad); };
    fxViewButton.onClick = [this] { showFxView(); };
    sequencerViewButton.setClickingTogglesState (false);
    settingsViewButton.setClickingTogglesState (false);
    fxViewButton.setClickingTogglesState (false);
    sequencerViewButton.setConnectedEdges (juce::Button::ConnectedOnRight
                                           | juce::Button::ConnectedOnBottom);
    settingsViewButton.setConnectedEdges (juce::Button::ConnectedOnLeft
                                          | juce::Button::ConnectedOnRight
                                          | juce::Button::ConnectedOnBottom);
    fxViewButton.setConnectedEdges (juce::Button::ConnectedOnLeft
                                          | juce::Button::ConnectedOnBottom);

    for (auto* tab : { &sequencerViewButton, &settingsViewButton,
                       &fxViewButton })
    {
        tab->setColour (juce::TextButton::buttonColourId,
                        raisedPanelColour.darker (0.42f));
        tab->setColour (juce::TextButton::buttonOnColourId, panelColour);
        tab->setColour (juce::TextButton::textColourOffId,
                        mutedTextColour.darker (0.12f));
        tab->setColour (juce::TextButton::textColourOnId, textColour);
    }

    addAndMakeVisible (sequencerViewButton);
    addAndMakeVisible (settingsViewButton);
    addAndMakeVisible (fxViewButton);

    padAutoFocusLabel.setText ("PAD AUTO-FOCUS",
                               juce::dontSendNotification);
    padAutoFocusLabel.setJustificationType (juce::Justification::centredRight);
    padAutoFocusLabel.setColour (juce::Label::textColourId, knobLabelColour);
    padAutoFocusLabel.setFont (makeKnobLabelFont());
    padAutoFocusButton = std::make_unique<SVDrummerLedButton> (
        "Pad auto-focus");
    padAutoFocusButton->setToggleState (
        processor.isPadAutoFocusEnabled(), juce::dontSendNotification);
    padAutoFocusButton->onClick = [this]
    {
        processor.setPadAutoFocusEnabled (
            padAutoFocusButton->getToggleState());
        processor.savePortableSettingsNow();
    };
    addAndMakeVisible (padAutoFocusLabel);
    addAndMakeVisible (*padAutoFocusButton);
    lastDirectPadTriggerCounter = processor.getDirectPadTriggerCounter();

    browserToggleButton.setClickingTogglesState (false);
    browserToggleButton.setColour (juce::TextButton::buttonColourId,
                                   raisedPanelColour.darker (0.18f));
    browserToggleButton.setColour (juce::TextButton::textColourOffId,
                                   knobValueColour);
    browserToggleButton.onClick = [this]
    {
        setBrowserVisible (! browserVisible);
    };
    addAndMakeVisible (browserToggleButton);
    browserToggleButton.setButtonText (browserVisible ? "<" : ">");
    browserToggleButton.setTooltip (browserVisible
                                        ? "Hide Browser"
                                        : "Show Browser");
    browserPanel->setVisible (browserVisible);

    selectedPad = processor.getEditorSelectedPad();
    sequencerPanel->setSelectedLane (selectedPad);

    switch (processor.getEditorViewIndex())
    {
        case 1:  showPadSettings (selectedPad); break;
        case 2:  showFxView(); break;
        default: showSequencerView(); break;
    }

    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    setResizable (true, true);
    updateZoomLimits();
    const int savedZoom = loadSavedZoomPercent();
    setSize (juce::roundToInt (static_cast<double> (editorDesignWidth)
                               * static_cast<double> (savedZoom) / 100.0),
             juce::roundToInt (static_cast<double> (baseEditorHeight)
                               * static_cast<double> (savedZoom) / 100.0));
    initialLayoutComplete = true;
    startTimerHz (20);
}

SVDrummerAudioProcessorEditor::~SVDrummerAudioProcessorEditor()
{
    stopTimer();
    browserPanel->saveUiState();

    if (zoomMenuOpen)
        juce::PopupMenu::dismissAllActiveMenus();

    masterVolumeSlider.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void SVDrummerAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (backgroundColour);
    g.saveState();
    g.addTransform (juce::AffineTransform (
        uiScale, 0.0f, uiOffsetX,
        0.0f, uiScale, uiOffsetY));

    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    auto header = juce::Rectangle<int> (
                      0, 0, editorDesignWidth, baseEditorHeight)
                      .reduced (10).removeFromTop (42);
    auto title = header.removeFromLeft (250);
    auto logoBounds = title.removeFromLeft (193);

    if (logoImage.isValid())
        g.drawImageWithin (logoImage,
                           logoBounds.getX(), logoBounds.getY(),
                           logoBounds.getWidth(), logoBounds.getHeight(),
                           juce::RectanglePlacement::centred
                               | juce::RectanglePlacement::onlyReduceInSize,
                           false);
    else
    {
        g.setColour (textColour);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("SV-DRUMMER", logoBounds,
                    juce::Justification::centredLeft);
    }

    title.removeFromLeft (8);
    g.setColour (juce::Colour (0xff5fa3d1));
    g.setFont (12.0f);
    g.drawSingleLineText (juce::String ("v") + JucePlugin_VersionString,
                          title.getX(),
                          logoBounds.getBottom() - 3,
                          juce::Justification::left);
    g.restoreState();
}

void SVDrummerAudioProcessorEditor::resized()
{
    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    uiScale = juce::jmax (0.01f, juce::jmin (
        static_cast<float> (getWidth())
            / static_cast<float> (editorDesignWidth),
        static_cast<float> (getHeight()) / static_cast<float> (baseEditorHeight)));
    uiOffsetX = (static_cast<float> (getWidth())
                 - static_cast<float> (editorDesignWidth) * uiScale) * 0.5f;
    uiOffsetY = (static_cast<float> (getHeight())
                 - static_cast<float> (baseEditorHeight) * uiScale) * 0.5f;

    if (initialLayoutComplete)
        processor.setEditorZoomPercent (juce::jlimit (
            75, 300, juce::roundToInt (uiScale * 100.0f)));

    const auto logoArea = juce::Rectangle<int> (10, 10, 193, 42);
    if (logoImage.isValid())
    {
        const juce::RectanglePlacement placement (
            juce::RectanglePlacement::centred
                | juce::RectanglePlacement::onlyReduceInSize);
        const auto sourceArea = juce::Rectangle<float> (
            0.0f, 0.0f,
            static_cast<float> (logoImage.getWidth()),
            static_cast<float> (logoImage.getHeight()));
        logoHitArea.setBounds (placement.appliedTo (
            sourceArea, logoArea.toFloat()).getSmallestIntegerContainer()
                .getIntersection (logoArea));
    }
    else
    {
        logoHitArea.setBounds (logoArea);
    }

    auto area = juce::Rectangle<int> (
                    0, 0, editorDesignWidth, baseEditorHeight).reduced (10);
    auto swingBounds = juce::Rectangle<int> (
        editorDesignWidth - 418, 10, 88, 42);
    auto swingTextBounds = swingBounds.removeFromLeft (46);
    swingLabel.setBounds (swingTextBounds.removeFromTop (20));
    swingValueLabel.setBounds (swingTextBounds);
    swingSlider.setBounds (
        swingBounds.withSizeKeepingCentre (38, 38));

    auto masterBounds = juce::Rectangle<int> (
        editorDesignWidth - 320, 10, 310, 42);
    masterVolumeLabel.setBounds (
        masterBounds.removeFromLeft (72).withSizeKeepingCentre (72, 20));
    masterVolumeSlider.setBounds (
        masterBounds.withSizeKeepingCentre (masterBounds.getWidth(), 24));
    area.removeFromTop (48);

    if (browserVisible)
    {
        const auto browserBounds = area.removeFromLeft (browserPanelWidth);
        browserPanel->setBounds (browserBounds);
        browserToggleButton.setBounds (
            browserBounds.getRight() - 36,
            browserBounds.getY() + 9,
            28, 22);
        area.removeFromLeft (browserPanelGap);
    }
    else
    {
        browserPanel->setBounds ({});
        browserToggleButton.setBounds (
            area.getX(), area.getY() + 9, 28, 22);
        area.removeFromLeft (collapsedBrowserStripWidth);
    }

    const int gap = juce::jlimit (3, 7, baseEditorWidth / 210);
    const int availablePadWidth = (area.getWidth() - gap * 7) / 8;
    const int maximumPadHeight = juce::jmax (150, static_cast<int> (area.getHeight() * 0.45f));
    const int padSize = juce::jmax (65, juce::jmin (availablePadWidth,
                                                   (maximumPadHeight - gap) / 2));

    auto padGrid = area.removeFromTop (padSize * 2 + gap);

    for (int row = 0; row < 2; ++row)
    {
        for (int column = 0; column < 8; ++column)
        {
            const int padIndex = row * 8 + column;
            padComponents[static_cast<std::size_t> (padIndex)]->setBounds (
                padGrid.getX() + column * (padSize + gap),
                padGrid.getY() + row * (padSize + gap),
                padSize,
                padSize);
        }
    }

    area.removeFromTop (8);
    auto viewButtons = area.removeFromTop (26);
    sequencerViewButton.setBounds (viewButtons.removeFromLeft (132).withHeight (28));
    settingsViewButton.setBounds (viewButtons.removeFromLeft (132).withHeight (28));
    fxViewButton.setBounds (viewButtons.removeFromLeft (132).withHeight (28));
    viewButtons.removeFromLeft (14);
    padAutoFocusLabel.setBounds (
        viewButtons.removeFromLeft (106).withHeight (28));
    padAutoFocusButton->setBounds (
        viewButtons.removeFromLeft (18).withSizeKeepingCentre (14, 14));

    sequencerPanel->setBounds (area);
    padSettingsPanel->setBounds (area);
    globalFxPanel->setBounds (area);

    const auto transform = juce::AffineTransform (
        uiScale, 0.0f, uiOffsetX,
        0.0f, uiScale, uiOffsetY);
    browserPanel->setTransform (transform);
    browserToggleButton.setTransform (transform);

    for (auto& pad : padComponents)
        pad->setTransform (transform);

    sequencerViewButton.setTransform (transform);
    settingsViewButton.setTransform (transform);
    fxViewButton.setTransform (transform);
    padAutoFocusLabel.setTransform (transform);
    padAutoFocusButton->setTransform (transform);
    swingLabel.setTransform (transform);
    swingValueLabel.setTransform (transform);
    swingSlider.setTransform (transform);
    masterVolumeLabel.setTransform (transform);
    masterVolumeSlider.setTransform (transform);
    logoHitArea.setTransform (transform);
    sequencerPanel->setTransform (transform);
    padSettingsPanel->setTransform (transform);
    globalFxPanel->setTransform (transform);

}

void SVDrummerAudioProcessorEditor::timerCallback()
{
    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    const int currentZoom = juce::roundToInt (
        100.0f * static_cast<float> (getWidth())
        / static_cast<float> (editorDesignWidth));

    if (processor.getEditorZoomPercent() != currentZoom)
        setZoomPercent (processor.getEditorZoomPercent());

    updatingSwing = true;
    swingSlider.setValue (processor.getSequencerSwing(),
                          juce::dontSendNotification);
    swingValueLabel.setText (
        juce::String (juce::roundToInt (
            swingSlider.getValue() * 100.0)) + "%",
        juce::dontSendNotification);
    updatingSwing = false;

    updatingMasterVolume = true;
    masterVolumeSlider.setValue (processor.getMasterVolumeDb(),
                                 juce::dontSendNotification);
    masterVolumeSlider.updateText();
    updatingMasterVolume = false;

    padAutoFocusButton->setToggleState (
        processor.isPadAutoFocusEnabled(), juce::dontSendNotification);
    const auto directPadTriggerCounter =
        processor.getDirectPadTriggerCounter();

    if (directPadTriggerCounter != lastDirectPadTriggerCounter)
    {
        lastDirectPadTriggerCounter = directPadTriggerCounter;

        if (processor.isPadAutoFocusEnabled())
        {
            const int triggeredPad = processor.getLastDirectlyTriggeredPad();

            if (triggeredPad >= 0
                && triggeredPad < SVDrummerAudioProcessor::numberOfPads)
            {
                sequencerPanel->setSelectedLane (triggeredPad);
                padSettingsPanel->setPadIndex (triggeredPad);
                updatePadSelection (triggeredPad);
            }
        }
    }

    for (auto& pad : padComponents)
        pad->refreshAnimation();

    browserPanel->refreshLoadedDisplay();

    if (activeView == 1)
        padSettingsPanel->syncFromProcessor();
    else if (activeView == 2)
        globalFxPanel->syncFromProcessor();
    else
        sequencerPanel->refresh();

    if (padVolumeTooltipHideAtMilliseconds > 0.0
        && juce::Time::getMillisecondCounterHiRes()
               >= padVolumeTooltipHideAtMilliseconds)
    {
        padVolumeTooltip->setVisible (false);
        padVolumeTooltipHideAtMilliseconds = -1.0;
    }

    if (++portableSettingsTimerTicks >= 20)
    {
        portableSettingsTimerTicks = 0;
        browserPanel->saveUiState();
        browserPanel->refreshSaveState();
    }
}

void SVDrummerAudioProcessorEditor::showPadVolumeTooltip (
    juce::Point<int> screenPosition, const juce::String& text)
{
    const float tooltipScale = juce::jmax (0.75f, uiScale);
    const int tooltipWidth = juce::roundToInt (82.0f * tooltipScale);
    const int tooltipHeight = juce::roundToInt (25.0f * tooltipScale);
    const int gap = juce::roundToInt (10.0f * tooltipScale);
    const int edge = juce::roundToInt (4.0f * tooltipScale);
    const auto localPosition = getLocalPoint (nullptr, screenPosition);

    int x = localPosition.x - tooltipWidth - gap;
    int y = localPosition.y - tooltipHeight - gap;

    if (x < edge)
        x = localPosition.x + gap;

    if (y < edge)
        y = localPosition.y + gap;

    x = juce::jlimit (edge, juce::jmax (edge, getWidth() - tooltipWidth - edge), x);
    y = juce::jlimit (edge, juce::jmax (edge, getHeight() - tooltipHeight - edge), y);

    padVolumeTooltip->setMessage (text, 12.0f * tooltipScale);
    padVolumeTooltip->setBounds (x, y, tooltipWidth, tooltipHeight);
    padVolumeTooltip->setVisible (true);
    padVolumeTooltip->toFront (false);
    padVolumeTooltipHideAtMilliseconds
        = juce::Time::getMillisecondCounterHiRes() + 2000.0;
}

int SVDrummerAudioProcessorEditor::loadSavedZoomPercent() const
{
    return processor.getEditorZoomPercent();
}

void SVDrummerAudioProcessorEditor::updateZoomLimits()
{
    const int editorDesignWidth = getEditorDesignWidth (browserVisible);

    if (auto* editorConstrainer = getConstrainer())
        editorConstrainer->setFixedAspectRatio (
            static_cast<double> (editorDesignWidth)
                / static_cast<double> (baseEditorHeight));

    setResizeLimits (juce::roundToInt (editorDesignWidth * 0.75f),
                     juce::roundToInt (baseEditorHeight * 0.75f),
                     editorDesignWidth * 3,
                     baseEditorHeight * 3);
}

void SVDrummerAudioProcessorEditor::setZoomPercent (int percent)
{
    processor.setEditorZoomPercent (percent);
    const auto scale = static_cast<double> (
        processor.getEditorZoomPercent()) / 100.0;
    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    setSize (juce::roundToInt (static_cast<double> (editorDesignWidth)
                               * scale),
             juce::roundToInt (static_cast<double> (baseEditorHeight)
                               * scale));
}

void SVDrummerAudioProcessorEditor::showZoomMenu()
{
    if (zoomMenuOpen)
    {
        juce::PopupMenu::dismissAllActiveMenus();
        return;
    }

    zoomMenuOpen = true;
    juce::PopupMenu menu;
    menu.setLookAndFeel (zoomMenuLookAndFeel.get());
    menu.addSectionHeader ("GUI Zoom");

    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    const int current = juce::roundToInt (
        100.0f * static_cast<float> (getWidth())
        / static_cast<float> (editorDesignWidth));

    for (int percent = 75; percent <= 300; percent += 25)
        menu.addItem (percent, juce::String (percent) + "%", true,
                      percent == current);

    menu.addSeparator();
    menu.addItem (1001, "Set as Default");

    const juce::Component::SafePointer<SVDrummerAudioProcessorEditor>
        safeThis (this);
    menu.showMenuAsync (
        juce::PopupMenu::Options()
            .withTargetComponent (&logoHitArea)
            .withTargetScreenArea (logoHitArea.getScreenBounds())
            .withPreferredPopupDirection (
                juce::PopupMenu::Options::PopupDirection::downwards)
            .withMinimumWidth (75)
            .withMaximumNumColumns (1)
            .withStandardItemHeight (19),
        [safeThis] (int result)
        {
            if (safeThis == nullptr)
                return;

            safeThis->zoomMenuOpen = false;

            if (result >= 75 && result <= 300)
                safeThis->setZoomPercent (result);
            else if (result == 1001)
                safeThis->processor.saveEditorZoomAsDefault();
        });
}

juce::Result SVDrummerAudioProcessorEditor::saveAllSettings()
{
    return processor.savePortableSettingsNow();
}

void SVDrummerAudioProcessorEditor::setBrowserVisible (bool shouldShow)
{
    if (browserVisible == shouldShow)
        return;

    const double currentScale = getHeight() > 0
                                  ? static_cast<double> (getHeight())
                                        / static_cast<double> (baseEditorHeight)
                                  : static_cast<double> (loadSavedZoomPercent())
                                        / 100.0;
    browserVisible = shouldShow;
    browserPanel->setVisible (browserVisible);
    browserToggleButton.setButtonText (browserVisible ? "<" : ">");
    browserToggleButton.setTooltip (browserVisible
                                        ? "Hide Browser"
                                        : "Show Browser");

    const int editorDesignWidth = getEditorDesignWidth (browserVisible);
    updateZoomLimits();
    setSize (juce::roundToInt (
                 static_cast<double> (editorDesignWidth) * currentScale),
             juce::roundToInt (
                 static_cast<double> (baseEditorHeight) * currentScale));

    processor.setEditorBrowserVisible (browserVisible);
    processor.savePortableSettingsNow();
    repaint();
}

void SVDrummerAudioProcessorEditor::handleLibraryLoadCompleted()
{
    for (auto& pad : padComponents)
        pad->repaint();

    padSettingsPanel->syncFromProcessor();
    sequencerPanel->refresh();
    browserPanel->refresh (false);
    offerToRelinkMissingSamples();
}

void SVDrummerAudioProcessorEditor::offerToRelinkMissingSamples()
{
    const auto missing = processor.getMissingSampleDescriptions();

    if (missing.isEmpty())
        return;

    juce::String message;
    message << juce::String (missing.size())
            << (missing.size() == 1 ? " sample could" : " samples could")
            << " not be found:\n\n"
            << missing.joinIntoString ("\n")
            << "\n\nLocate the folder containing the missing sample"
            << (missing.size() == 1 ? "?" : "s?");

    juce::Component::SafePointer<SVDrummerAudioProcessorEditor> safeThis (this);
    juce::AlertWindow::showOkCancelBox (
        juce::MessageBoxIconType::WarningIcon,
        "Missing Samples",
        message,
        "Locate Folder", "Leave Missing", this,
        juce::ModalCallbackFunction::create (
            [safeThis] (int result)
            {
                if (safeThis != nullptr && result != 0)
                    safeThis->chooseMissingSampleFolder();
            }));
}

void SVDrummerAudioProcessorEditor::chooseMissingSampleFolder()
{
    auto initialFolder = processor.getPortableSamplesDirectory();

    if (! initialFolder.isDirectory())
        initialFolder = processor.getPortableDataDirectory();

    missingSampleFolderChooser = std::make_unique<juce::FileChooser> (
        "Locate Missing SV-Drummer Samples", initialFolder, "*", true);
    juce::Component::SafePointer<SVDrummerAudioProcessorEditor> safeThis (this);

    missingSampleFolderChooser->launchAsync (
        juce::FileBrowserComponent::openMode
            | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis] (const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr)
                return;

            const auto folder = chooser.getResult();

            if (! folder.isDirectory())
                return;

            const int relinked =
                safeThis->processor.relinkMissingSamplesFromFolder (folder);
            const auto remaining =
                safeThis->processor.getMissingSampleDescriptions();

            for (auto& pad : safeThis->padComponents)
                pad->repaint();

            safeThis->padSettingsPanel->syncFromProcessor();
            safeThis->sequencerPanel->refresh();

            if (remaining.isEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync (
                    juce::MessageBoxIconType::InfoIcon,
                    "SV-Drummer Samples Relinked",
                    juce::String (relinked)
                        + (relinked == 1 ? " sample was" : " samples were")
                        + " found and relinked.");
                return;
            }

            juce::String message;
            message << juce::String (relinked)
                    << (relinked == 1 ? " sample was" : " samples were")
                    << " relinked.\n\nStill missing:\n\n"
                    << remaining.joinIntoString ("\n");
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "Some Samples Are Still Missing", message);
        });
}

void SVDrummerAudioProcessorEditor::showSequencerView()
{
    activeView = 0;
    processor.setEditorViewIndex (activeView);
    updatePadSelection (sequencerPanel->getSelectedLane());

    sequencerPanel->setVisible (true);
    padSettingsPanel->setVisible (false);
    globalFxPanel->setVisible (false);
    updateViewButtons();
}

void SVDrummerAudioProcessorEditor::showPadSettings (int padIndex)
{
    selectedPad = juce::jlimit (0, SVDrummerAudioProcessor::numberOfPads - 1,
                               padIndex);
    activeView = 1;
    processor.setEditorViewIndex (activeView);
    sequencerPanel->setSelectedLane (selectedPad);
    updatePadSelection (selectedPad);

    padSettingsPanel->setPadIndex (selectedPad);
    sequencerPanel->setVisible (false);
    padSettingsPanel->setVisible (true);
    globalFxPanel->setVisible (false);
    updateViewButtons();
}

void SVDrummerAudioProcessorEditor::showFxView()
{
    activeView = 2;
    processor.setEditorViewIndex (activeView);
    sequencerPanel->setVisible (false);
    padSettingsPanel->setVisible (false);
    globalFxPanel->setVisible (true);
    globalFxPanel->syncFromProcessor();
    updateViewButtons();
}

void SVDrummerAudioProcessorEditor::selectPadFromIndicator (int padIndex)
{
    const int selected = juce::jlimit (
        0, SVDrummerAudioProcessor::numberOfPads - 1, padIndex);

    if (activeView == 1)
    {
        showPadSettings (selected);
        return;
    }

    sequencerPanel->setSelectedLane (selected);
    updatePadSelection (selected);
}

void SVDrummerAudioProcessorEditor::updatePadSelection (int padIndex)
{
    selectedPad = juce::jlimit (
        0, SVDrummerAudioProcessor::numberOfPads - 1, padIndex);
    processor.setEditorSelectedPad (selectedPad);

    for (int index = 0; index < SVDrummerAudioProcessor::numberOfPads; ++index)
        padComponents[static_cast<std::size_t> (index)]->setSelected (
            index == selectedPad);
}

void SVDrummerAudioProcessorEditor::updateViewButtons()
{
    sequencerViewButton.setToggleState (activeView == 0,
                                        juce::dontSendNotification);
    settingsViewButton.setToggleState (activeView == 1,
                                       juce::dontSendNotification);
    fxViewButton.setToggleState (activeView == 2,
                                 juce::dontSendNotification);
    sequencerViewButton.repaint();
    settingsViewButton.repaint();
    fxViewButton.repaint();
    repaint();
}
