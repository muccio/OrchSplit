#pragma once

#include "PluginProcessor.h"
#include "ui/PianoRollComponent.h"
#include "ui/SlotPanelComponent.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>
#include <vector>

namespace orchsplit
{

class OrchSplitAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      public juce::DragAndDropContainer,
                                      private juce::Timer
{
public:
    explicit OrchSplitAudioProcessorEditor(OrchSplitAudioProcessor& processor);
    ~OrchSplitAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    struct DragAllButton : public juce::Component,
                           public juce::SettableTooltipClient
    {
        std::function<void()> onStartDrag;
        bool dragTriggered = false;

        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent&) override { dragTriggered = false; }
        void mouseDrag(const juce::MouseEvent& e) override;
    };

    void timerCallback() override;

    void importMidiFile(const juce::File& file);
    void openImportDialog();
    void runAutoSplit();
    void selectNthVoiceFromTop(int voiceNumber1Based);
    void assignSlotToSelection(int slotIndex, bool toggleLayer);
    void clearSelectionSlotAssignment();
    void exportSlotAndDrag(int slotIndex);
    void exportAllAndDrag();
    void refreshUI();

    OrchSplitAudioProcessor& orchProcessor;

    PianoRollComponent pianoRoll;
    SlotPanelComponent slotPanel;

    juce::Label titleLabel;
    juce::TextButton captureButton { "Capture" };
    juce::TextButton importButton { "Import .mid" };
    juce::TextButton autoSplitButton { "Auto-Split" };
    juce::ComboBox voiceSelectBox;
    juce::TextButton selectVoiceButton { "Sel Voice" };
    juce::ComboBox virtualMidiBox;
    juce::Label virtualMidiStatusLabel;
    DragAllButton dragAllButton;
    juce::TextButton clearButton { "Clear" };
    juce::TextButton zoomOutButton { "H-" };
    juce::TextButton zoomInButton { "H+" };
    juce::TextButton vZoomOutButton { "V-" };
    juce::TextButton vZoomInButton { "V+" };

    std::unique_ptr<juce::FileChooser> fileChooser;

    // Live MIDI capture pairing state (message thread only)
    struct PendingCapture
    {
        double startPpq = 0.0;
        uint8_t velocity = 100;
    };
    std::array<std::vector<PendingCapture>, 128> pendingCaptureNotes {};
    std::vector<CapturedMidiEvent> captureDrainScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OrchSplitAudioProcessorEditor)
};

} // namespace orchsplit
