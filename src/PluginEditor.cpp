#include "PluginEditor.h"
#include "midi/SmfCodec.h"

#include <algorithm>
#include <vector>

namespace orchsplit
{

void OrchSplitAudioProcessorEditor::DragAllButton::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour(0xFF234E70));
    g.fillRoundedRectangle(b, 5.0f);
    g.setColour(juce::Colour(0xFF3E92EB));
    g.drawRoundedRectangle(b, 5.0f, 1.0f);
    g.setColour(juce::Colours::white);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawText("Drag All .mid", getLocalBounds(), juce::Justification::centred, false);
}

void OrchSplitAudioProcessorEditor::DragAllButton::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragTriggered && e.getDistanceFromDragStart() > 4)
    {
        dragTriggered = true;
        if (onStartDrag)
            onStartDrag();
    }
}

OrchSplitAudioProcessorEditor::OrchSplitAudioProcessorEditor(OrchSplitAudioProcessor& p)
    : AudioProcessorEditor(&p),
      orchProcessor(p),
      pianoRoll(p.getModel()),
      slotPanel(p.getModel())
{
    setSize(1200, 680);
    setResizable(true, true);
    setResizeLimits(980, 520, 2400, 1400);
    setWantsKeyboardFocus(true);

    titleLabel.setText("ORCHSPLIT", juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions(14.5f, juce::Font::bold)));
    titleLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFE6EDF3));
    addAndMakeVisible(titleLabel);

    captureButton.setClickingTogglesState(true);
    captureButton.setToggleState(orchProcessor.isCaptureArmed(), juce::dontSendNotification);
    captureButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF21262D));
    captureButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFFD93025));
    captureButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFC9D1D9));
    captureButton.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    captureButton.onClick = [this]()
    {
        orchProcessor.setCaptureArmed(captureButton.getToggleState());
    };
    addAndMakeVisible(captureButton);

    auto styleToolbarButton = [](juce::TextButton& btn)
    {
        btn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF21262D));
        btn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFE6EDF3));
    };

    styleToolbarButton(importButton);
    importButton.onClick = [this]() { openImportDialog(); };
    addAndMakeVisible(importButton);

    styleToolbarButton(autoSplitButton);
    autoSplitButton.onClick = [this]() { runAutoSplit(); };
    addAndMakeVisible(autoSplitButton);

    for (int v = 1; v <= 16; ++v)
        voiceSelectBox.addItem(v == 1 ? "V1 (Top)" : ("V" + juce::String(v)), v);
    voiceSelectBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF21262D));
    voiceSelectBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xFFE6EDF3));
    voiceSelectBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF30363D));
    voiceSelectBox.setTooltip("Choose Nth voice from top (1..16)");
    voiceSelectBox.setSelectedId(1, juce::dontSendNotification);
    voiceSelectBox.onChange = [this]()
    {
        selectNthVoiceFromTop(voiceSelectBox.getSelectedId());
    };
    addAndMakeVisible(voiceSelectBox);

    styleToolbarButton(selectVoiceButton);
    selectVoiceButton.setTooltip("Select Nth voice from top (Alt+1..9)");
    selectVoiceButton.onClick = [this]()
    {
        selectNthVoiceFromTop(voiceSelectBox.getSelectedId());
    };
    addAndMakeVisible(selectVoiceButton);

    virtualMidiBox.addItem("Virtual MIDI: Off", 1);
    virtualMidiBox.addItem("Virtual MIDI: Single", 2);
    virtualMidiBox.addItem("Virtual MIDI: Per-Slot", 3);
    virtualMidiBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF21262D));
    virtualMidiBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xFFE6EDF3));
    virtualMidiBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF30363D));
    virtualMidiBox.setSelectedId(static_cast<int>(orchProcessor.getVirtualMidiRouter().getMode()) + 1,
                                 juce::dontSendNotification);
    virtualMidiBox.setEnabled(VirtualMidiRouter::isVirtualMidiSupported());
    virtualMidiBox.onChange = [this]()
    {
        const int idx = std::clamp(virtualMidiBox.getSelectedId() - 1, 0, 2);
        orchProcessor.getVirtualMidiRouter().setMode(static_cast<VirtualMidiMode>(idx));
    };
    addAndMakeVisible(virtualMidiBox);

    if (!VirtualMidiRouter::isVirtualMidiSupported())
    {
        virtualMidiStatusLabel.setText("Virtual MIDI N/A on Windows", juce::dontSendNotification);
        virtualMidiStatusLabel.setFont(juce::Font(juce::FontOptions(10.5f)));
        virtualMidiStatusLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFD97706));
        addAndMakeVisible(virtualMidiStatusLabel);
    }

    dragAllButton.setTooltip("Drag all non-empty slots as Type 1 .mid to DAW");
    dragAllButton.onStartDrag = [this]() { exportAllAndDrag(); };
    addAndMakeVisible(dragAllButton);

    styleToolbarButton(clearButton);
    clearButton.onClick = [this]()
    {
        orchProcessor.getModel().notes.clear();
        pianoRoll.clearSelection();
        orchProcessor.publishModelToAudio();
        refreshUI();
    };
    addAndMakeVisible(clearButton);

    styleToolbarButton(zoomOutButton);
    zoomOutButton.setTooltip("Horizontal Zoom Out (Cmd/Ctrl+Wheel)");
    zoomOutButton.onClick = [this]() { pianoRoll.zoomOut(); };
    addAndMakeVisible(zoomOutButton);

    styleToolbarButton(zoomInButton);
    zoomInButton.setTooltip("Horizontal Zoom In (Cmd/Ctrl+Wheel)");
    zoomInButton.onClick = [this]() { pianoRoll.zoomIn(); };
    addAndMakeVisible(zoomInButton);

    styleToolbarButton(vZoomOutButton);
    vZoomOutButton.setTooltip("Vertical Zoom Out (Alt+Wheel)");
    vZoomOutButton.onClick = [this]() { pianoRoll.zoomVerticalOut(); };
    addAndMakeVisible(vZoomOutButton);

    styleToolbarButton(vZoomInButton);
    vZoomInButton.setTooltip("Vertical Zoom In (Alt+Wheel)");
    vZoomInButton.onClick = [this]() { pianoRoll.zoomVerticalIn(); };
    addAndMakeVisible(vZoomInButton);

    pianoRoll.onModelMutated = [this]()
    {
        orchProcessor.publishModelToAudio();
        refreshUI();
    };
    pianoRoll.onSelectionChanged = [this]()
    {
        slotPanel.refresh(pianoRoll.getSelectedNoteIds());
    };
    pianoRoll.onMidiFilesDropped = [this](const juce::StringArray& files)
    {
        for (const auto& path : files)
        {
            const juce::File f(path);
            if (f.hasFileExtension("mid;midi"))
            {
                importMidiFile(f);
                break;
            }
        }
    };
    addAndMakeVisible(pianoRoll);

    slotPanel.onSlotClicked = [this](int slotIndex, bool shiftDown)
    {
        assignSlotToSelection(slotIndex, shiftDown);
    };
    slotPanel.onSlotDragExport = [this](int slotIndex)
    {
        exportSlotAndDrag(slotIndex);
    };
    slotPanel.onSlotConfigChanged = [this]()
    {
        orchProcessor.publishModelToAudio();
        refreshUI();
    };
    slotPanel.onAddSlotRequested = [this]()
    {
        if (orchProcessor.getModel().addSlot())
        {
            orchProcessor.publishModelToAudio();
            refreshUI();
        }
    };
    slotPanel.onDeleteSlotRequested = [this](int slotIndex)
    {
        if (orchProcessor.getModel().removeSlot(slotIndex))
        {
            orchProcessor.publishModelToAudio();
            refreshUI();
        }
    };
    addAndMakeVisible(slotPanel);

    refreshUI();
    startTimerHz(30);
}

OrchSplitAudioProcessorEditor::~OrchSplitAudioProcessorEditor()
{
    stopTimer();
}

void OrchSplitAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xFF0F1115));

    // Top toolbar background
    g.setColour(juce::Colour(0xFF161920));
    g.fillRect(0, 0, getWidth(), 46);
    g.setColour(juce::Colour(0xFF2D323E));
    g.drawHorizontalLine(46, 0.0f, static_cast<float>(getWidth()));
}

void OrchSplitAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    auto toolbar = area.removeFromTop(46).reduced(10, 8);

    titleLabel.setBounds(toolbar.removeFromLeft(94));
    toolbar.removeFromLeft(6);

    captureButton.setBounds(toolbar.removeFromLeft(78));
    toolbar.removeFromLeft(6);
    importButton.setBounds(toolbar.removeFromLeft(88));
    toolbar.removeFromLeft(6);
    autoSplitButton.setBounds(toolbar.removeFromLeft(80));
    toolbar.removeFromLeft(6);
    voiceSelectBox.setBounds(toolbar.removeFromLeft(84));
    toolbar.removeFromLeft(3);
    selectVoiceButton.setBounds(toolbar.removeFromLeft(70));
    toolbar.removeFromLeft(8);
    virtualMidiBox.setBounds(toolbar.removeFromLeft(156));

    if (!VirtualMidiRouter::isVirtualMidiSupported())
    {
        toolbar.removeFromLeft(6);
        virtualMidiStatusLabel.setBounds(toolbar.removeFromLeft(145));
    }

    vZoomInButton.setBounds(toolbar.removeFromRight(30));
    toolbar.removeFromRight(3);
    vZoomOutButton.setBounds(toolbar.removeFromRight(30));
    toolbar.removeFromRight(6);
    zoomInButton.setBounds(toolbar.removeFromRight(30));
    toolbar.removeFromRight(3);
    zoomOutButton.setBounds(toolbar.removeFromRight(30));
    toolbar.removeFromRight(8);
    clearButton.setBounds(toolbar.removeFromRight(58));
    toolbar.removeFromRight(8);
    dragAllButton.setBounds(toolbar.removeFromRight(102));

    constexpr int slotPanelWidth = 350;
    slotPanel.setBounds(area.removeFromRight(slotPanelWidth));
    pianoRoll.setBounds(area);
}

bool OrchSplitAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    const bool cmdOrCtrl = key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();
    const bool shiftDown = key.getModifiers().isShiftDown();
    const int code = key.getKeyCode();

    if (cmdOrCtrl && (code == 'A' || code == 'a'))
    {
        pianoRoll.selectAll();
        return true;
    }

    if (key.isKeyCode(juce::KeyPress::backspaceKey) || key.isKeyCode(juce::KeyPress::deleteKey))
    {
        pianoRoll.deleteSelectedNotes();
        return true;
    }

    if (code >= '1' && code <= '9')
    {
        const int idx = code - '1';
        if (key.getModifiers().isAltDown())
        {
            voiceSelectBox.setSelectedId(idx + 1, juce::dontSendNotification);
            selectNthVoiceFromTop(idx + 1);
            return true;
        }
        assignSlotToSelection(idx, shiftDown);
        return true;
    }

    if (code == '0')
    {
        clearSelectionSlotAssignment();
        return true;
    }

    return false;
}

void OrchSplitAudioProcessorEditor::timerCallback()
{
    pianoRoll.setPlayhead(orchProcessor.getPlayheadPpq(), orchProcessor.isHostPlaying());

    captureDrainScratch.clear();
    if (orchProcessor.drainCapturedMidi(captureDrainScratch) > 0)
    {
        auto& model = orchProcessor.getModel();
        bool addedAny = false;

        for (const auto& ev : captureDrainScratch)
        {
            auto& pending = pendingCaptureNotes[static_cast<size_t>(ev.pitch)];
            if (ev.isNoteOn)
            {
                pending.push_back({ ev.ppq, ev.velocity });
            }
            else if (!pending.empty())
            {
                const auto start = pending.front();
                pending.erase(pending.begin());

                NoteEvent note;
                note.id = model.allocateId();
                note.pitch = ev.pitch;
                note.velocity = start.velocity;
                note.startBeat = start.startPpq;
                note.lengthBeats = std::max(0.05, ev.ppq - start.startPpq);
                note.slotMask = 0;
                model.notes.push_back(note);
                addedAny = true;
            }
        }

        if (addedAny)
        {
            model.sortNotes();
            orchProcessor.publishModelToAudio();
            refreshUI();
        }
    }
}

void OrchSplitAudioProcessorEditor::importMidiFile(const juce::File& file)
{
    auto& model = orchProcessor.getModel();
    std::vector<NoteEvent> imported;
    if (!SmfCodec::importFromFile(file, imported, model.nextNoteId))
        return;

    model.notes = std::move(imported);
    model.sortNotes();
    pianoRoll.clearSelection();
    pianoRoll.scrollToNotes();
    orchProcessor.publishModelToAudio();
    refreshUI();
}

void OrchSplitAudioProcessorEditor::openImportDialog()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Import Standard MIDI File",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        "*.mid;*.midi");

    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this](const juce::FileChooser& chooser)
                             {
                                 const auto file = chooser.getResult();
                                 if (file.existsAsFile())
                                     importMidiFile(file);
                             });
}

void OrchSplitAudioProcessorEditor::runAutoSplit()
{
    auto& model = orchProcessor.getModel();
    const auto targetSlots = model.getActiveTargetSlots();
    if (targetSlots.empty() || model.notes.empty())
        return;

    const auto& selected = pianoRoll.getSelectedNoteIds();
    if (selected.empty())
    {
        VoiceSplitter::autoSplit(model.notes, targetSlots);
    }
    else
    {
        std::vector<NoteEvent> subset;
        std::vector<size_t> subsetIndices;
        for (size_t i = 0; i < model.notes.size(); ++i)
        {
            if (selected.count(model.notes[i].id) > 0)
            {
                subset.push_back(model.notes[i]);
                subsetIndices.push_back(i);
            }
        }

        VoiceSplitter::autoSplit(subset, targetSlots);
        for (size_t k = 0; k < subset.size(); ++k)
            model.notes[subsetIndices[k]].slotMask = subset[k].slotMask;
    }

    orchProcessor.publishModelToAudio();
    refreshUI();
}

void OrchSplitAudioProcessorEditor::selectNthVoiceFromTop(int voiceNumber1Based)
{
    if (voiceNumber1Based < 1)
        return;

    const auto ids = VoiceSplitter::getVoiceNoteIds(orchProcessor.getModel().notes, voiceNumber1Based - 1);
    pianoRoll.setSelectedNoteIds(ids);
}

void OrchSplitAudioProcessorEditor::assignSlotToSelection(int slotIndex, bool toggleLayer)
{
    if (slotIndex < 0 || slotIndex >= orchProcessor.getModel().getNumSlots())
        return;

    const auto& selected = pianoRoll.getSelectedNoteIds();
    if (selected.empty())
        return;

    const uint64_t bit = (uint64_t{ 1 } << slotIndex);
    for (auto& note : orchProcessor.getModel().notes)
    {
        if (selected.count(note.id) == 0)
            continue;

        if (toggleLayer)
            note.slotMask ^= bit;
        else
            note.slotMask = bit;
    }

    orchProcessor.publishModelToAudio();
    refreshUI();
}

void OrchSplitAudioProcessorEditor::clearSelectionSlotAssignment()
{
    const auto& selected = pianoRoll.getSelectedNoteIds();
    if (selected.empty())
        return;

    for (auto& note : orchProcessor.getModel().notes)
    {
        if (selected.count(note.id) > 0)
            note.slotMask = 0;
    }

    orchProcessor.publishModelToAudio();
    refreshUI();
}

void OrchSplitAudioProcessorEditor::exportSlotAndDrag(int slotIndex)
{
    const auto& model = orchProcessor.getModel();
    const auto& slot = model.slots[static_cast<size_t>(slotIndex)];
    const auto tempFile = orchProcessor.createTempMidiFile(slot.name);

    if (SmfCodec::exportSlotToFile(tempFile, model.notes, slot, slotIndex))
        performExternalDragDropOfFiles({ tempFile.getFullPathName() }, false, this);
}

void OrchSplitAudioProcessorEditor::exportAllAndDrag()
{
    const auto& model = orchProcessor.getModel();
    const auto tempFile = orchProcessor.createTempMidiFile("OrchSplit_All");

    if (SmfCodec::exportAllToFile(tempFile, model.notes, model.slots))
        performExternalDragDropOfFiles({ tempFile.getFullPathName() }, false, this);
}

void OrchSplitAudioProcessorEditor::refreshUI()
{
    pianoRoll.repaint();
    slotPanel.refresh(pianoRoll.getSelectedNoteIds());
}

} // namespace orchsplit
