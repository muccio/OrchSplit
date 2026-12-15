#include "ui/SlotPanelComponent.h"

#include <algorithm>
#include <unordered_set>

namespace orchsplit
{

namespace
{
class ColourPickerContent : public juce::Component,
                            private juce::ChangeListener
{
public:
    ColourPickerContent(juce::Colour initialColour, std::function<void(juce::Colour)> onChange)
        : selector(juce::ColourSelector::showColourAtTop | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace),
          callback(std::move(onChange))
    {
        selector.setCurrentColour(initialColour, juce::dontSendNotification);
        selector.addChangeListener(this);
        addAndMakeVisible(selector);
        setSize(260, 280);
    }

    ~ColourPickerContent() override
    {
        selector.removeChangeListener(this);
    }

    void resized() override
    {
        selector.setBounds(getLocalBounds().reduced(6));
    }

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override
    {
        if (callback)
            callback(selector.getCurrentColour());
    }

    juce::ColourSelector selector;
    std::function<void(juce::Colour)> callback;
};
} // namespace

void SlotRowComponent::DragHandle::paint(juce::Graphics& g)
{
    g.setColour(juce::Colour(0xFF8B949E));
    const auto b = getLocalBounds().toFloat();
    const float cx = b.getCentreX();
    const float cy = b.getCentreY();
    for (int row = -1; row <= 1; ++row)
    {
        for (int col = -1; col <= 1; col += 2)
        {
            g.fillEllipse(cx + static_cast<float>(col) * 2.5f - 1.2f,
                          cy + static_cast<float>(row) * 4.5f - 1.2f,
                          2.4f, 2.4f);
        }
    }
}

void SlotRowComponent::DragHandle::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragTriggered && e.getDistanceFromDragStart() > 4)
    {
        dragTriggered = true;
        if (onStartDrag)
            onStartDrag();
    }
}

void SlotRowComponent::ColorSwatchButton::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f, 3.0f);
    g.setColour(colour);
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawRoundedRectangle(b, 3.0f, 0.8f);
}

void SlotRowComponent::ColorSwatchButton::mouseDown(const juce::MouseEvent&)
{
    if (onClicked)
        onClicked();
}

SlotRowComponent::SlotRowComponent(int index, OrchestrationModel& m)
    : slotIndex(index), model(m)
{
    dragHandle.setTooltip("Drag slot as .mid to DAW");
    dragHandle.onStartDrag = [this]()
    {
        if (onDragHandleStarted)
            onDragHandleStarted(slotIndex);
    };
    addAndMakeVisible(dragHandle);

    colorSwatch.setTooltip("Click to change slot colour");
    colorSwatch.onClicked = [this]() { openColourPicker(); };
    addAndMakeVisible(colorSwatch);

    nameLabel.setEditable(false, true, false);
    nameLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFE6EDF3));
    nameLabel.setColour(juce::Label::backgroundWhenEditingColourId, juce::Colour(0xFF0D1117));
    nameLabel.setColour(juce::Label::outlineWhenEditingColourId, juce::Colour(0xFF3E92EB));
    nameLabel.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
    nameLabel.setInterceptsMouseClicks(false, false);
    nameLabel.onTextChange = [this]()
    {
        if (slotIndex < 0 || slotIndex >= model.getNumSlots())
            return;
        auto text = nameLabel.getText().trim();
        if (text.isEmpty())
            text = "Slot " + juce::String(slotIndex + 1);
        model.slots[static_cast<size_t>(slotIndex)].name = text;
        nameLabel.setText(text, juce::dontSendNotification);
        if (onSlotConfigChanged)
            onSlotConfigChanged();
    };
    addAndMakeVisible(nameLabel);

    for (int ch = 1; ch <= 16; ++ch)
        channelBox.addItem("Ch " + juce::String(ch), ch);
    channelBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF21262D));
    channelBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xFFC9D1D9));
    channelBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF30363D));
    channelBox.setTooltip("MIDI Output Channel");
    channelBox.onChange = [this]()
    {
        if (slotIndex < 0 || slotIndex >= model.getNumSlots())
            return;
        model.slots[static_cast<size_t>(slotIndex)].midiChannel = std::clamp(channelBox.getSelectedId(), 1, 16);
        if (onSlotConfigChanged)
            onSlotConfigChanged();
    };
    addAndMakeVisible(channelBox);

    transposeSlider.setSliderStyle(juce::Slider::LinearBarVertical);
    transposeSlider.setRange(-24.0, 24.0, 1.0);
    transposeSlider.setTextValueSuffix(" st");
    transposeSlider.setColour(juce::Slider::trackColourId, juce::Colour(0xFF21262D));
    transposeSlider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xFFC9D1D9));
    transposeSlider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xFF30363D));
    transposeSlider.setTooltip("Transpose (-24 to +24 semitones)");
    transposeSlider.onValueChange = [this]()
    {
        if (slotIndex < 0 || slotIndex >= model.getNumSlots())
            return;
        model.slots[static_cast<size_t>(slotIndex)].transpose =
            std::clamp(static_cast<int>(std::round(transposeSlider.getValue())), -24, 24);
        if (onSlotConfigChanged)
            onSlotConfigChanged();
    };
    addAndMakeVisible(transposeSlider);

    muteButton.setClickingTogglesState(true);
    muteButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF21262D));
    muteButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFFD97706));
    muteButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFF8B949E));
    muteButton.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    muteButton.onClick = [this]()
    {
        if (slotIndex < 0 || slotIndex >= model.getNumSlots())
            return;
        model.slots[static_cast<size_t>(slotIndex)].muted = muteButton.getToggleState();
        if (onSlotConfigChanged)
            onSlotConfigChanged();
    };
    addAndMakeVisible(muteButton);

    soloButton.setClickingTogglesState(true);
    soloButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF21262D));
    soloButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFF2563EB));
    soloButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFF8B949E));
    soloButton.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    soloButton.onClick = [this]()
    {
        if (slotIndex < 0 || slotIndex >= model.getNumSlots())
            return;
        model.slots[static_cast<size_t>(slotIndex)].soloed = soloButton.getToggleState();
        if (onSlotConfigChanged)
            onSlotConfigChanged();
    };
    addAndMakeVisible(soloButton);

    deleteButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF21262D));
    deleteButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFF8B949E));
    deleteButton.setTooltip("Delete slot");
    deleteButton.onClick = [this]()
    {
        if (onDeleteClicked)
            onDeleteClicked(slotIndex);
    };
    addAndMakeVisible(deleteButton);
}

void SlotRowComponent::openColourPicker()
{
    if (slotIndex < 0 || slotIndex >= model.getNumSlots())
        return;

    const auto currentCol = model.slots[static_cast<size_t>(slotIndex)].colour;
    const int capturedIndex = slotIndex;
    auto content = std::make_unique<ColourPickerContent>(
        currentCol,
        [this, capturedIndex](juce::Colour newColour)
        {
            if (capturedIndex >= 0 && capturedIndex < model.getNumSlots())
            {
                model.slots[static_cast<size_t>(capturedIndex)].colour = newColour;
                colorSwatch.colour = newColour;
                colorSwatch.repaint();
                if (onSlotConfigChanged)
                    onSlotConfigChanged();
            }
        });

    juce::CallOutBox::launchAsynchronously(std::move(content),
                                           colorSwatch.getScreenBounds(),
                                           nullptr);
}

void SlotRowComponent::refreshFromModel(int noteCount, bool anySelectedHasSlot, bool canDelete)
{
    if (slotIndex < 0 || slotIndex >= model.getNumSlots())
        return;

    cachedNoteCount = noteCount;
    highlighted = anySelectedHasSlot;

    const auto& slot = model.slots[static_cast<size_t>(slotIndex)];
    colorSwatch.colour = slot.colour;
    colorSwatch.repaint();
    nameLabel.setText(slot.name, juce::dontSendNotification);
    channelBox.setSelectedId(std::clamp(slot.midiChannel, 1, 16), juce::dontSendNotification);
    transposeSlider.setValue(static_cast<double>(slot.transpose), juce::dontSendNotification);
    muteButton.setToggleState(slot.muted, juce::dontSendNotification);
    soloButton.setToggleState(slot.soloed, juce::dontSendNotification);
    deleteButton.setEnabled(canDelete);
    repaint();
}

void SlotRowComponent::paint(juce::Graphics& g)
{
    if (slotIndex < 0 || slotIndex >= model.getNumSlots())
        return;

    const auto& slot = model.slots[static_cast<size_t>(slotIndex)];
    const auto bounds = getLocalBounds().toFloat().reduced(2.0f, 1.5f);

    g.setColour(highlighted ? juce::Colour(0xFF252B36) : juce::Colour(0xFF1B1F26));
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(highlighted ? slot.colour.withAlpha(0.85f) : juce::Colour(0xFF2B313B));
    g.drawRoundedRectangle(bounds, 5.0f, highlighted ? 1.4f : 1.0f);

    // Note count badge on the right (before delete button)
    const juce::Rectangle<float> badge(bounds.getRight() - 56.0f, bounds.getCentreY() - 9.0f, 26.0f, 18.0f);
    g.setColour(cachedNoteCount > 0 ? slot.colour.withAlpha(0.22f) : juce::Colour(0xFF21262D));
    g.fillRoundedRectangle(badge, 4.0f);
    g.setColour(cachedNoteCount > 0 ? juce::Colour(0xFFE6EDF3) : juce::Colour(0xFF6E7681));
    g.setFont(10.5f);
    g.drawText(juce::String(cachedNoteCount), badge.toNearestInt(), juce::Justification::centred, false);
}

void SlotRowComponent::resized()
{
    auto area = getLocalBounds().reduced(5, 6);
    dragHandle.setBounds(area.removeFromLeft(16));
    area.removeFromLeft(2);
    colorSwatch.setBounds(area.removeFromLeft(12));
    area.removeFromLeft(5);

    deleteButton.setBounds(area.removeFromRight(20));
    area.removeFromRight(3);
    area.removeFromRight(26); // note count badge
    area.removeFromRight(4);

    soloButton.setBounds(area.removeFromRight(22));
    area.removeFromRight(2);
    muteButton.setBounds(area.removeFromRight(22));
    area.removeFromRight(3);
    transposeSlider.setBounds(area.removeFromRight(44));
    area.removeFromRight(3);
    channelBox.setBounds(area.removeFromRight(52));
    area.removeFromRight(4);
    nameLabel.setBounds(area);
}

void SlotRowComponent::mouseDown(const juce::MouseEvent& e)
{
    if (e.getNumberOfClicks() == 2 && nameLabel.getBounds().contains(e.getPosition()))
    {
        nameLabel.showEditor();
        return;
    }

    if (onRowClicked)
        onRowClicked(slotIndex, e.mods.isShiftDown());
}

SlotPanelComponent::SlotPanelComponent(OrchestrationModel& m)
    : model(m)
{
    headerLabel.setText("SLOTS (16)", juce::dontSendNotification);
    headerLabel.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    headerLabel.setColour(juce::Label::textColourId, juce::Colour(0xFF8B949E));
    addAndMakeVisible(headerLabel);

    addSlotButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF21262D));
    addSlotButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFE6EDF3));
    addSlotButton.setTooltip("Add a new destination slot (up to 64)");
    addSlotButton.onClick = [this]()
    {
        if (onAddSlotRequested)
            onAddSlotRequested();
    };
    addAndMakeVisible(addSlotButton);

    viewport.setViewedComponent(&listContainer, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);

    syncRowCount();
}

void SlotPanelComponent::syncRowCount()
{
    const int numSlots = model.getNumSlots();

    while (static_cast<int>(rows.size()) > numSlots)
    {
        listContainer.removeChildComponent(rows.back().get());
        rows.pop_back();
    }

    while (static_cast<int>(rows.size()) < numSlots)
    {
        const int idx = static_cast<int>(rows.size());
        auto row = std::make_unique<SlotRowComponent>(idx, model);
        row->onRowClicked = [this](int slotIdx, bool shiftDown)
        {
            if (onSlotClicked)
                onSlotClicked(slotIdx, shiftDown);
        };
        row->onDragHandleStarted = [this](int slotIdx)
        {
            if (onSlotDragExport)
                onSlotDragExport(slotIdx);
        };
        row->onDeleteClicked = [this](int slotIdx)
        {
            if (onDeleteSlotRequested)
                onDeleteSlotRequested(slotIdx);
        };
        row->onSlotConfigChanged = [this]()
        {
            if (onSlotConfigChanged)
                onSlotConfigChanged();
        };
        listContainer.addAndMakeVisible(row.get());
        rows.push_back(std::move(row));
    }

    for (int i = 0; i < numSlots; ++i)
        rows[static_cast<size_t>(i)]->setSlotIndex(i);

    headerLabel.setText("SLOTS (" + juce::String(numSlots) + ")", juce::dontSendNotification);
    addSlotButton.setEnabled(numSlots < kMaxSlots);
}

void SlotPanelComponent::refresh(const std::unordered_set<uint32_t>& selectedNoteIds)
{
    syncRowCount();

    const int numSlots = model.getNumSlots();
    std::vector<int> counts(static_cast<size_t>(numSlots), 0);
    std::vector<bool> selectedHas(static_cast<size_t>(numSlots), false);

    for (const auto& n : model.notes)
    {
        const bool isSel = selectedNoteIds.count(n.id) > 0;
        for (int s = 0; s < numSlots; ++s)
        {
            if ((n.slotMask & (uint64_t{ 1 } << s)) != 0)
            {
                ++counts[static_cast<size_t>(s)];
                if (isSel)
                    selectedHas[static_cast<size_t>(s)] = true;
            }
        }
    }

    const bool canDelete = (numSlots > 1);
    for (int i = 0; i < numSlots; ++i)
    {
        rows[static_cast<size_t>(i)]->refreshFromModel(counts[static_cast<size_t>(i)],
                                                       selectedHas[static_cast<size_t>(i)],
                                                       canDelete);
    }

    resized();
}

void SlotPanelComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xFF161920));
    g.setColour(juce::Colour(0xFF2D323E));
    g.drawVerticalLine(0, 0.0f, static_cast<float>(getHeight()));
}

void SlotPanelComponent::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(34).reduced(8, 5);
    addSlotButton.setBounds(header.removeFromRight(58));
    headerLabel.setBounds(header);

    viewport.setBounds(area);

    const int numSlots = static_cast<int>(rows.size());
    constexpr int rowHeight = 44;
    const int contentWidth = std::max(280, viewport.getWidth() - (viewport.isVerticalScrollBarShown() ? 10 : 0));
    listContainer.setSize(contentWidth, numSlots * rowHeight + 4);

    for (int i = 0; i < numSlots; ++i)
        rows[static_cast<size_t>(i)]->setBounds(2, i * rowHeight + 2, contentWidth - 4, rowHeight - 2);
}

} // namespace orchsplit
