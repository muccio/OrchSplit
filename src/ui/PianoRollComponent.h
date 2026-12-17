#pragma once

#include "model/OrchestrationModel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <unordered_set>
#include <vector>

namespace orchsplit
{

class PianoRollComponent : public juce::Component,
                           public juce::FileDragAndDropTarget
{
public:
    PianoRollComponent(OrchestrationModel& model);

    void setPlayhead(double ppq, bool playing);
    void zoomIn();
    void zoomOut();
    void zoomVerticalIn();
    void zoomVerticalOut();
    void scrollToNotes();

    const std::unordered_set<uint32_t>& getSelectedNoteIds() const noexcept { return selectedIds; }
    void setSelectedNoteIds(const std::vector<uint32_t>& ids);
    void selectAll();
    void clearSelection();
    void deleteSelectedNotes();

    std::function<void()> onModelMutated;
    std::function<void()> onSelectionChanged;
    std::function<void(const juce::StringArray&)> onMidiFilesDropped;

    // juce::Component
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    // juce::FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    static constexpr int kKeyRulerWidth = 52;
    static constexpr int kBeatRulerHeight = 28;
    static constexpr double kMinPixelsPerBeat = 4.0;
    static constexpr double kMaxPixelsPerBeat = 960.0;
    static constexpr double kMinRowHeight = 6.0;
    static constexpr double kMaxRowHeight = 48.0;
    static constexpr int kNumPitches = 128;

    juce::Rectangle<float> getGridBounds() const noexcept;
    float beatToX(double beat) const noexcept;
    double xToBeat(float x) const noexcept;
    float pitchToY(int pitch) const noexcept;
    int yToPitch(float y) const noexcept;
    juce::Rectangle<float> getNoteRect(const NoteEvent& note) const noexcept;

    void clampScrollOffsets();
    static bool isBlackKey(int pitch) noexcept;
    static juce::String getPitchName(int pitch);

    OrchestrationModel& model;
    std::unordered_set<uint32_t> selectedIds;

    double pixelsPerBeat = 64.0;
    double rowHeight = 14.0;
    double scrollBeats = 0.0;
    double scrollY = (127 - 78) * 14.0; // Center around C4-C5 initially

    double playheadPpq = 0.0;
    bool hostPlaying = false;

    bool isMarqueeDragging = false;
    bool marqueeAdditive = false;
    juce::Point<float> marqueeStart;
    juce::Rectangle<float> marqueeRect;
    std::unordered_set<uint32_t> marqueeBaseSelection;

    bool isBrushSelecting = false;
    juce::Point<float> lastBrushPos;

    bool isFileDragOver = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoRollComponent)
};

} // namespace orchsplit
