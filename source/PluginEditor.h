#pragma once

#include <JuceHeader.h>

#include <array>
#include <cstdint>
#include <memory>

#include "PluginProcessor.h"

class SVDrummerFineWheelSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    void setWheelStep (double newStep) noexcept;
    void mouseWheelMove (const juce::MouseEvent&,
                         const juce::MouseWheelDetails&) override;

private:
    double wheelStep = 0.0;
};

class SVDrummerBrowserPanel;
class SVDrummerLookAndFeel;
class SVDrummerPadComponent;
class SVDrummerPadSettingsPanel;
class SVDrummerSequencerPanel;
class SVDrummerGlobalFxPanel;
class SVDrummerTransientTooltip;

class SVDrummerAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            public juce::DragAndDropContainer,
                                            private juce::Timer
{
public:
    explicit SVDrummerAudioProcessorEditor (SVDrummerAudioProcessor&);
    ~SVDrummerAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ZoomHitButton final : public juce::Button
    {
    public:
        ZoomHitButton() : juce::Button ("Zoom") {}

    private:
        void paintButton (juce::Graphics&, bool, bool) override {}
    };

    void timerCallback() override;
    void showSequencerView();
    void showPadSettings (int padIndex);
    void showFxView();
    void setBrowserVisible (bool shouldShow);
    void selectPadFromIndicator (int padIndex);
    void updatePadSelection (int padIndex);
    void updateViewButtons();
    void showPadVolumeTooltip (juce::Point<int> screenPosition,
                               const juce::String& text);
    int loadSavedZoomPercent() const;
    void showZoomMenu();
    void setZoomPercent (int percent);
    void updateZoomLimits();
    juce::Result saveAllSettings();
    void handleLibraryLoadCompleted();
    void offerToRelinkMissingSamples();
    void chooseMissingSampleFolder();

    SVDrummerAudioProcessor& processor;
    std::unique_ptr<SVDrummerLookAndFeel> lookAndFeel;
    std::unique_ptr<SVDrummerLookAndFeel> zoomMenuLookAndFeel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    std::unique_ptr<SVDrummerTransientTooltip> padVolumeTooltip;
    juce::Image logoImage;
    std::unique_ptr<SVDrummerBrowserPanel> browserPanel;
    std::array<std::unique_ptr<SVDrummerPadComponent>,
               SVDrummerAudioProcessor::numberOfPads> padComponents;
    std::unique_ptr<SVDrummerPadSettingsPanel> padSettingsPanel;
    std::unique_ptr<SVDrummerSequencerPanel> sequencerPanel;
    std::unique_ptr<SVDrummerGlobalFxPanel> globalFxPanel;
    std::unique_ptr<juce::FileChooser> missingSampleFolderChooser;

    juce::TextButton sequencerViewButton { "SEQUENCER" };
    juce::TextButton settingsViewButton { "PAD SETTINGS" };
    juce::TextButton fxViewButton { "FX + Mixer" };
    juce::TextButton browserToggleButton { "<" };
    juce::Label padAutoFocusLabel;
    std::unique_ptr<juce::Button> padAutoFocusButton;
    juce::Label swingLabel;
    juce::Label swingValueLabel;
    SVDrummerFineWheelSlider swingSlider;
    juce::Label masterVolumeLabel;
    SVDrummerFineWheelSlider masterVolumeSlider;
    ZoomHitButton logoHitArea;
    bool updatingSwing = false;
    bool updatingMasterVolume = false;
    int activeView = 0;
    bool browserVisible = true;
    bool initialLayoutComplete = false;
    bool zoomMenuOpen = false;
    float uiScale = 1.0f;
    float uiOffsetX = 0.0f;
    float uiOffsetY = 0.0f;
    int selectedPad = 0;
    int portableSettingsTimerTicks = 0;
    std::uint64_t lastDirectPadTriggerCounter = 0;
    double padVolumeTooltipHideAtMilliseconds = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SVDrummerAudioProcessorEditor)
};
