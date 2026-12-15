#pragma once

#include "model/OrchestrationModel.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>
#include <unordered_set>
#include <vector>

namespace orchsplit
{

class SlotRowComponent : public juce::Component
{
public:
    SlotRowComponent(int index, OrchestrationModel& model);

    void setSlotIndex(int newIndex) noexcept { slotIndex = newIndex; }
    void refreshFromModel(int noteCount, bool anySelectedHasSlot, bool canDelete);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;

    std::function<void(int slotIndex, bool shiftDown)> onRowClicked;
    std::function<void(int slotIndex)> onDragHandleStarted;
    std::function<void(int slotIndex)> onDeleteClicked;
    std::function<void()> onSlotConfigChanged;

private:
    struct DragHandle : public juce::Component,
                        public juce::SettableTooltipClient
    {
        std::function<void()> onStartDrag;
        bool dragTriggered = false;

        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent&) override { dragTriggered = false; }
        void mouseDrag(const juce::MouseEvent& e) override;
    };

    struct ColorSwatchButton : public juce::Component,
                               public juce::SettableTooltipClient
    {
        juce::Colour colour;
        std::function<void()> onClicked;

        ColorSwatchButton() { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent&) override;
    };

    void openColourPicker();

    int slotIndex;
    OrchestrationModel& model;
    int cachedNoteCount = 0;
    bool highlighted = false;

    DragHandle dragHandle;
    ColorSwatchButton colorSwatch;
    juce::Label nameLabel;
    juce::ComboBox channelBox;
    juce::Slider transposeSlider;
    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    juce::TextButton deleteButton { "×" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SlotRowComponent)
};

class SlotPanelComponent : public juce::Component
{
public:
    SlotPanelComponent(OrchestrationModel& model);

    void refresh(const std::unordered_set<uint32_t>& selectedNoteIds);
    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(int slotIndex, bool shiftDown)> onSlotClicked;
    std::function<void(int slotIndex)> onSlotDragExport;
    std::function<void()> onSlotConfigChanged;
    std::function<void()> onAddSlotRequested;
    std::function<void(int slotIndex)> onDeleteSlotRequested;

private:
    void syncRowCount();

    OrchestrationModel& model;

    juce::Label headerLabel;
    juce::TextButton addSlotButton { "+ Add" };
    juce::Viewport viewport;
    juce::Component listContainer;
    std::vector<std::unique_ptr<SlotRowComponent>> rows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SlotPanelComponent)
};

} // namespace orchsplit
