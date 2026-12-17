#include "ui/PianoRollComponent.h"

#include <algorithm>
#include <cmath>

namespace orchsplit
{

PianoRollComponent::PianoRollComponent(OrchestrationModel& m)
    : model(m)
{
    setWantsKeyboardFocus(false);
}

void PianoRollComponent::setPlayhead(double ppq, bool playing)
{
    if (std::abs(ppq - playheadPpq) > 1e-4 || playing != hostPlaying)
    {
        playheadPpq = ppq;
        hostPlaying = playing;
        repaint();
    }
}

void PianoRollComponent::zoomIn()
{
    pixelsPerBeat = std::clamp(pixelsPerBeat * 1.3, kMinPixelsPerBeat, kMaxPixelsPerBeat);
    repaint();
}

void PianoRollComponent::zoomOut()
{
    pixelsPerBeat = std::clamp(pixelsPerBeat / 1.3, kMinPixelsPerBeat, kMaxPixelsPerBeat);
    clampScrollOffsets();
    repaint();
}

void PianoRollComponent::zoomVerticalIn()
{
    const auto grid = getGridBounds();
    const double centerY = grid.getHeight() * 0.5;
    const double anchorRow = (scrollY + centerY) / rowHeight;
    rowHeight = std::clamp(rowHeight * 1.25, kMinRowHeight, kMaxRowHeight);
    scrollY = anchorRow * rowHeight - centerY;
    clampScrollOffsets();
    repaint();
}

void PianoRollComponent::zoomVerticalOut()
{
    const auto grid = getGridBounds();
    const double centerY = grid.getHeight() * 0.5;
    const double anchorRow = (scrollY + centerY) / rowHeight;
    rowHeight = std::clamp(rowHeight / 1.25, kMinRowHeight, kMaxRowHeight);
    scrollY = anchorRow * rowHeight - centerY;
    clampScrollOffsets();
    repaint();
}

void PianoRollComponent::scrollToNotes()
{
    if (model.notes.empty())
        return;

    std::vector<int> pitches;
    pitches.reserve(model.notes.size());
    for (const auto& n : model.notes)
        pitches.push_back(n.pitch);

    std::nth_element(pitches.begin(), pitches.begin() + static_cast<ptrdiff_t>(pitches.size() / 2), pitches.end());
    const int medianPitch = pitches[pitches.size() / 2];

    const auto grid = getGridBounds();
    const double targetCenterY = static_cast<double>(127 - medianPitch) * rowHeight;
    scrollY = targetCenterY - static_cast<double>(grid.getHeight()) * 0.5;
    scrollBeats = std::max(0.0, model.notes.front().startBeat - 1.0);
    clampScrollOffsets();
    repaint();
}

void PianoRollComponent::setSelectedNoteIds(const std::vector<uint32_t>& ids)
{
    selectedIds.clear();
    for (const auto id : ids)
        selectedIds.insert(id);
    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

void PianoRollComponent::selectAll()
{
    selectedIds.clear();
    for (const auto& n : model.notes)
        selectedIds.insert(n.id);
    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

void PianoRollComponent::clearSelection()
{
    if (!selectedIds.empty())
    {
        selectedIds.clear();
        if (onSelectionChanged)
            onSelectionChanged();
        repaint();
    }
}

void PianoRollComponent::deleteSelectedNotes()
{
    if (selectedIds.empty())
        return;

    model.notes.erase(
        std::remove_if(model.notes.begin(), model.notes.end(),
                       [this](const NoteEvent& n) { return selectedIds.count(n.id) > 0; }),
        model.notes.end());
    selectedIds.clear();

    if (onSelectionChanged)
        onSelectionChanged();
    if (onModelMutated)
        onModelMutated();
    repaint();
}

juce::Rectangle<float> PianoRollComponent::getGridBounds() const noexcept
{
    return {
        static_cast<float>(kKeyRulerWidth),
        static_cast<float>(kBeatRulerHeight),
        static_cast<float>(std::max(1, getWidth() - kKeyRulerWidth)),
        static_cast<float>(std::max(1, getHeight() - kBeatRulerHeight))
    };
}

float PianoRollComponent::beatToX(double beat) const noexcept
{
    return static_cast<float>(kKeyRulerWidth) + static_cast<float>((beat - scrollBeats) * pixelsPerBeat);
}

double PianoRollComponent::xToBeat(float x) const noexcept
{
    return scrollBeats + static_cast<double>(x - static_cast<float>(kKeyRulerWidth)) / pixelsPerBeat;
}

float PianoRollComponent::pitchToY(int pitch) const noexcept
{
    return static_cast<float>(kBeatRulerHeight)
         + static_cast<float>(static_cast<double>(127 - pitch) * rowHeight - scrollY);
}

int PianoRollComponent::yToPitch(float y) const noexcept
{
    const double localY = static_cast<double>(y - static_cast<float>(kBeatRulerHeight)) + scrollY;
    const int row = static_cast<int>(std::floor(localY / rowHeight));
    return std::clamp(127 - row, 0, 127);
}

juce::Rectangle<float> PianoRollComponent::getNoteRect(const NoteEvent& note) const noexcept
{
    const float x = beatToX(note.startBeat);
    const float w = std::max(3.0f, static_cast<float>(note.lengthBeats * pixelsPerBeat));
    const float y = pitchToY(note.pitch) + 1.0f;
    const float h = std::max(2.0f, static_cast<float>(rowHeight) - 2.0f);
    return { x, y, w, h };
}

void PianoRollComponent::clampScrollOffsets()
{
    const float gridH = getGridBounds().getHeight();
    const double maxScrollY = std::max(0.0, static_cast<double>(kNumPitches) * rowHeight - static_cast<double>(gridH));
    scrollY = std::clamp(scrollY, 0.0, maxScrollY);
    scrollBeats = std::max(0.0, scrollBeats);
}

bool PianoRollComponent::isBlackKey(int pitch) noexcept
{
    const int pc = pitch % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

juce::String PianoRollComponent::getPitchName(int pitch)
{
    static constexpr const char* kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int octave = (pitch / 12) - 1;
    return juce::String(kNames[pitch % 12]) + juce::String(octave);
}

void PianoRollComponent::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto grid = getGridBounds();

    g.fillAll(juce::Colour(0xFF14161B));

    // 1. Grid background (pitch rows & vertical beat/bar lines)
    {
        const juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(grid.toNearestInt());

        const int topPitch = std::clamp(yToPitch(grid.getY()) + 1, 0, 127);
        const int bottomPitch = std::clamp(yToPitch(grid.getBottom()) - 1, 0, 127);

        for (int p = bottomPitch; p <= topPitch; ++p)
        {
            const float y = pitchToY(p);
            const auto rowCol = isBlackKey(p) ? juce::Colour(0xFF111318) : juce::Colour(0xFF181B22);
            g.setColour(rowCol);
            g.fillRect(grid.getX(), y, grid.getWidth(), static_cast<float>(rowHeight));

            g.setColour(p % 12 == 0 ? juce::Colour(0xFF2B303C) : juce::Colour(0xFF1F232C));
            g.drawHorizontalLine(static_cast<int>(std::round(y + static_cast<float>(rowHeight))),
                                   grid.getX(), grid.getRight());
        }

        const int firstBeat = std::max(0, static_cast<int>(std::floor(xToBeat(grid.getX()))));
        const int lastBeat = static_cast<int>(std::ceil(xToBeat(grid.getRight()))) + 1;

        for (int b = firstBeat; b <= lastBeat; ++b)
        {
            const float x = beatToX(static_cast<double>(b));
            const bool isBar = (b % 4 == 0);
            g.setColour(isBar ? juce::Colour(0xFF333947) : juce::Colour(0xFF20242E));
            g.drawVerticalLine(static_cast<int>(std::round(x)), grid.getY(), grid.getBottom());
        }

        // 2. Notes
        for (const auto& note : model.notes)
        {
            const auto rect = getNoteRect(note);
            if (!rect.intersects(grid))
                continue;

            const bool isSelected = selectedIds.count(note.id) > 0;

            if (note.slotMask == 0)
            {
                g.setColour(juce::Colour(0xFF6E7681));
                g.fillRoundedRectangle(rect, 2.5f);
            }
            else
            {
                const int numSlots = model.getNumSlots();
                std::array<int, kMaxSlots> activeSlots {};
                int activeCount = 0;
                for (int s = 0; s < numSlots; ++s)
                {
                    if ((note.slotMask & (uint64_t{ 1 } << s)) != 0)
                        activeSlots[static_cast<size_t>(activeCount++)] = s;
                }

                if (activeCount == 1)
                {
                    g.setColour(model.slots[static_cast<size_t>(activeSlots[0])].colour);
                    g.fillRoundedRectangle(rect, 2.5f);
                }
                else
                {
                    const float bandH = rect.getHeight() / static_cast<float>(activeCount);
                    for (int k = 0; k < activeCount; ++k)
                    {
                        g.setColour(model.slots[static_cast<size_t>(activeSlots[static_cast<size_t>(k)])].colour);
                        const juce::Rectangle<float> band(
                            rect.getX(),
                            rect.getY() + static_cast<float>(k) * bandH,
                            rect.getWidth(),
                            bandH + 0.5f);
                        g.fillRect(band);
                    }
                }
            }

            if (isSelected)
            {
                g.setColour(juce::Colours::white);
                g.drawRoundedRectangle(rect, 2.5f, 1.8f);
            }
            else
            {
                g.setColour(juce::Colours::black.withAlpha(0.45f));
                g.drawRoundedRectangle(rect, 2.5f, 0.8f);
            }

            // Draw note name inside rectangle when zoom allows it
            if (rect.getHeight() >= 11.0f && rect.getWidth() >= 24.0f)
            {
                const float fontSize = std::clamp(rect.getHeight() * 0.72f, 9.0f, 13.0f);
                g.setFont(juce::Font(juce::FontOptions(fontSize, juce::Font::bold)));

                juce::Colour textColour = juce::Colours::white;
                if (note.slotMask != 0)
                {
                    int firstSlot = -1;
                    int count = 0;
                    const int numSlots = model.getNumSlots();
                    for (int s = 0; s < numSlots; ++s)
                    {
                        if ((note.slotMask & (uint64_t{ 1 } << s)) != 0)
                        {
                            if (firstSlot < 0)
                                firstSlot = s;
                            ++count;
                        }
                    }
                    if (count == 1 && firstSlot >= 0)
                    {
                        const auto c = model.slots[static_cast<size_t>(firstSlot)].colour;
                        textColour = c.getPerceivedBrightness() > 0.6f
                                         ? juce::Colour(0xFF0D1117)
                                         : juce::Colours::white;
                    }
                }

                const auto textBounds = rect.reduced(3.0f, 0.0f).toNearestInt();
                if (textColour == juce::Colours::white)
                {
                    g.setColour(juce::Colours::black.withAlpha(0.65f));
                    g.drawText(getPitchName(note.pitch), textBounds.translated(1, 1),
                               juce::Justification::centredLeft, false);
                }
                g.setColour(textColour);
                g.drawText(getPitchName(note.pitch), textBounds,
                           juce::Justification::centredLeft, false);
            }
        }

        // 3. Marquee selection box
        if (isMarqueeDragging)
        {
            g.setColour(juce::Colour(0x334FA3FF));
            g.fillRect(marqueeRect);
            g.setColour(juce::Colour(0xFF4FA3FF));
            g.drawRect(marqueeRect, 1.2f);
        }

        // 4. Live Playhead
        const float playheadX = beatToX(playheadPpq);
        if (playheadX >= grid.getX() && playheadX <= grid.getRight())
        {
            g.setColour(hostPlaying ? juce::Colour(0xFFFF4D4F) : juce::Colour(0xAAFF4D4F));
            g.drawLine(playheadX, grid.getY(), playheadX, grid.getBottom(), 1.8f);
        }
    }

    // 5. Left Piano Key Ruler
    {
        const juce::Graphics::ScopedSaveState state(g);
        const juce::Rectangle<int> keyRuler(0, kBeatRulerHeight, kKeyRulerWidth, getHeight() - kBeatRulerHeight);
        g.reduceClipRegion(keyRuler);
        g.setColour(juce::Colour(0xFF1A1D24));
        g.fillRect(keyRuler);

        const int topPitch = std::clamp(yToPitch(grid.getY()) + 1, 0, 127);
        const int bottomPitch = std::clamp(yToPitch(grid.getBottom()) - 1, 0, 127);

        g.setFont(static_cast<float>(std::clamp(rowHeight * 0.72, 8.0, 12.0)));
        for (int p = bottomPitch; p <= topPitch; ++p)
        {
            const float y = pitchToY(p);
            const bool black = isBlackKey(p);

            g.setColour(black ? juce::Colour(0xFF232732) : juce::Colour(0xFFD5DAE2));
            g.fillRect(1.0f, y + 0.5f, static_cast<float>(kKeyRulerWidth - 2),
                       std::max(1.0f, static_cast<float>(rowHeight) - 1.0f));

            if (rowHeight >= 10.0 && (p % 12 == 0 || rowHeight >= 19.0))
            {
                g.setColour(black ? juce::Colour(0xFFC9D1D9) : juce::Colour(0xFF181B22));
                g.drawText(getPitchName(p), 4, static_cast<int>(y), kKeyRulerWidth - 8,
                           static_cast<int>(std::round(rowHeight)),
                           juce::Justification::centredRight, false);
            }
        }
    }

    // 6. Top Beat/Bar Ruler
    {
        const juce::Graphics::ScopedSaveState state(g);
        const juce::Rectangle<int> beatRuler(kKeyRulerWidth, 0, getWidth() - kKeyRulerWidth, kBeatRulerHeight);
        g.reduceClipRegion(beatRuler);
        g.setColour(juce::Colour(0xFF1D2028));
        g.fillRect(beatRuler);

        const int firstBeat = std::max(0, static_cast<int>(std::floor(xToBeat(grid.getX()))));
        const int lastBeat = static_cast<int>(std::ceil(xToBeat(grid.getRight()))) + 1;

        g.setFont(11.0f);
        for (int b = firstBeat; b <= lastBeat; ++b)
        {
            const float x = beatToX(static_cast<double>(b));
            const bool isBar = (b % 4 == 0);
            g.setColour(isBar ? juce::Colour(0xFF565E70) : juce::Colour(0xFF323744));
            g.drawVerticalLine(static_cast<int>(std::round(x)),
                               isBar ? 4.0f : 16.0f,
                               static_cast<float>(kBeatRulerHeight));

            if (isBar)
            {
                const int barNumber = (b / 4) + 1;
                g.setColour(juce::Colour(0xFFB8C0CC));
                g.drawText(juce::String(barNumber),
                           static_cast<int>(x) + 4, 2, 40, kBeatRulerHeight - 4,
                           juce::Justification::centredLeft, false);
            }
        }

        // Playhead triangle on ruler
        const float playheadX = beatToX(playheadPpq);
        if (playheadX >= grid.getX() && playheadX <= grid.getRight())
        {
            juce::Path tri;
            tri.addTriangle(playheadX - 5.0f, static_cast<float>(kBeatRulerHeight - 9),
                            playheadX + 5.0f, static_cast<float>(kBeatRulerHeight - 9),
                            playheadX, static_cast<float>(kBeatRulerHeight));
            g.setColour(juce::Colour(0xFFFF4D4F));
            g.fillPath(tri);
        }
    }

    // Top-left corner cap
    g.setColour(juce::Colour(0xFF1D2028));
    g.fillRect(0, 0, kKeyRulerWidth, kBeatRulerHeight);
    g.setColour(juce::Colour(0xFF2D323E));
    g.drawRect(bounds, 1.0f);
    g.drawHorizontalLine(kBeatRulerHeight, 0.0f, static_cast<float>(getWidth()));
    g.drawVerticalLine(kKeyRulerWidth, 0.0f, static_cast<float>(getHeight()));

    // Empty hint
    if (model.notes.empty() && !isFileDragOver)
    {
        g.setColour(juce::Colour(0xFF7D8590));
        g.setFont(14.0f);
        g.drawText("Drop a .mid file here, click Import .mid, or arm Capture and play",
                   grid.toNearestInt(), juce::Justification::centred, true);
    }

    // File drag overlay
    if (isFileDragOver)
    {
        g.setColour(juce::Colour(0x333E92EB));
        g.fillRect(grid);
        g.setColour(juce::Colour(0xFF3E92EB));
        g.drawRect(grid, 2.0f);
    }
}

void PianoRollComponent::resized()
{
    clampScrollOffsets();
}

void PianoRollComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto pos = e.position;
    const bool cmdOrCtrl = e.mods.isCommandDown() || e.mods.isCtrlDown();

    // Click on left piano key ruler: select all notes of that pitch
    if (pos.x < static_cast<float>(kKeyRulerWidth) && pos.y >= static_cast<float>(kBeatRulerHeight))
    {
        const int clickedPitch = yToPitch(pos.y);
        if (!cmdOrCtrl)
            selectedIds.clear();

        for (const auto& n : model.notes)
        {
            if (n.pitch == clickedPitch)
            {
                if (cmdOrCtrl && selectedIds.count(n.id) > 0)
                    selectedIds.erase(n.id);
                else
                    selectedIds.insert(n.id);
            }
        }
        if (onSelectionChanged)
            onSelectionChanged();
        repaint();
        return;
    }

    const auto grid = getGridBounds();
    if (!grid.contains(pos))
        return;

    // Ctrl + drag: brush-select notes under the pointer
    if (e.mods.isCtrlDown())
    {
        isBrushSelecting = true;
        lastBrushPos = pos;
        const bool eraseMode = e.mods.isShiftDown();
        bool changed = false;
        for (const auto& n : model.notes)
        {
            if (getNoteRect(n).contains(pos))
            {
                if (eraseMode)
                    changed |= (selectedIds.erase(n.id) > 0);
                else
                    changed |= selectedIds.insert(n.id).second;
            }
        }
        if (changed)
        {
            if (onSelectionChanged)
                onSelectionChanged();
            repaint();
        }
        return;
    }

    // Hit test notes (top-most / reverse order)
    const NoteEvent* hitNote = nullptr;
    for (auto it = model.notes.rbegin(); it != model.notes.rend(); ++it)
    {
        if (getNoteRect(*it).contains(pos))
        {
            hitNote = &(*it);
            break;
        }
    }

    if (hitNote != nullptr)
    {
        if (cmdOrCtrl)
        {
            if (selectedIds.count(hitNote->id) > 0)
                selectedIds.erase(hitNote->id);
            else
                selectedIds.insert(hitNote->id);
        }
        else
        {
            selectedIds.clear();
            selectedIds.insert(hitNote->id);
        }

        if (onSelectionChanged)
            onSelectionChanged();
        repaint();
        return;
    }

    // Empty canvas click: start marquee selection
    isMarqueeDragging = true;
    marqueeAdditive = cmdOrCtrl;
    marqueeStart = pos;
    marqueeRect = { pos.x, pos.y, 0.0f, 0.0f };
    if (!marqueeAdditive)
        selectedIds.clear();
    marqueeBaseSelection = selectedIds;

    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

void PianoRollComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (isBrushSelecting)
    {
        const auto pos = e.position;
        const juce::Line<float> stroke(lastBrushPos, pos);
        const bool eraseMode = e.mods.isShiftDown();
        bool changed = false;

        for (const auto& n : model.notes)
        {
            const auto r = getNoteRect(n);
            if (r.contains(pos) || r.intersects(stroke))
            {
                if (eraseMode)
                    changed |= (selectedIds.erase(n.id) > 0);
                else
                    changed |= selectedIds.insert(n.id).second;
            }
        }

        lastBrushPos = pos;
        if (changed)
        {
            if (onSelectionChanged)
                onSelectionChanged();
            repaint();
        }
        return;
    }

    if (!isMarqueeDragging)
        return;

    const auto grid = getGridBounds();
    const float x1 = std::clamp(marqueeStart.x, grid.getX(), grid.getRight());
    const float y1 = std::clamp(marqueeStart.y, grid.getY(), grid.getBottom());
    const float x2 = std::clamp(e.position.x, grid.getX(), grid.getRight());
    const float y2 = std::clamp(e.position.y, grid.getY(), grid.getBottom());

    marqueeRect = juce::Rectangle<float>(std::min(x1, x2), std::min(y1, y2),
                                         std::abs(x2 - x1), std::abs(y2 - y1));

    selectedIds = marqueeBaseSelection;
    for (const auto& n : model.notes)
    {
        if (getNoteRect(n).intersects(marqueeRect))
            selectedIds.insert(n.id);
    }

    if (onSelectionChanged)
        onSelectionChanged();
    repaint();
}

void PianoRollComponent::mouseUp(const juce::MouseEvent&)
{
    if (isBrushSelecting)
        isBrushSelecting = false;

    if (isMarqueeDragging)
    {
        isMarqueeDragging = false;
        repaint();
    }
}

void PianoRollComponent::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const bool cmdOrCtrl = e.mods.isCommandDown() || e.mods.isCtrlDown();
    const bool altDown = e.mods.isAltDown();

    if (cmdOrCtrl && e.mods.isShiftDown())
    {
        const double factor = wheel.deltaY >= 0.0f ? 1.15 : (1.0 / 1.15);
        const double anchorRow = (scrollY + static_cast<double>(e.position.y - static_cast<float>(kBeatRulerHeight))) / rowHeight;
        rowHeight = std::clamp(rowHeight * factor, kMinRowHeight, kMaxRowHeight);
        scrollY = anchorRow * rowHeight - static_cast<double>(e.position.y - static_cast<float>(kBeatRulerHeight));
        clampScrollOffsets();
        repaint();
        return;
    }

    if (altDown)
    {
        const double factor = wheel.deltaY >= 0.0f ? 1.15 : (1.0 / 1.15);
        const double anchorRow = (scrollY + static_cast<double>(e.position.y - static_cast<float>(kBeatRulerHeight))) / rowHeight;
        rowHeight = std::clamp(rowHeight * factor, kMinRowHeight, kMaxRowHeight);
        scrollY = anchorRow * rowHeight - static_cast<double>(e.position.y - static_cast<float>(kBeatRulerHeight));
        clampScrollOffsets();
        repaint();
        return;
    }

    if (cmdOrCtrl)
    {
        const double factor = wheel.deltaY >= 0.0f ? 1.18 : (1.0 / 1.18);
        const double anchorBeat = xToBeat(e.position.x);
        pixelsPerBeat = std::clamp(pixelsPerBeat * factor, kMinPixelsPerBeat, kMaxPixelsPerBeat);
        scrollBeats = anchorBeat - static_cast<double>(e.position.x - static_cast<float>(kKeyRulerWidth)) / pixelsPerBeat;
        clampScrollOffsets();
        repaint();
        return;
    }

    if (std::abs(wheel.deltaX) > 0.001f)
        scrollBeats -= static_cast<double>(wheel.deltaX) * 4.0;
    else if (e.mods.isShiftDown())
        scrollBeats -= static_cast<double>(wheel.deltaY) * 4.0;
    else
        scrollY -= static_cast<double>(wheel.deltaY) * 90.0;

    clampScrollOffsets();
    repaint();
}

bool PianoRollComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        const juce::File f(path);
        if (f.hasFileExtension("mid;midi"))
            return true;
    }
    return false;
}

void PianoRollComponent::fileDragEnter(const juce::StringArray&, int, int)
{
    isFileDragOver = true;
    repaint();
}

void PianoRollComponent::fileDragExit(const juce::StringArray&)
{
    isFileDragOver = false;
    repaint();
}

void PianoRollComponent::filesDropped(const juce::StringArray& files, int, int)
{
    isFileDragOver = false;
    repaint();
    if (onMidiFilesDropped)
        onMidiFilesDropped(files);
}

} // namespace orchsplit
