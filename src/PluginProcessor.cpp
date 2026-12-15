#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace orchsplit
{

OrchSplitAudioProcessor::OrchSplitAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    tempDragDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                      .getChildFile("OrchSplit_" + juce::Uuid().toString());
    tempDragDir.createDirectory();

    publishModelToAudio();
}

OrchSplitAudioProcessor::~OrchSplitAudioProcessor()
{
    tempDragDir.deleteRecursively();
}

void OrchSplitAudioProcessor::prepareToPlay(double, int)
{
    for (auto& ch : activeNoteCounts)
        ch.fill(0);
    wasPlaying = false;
    lastPpqStart = 0.0;
    hasLastSlotState = false;
}

void OrchSplitAudioProcessor::releaseResources()
{
}

bool OrchSplitAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;

    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void OrchSplitAudioProcessor::publishModelToAudio()
{
    snapshotBuffer.publish(uiModel.makeSnapshot());
    virtualMidiRouter.updateSlotNames(uiModel.slots);
}

int OrchSplitAudioProcessor::drainCapturedMidi(std::vector<CapturedMidiEvent>& outEvents)
{
    const int ready = captureFifo.getNumReady();
    if (ready <= 0)
        return 0;

    const auto scope = captureFifo.read(ready);
    if (scope.blockSize1 > 0)
    {
        for (int i = 0; i < scope.blockSize1; ++i)
            outEvents.push_back(captureBuffer[static_cast<size_t>(scope.startIndex1 + i)]);
    }
    if (scope.blockSize2 > 0)
    {
        for (int i = 0; i < scope.blockSize2; ++i)
            outEvents.push_back(captureBuffer[static_cast<size_t>(scope.startIndex2 + i)]);
    }
    return ready;
}

juce::File OrchSplitAudioProcessor::createTempMidiFile(const juce::String& fileName)
{
    if (!tempDragDir.exists())
        tempDragDir.createDirectory();

    const juce::String safeName = juce::File::createLegalFileName(fileName);
    const juce::String uniqueName = safeName + "_" + juce::String(++tempFileCounter) + ".mid";
    return tempDragDir.getChildFile(uniqueName);
}

void OrchSplitAudioProcessor::pushCaptureFromAudio(const juce::MidiMessage& msg, double eventPpq) noexcept
{
    if (!msg.isNoteOnOrOff())
        return;

    const auto scope = captureFifo.write(1);
    if (scope.blockSize1 <= 0)
        return;

    auto& dst = captureBuffer[static_cast<size_t>(scope.startIndex1)];
    dst.pitch = std::clamp(msg.getNoteNumber(), 0, 127);
    dst.isNoteOn = msg.isNoteOn();
    dst.velocity = static_cast<uint8_t>(std::clamp<int>(msg.getVelocity(), 1, 127));
    dst.ppq = std::max(0.0, eventPpq);
}

void OrchSplitAudioProcessor::panicAllNotes(juce::MidiBuffer& midiMessages, int sampleOffset) noexcept
{
    std::array<bool, 16> channelHadNotes {};
    for (int ch = 0; ch < 16; ++ch)
    {
        for (int p = 0; p < 128; ++p)
        {
            if (activeNoteCounts[static_cast<size_t>(ch)][static_cast<size_t>(p)] > 0)
            {
                channelHadNotes[static_cast<size_t>(ch)] = true;
                const auto noteOffMsg = juce::MidiMessage::noteOff(ch + 1, p);
                midiMessages.addEvent(noteOffMsg, sampleOffset);
                virtualMidiRouter.pushFromAudioThread(noteOffMsg, 0);
                activeNoteCounts[static_cast<size_t>(ch)][static_cast<size_t>(p)] = 0;
            }
        }
    }

    for (int ch = 0; ch < 16; ++ch)
    {
        if (channelHadNotes[static_cast<size_t>(ch)])
        {
            const auto cc123 = juce::MidiMessage::allNotesOff(ch + 1);
            midiMessages.addEvent(cc123, sampleOffset);
            if (virtualMidiRouter.getMode() == VirtualMidiMode::PerSlot)
            {
                for (int s = 0; s < kMaxSlots; ++s)
                    virtualMidiRouter.pushFromAudioThread(cc123, s);
            }
            else
            {
                virtualMidiRouter.pushFromAudioThread(cc123, 0);
            }
        }
    }
}

void OrchSplitAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;

    bool isPlaying = false;
    double ppqStart = 0.0;
    double bpm = 120.0;

    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            isPlaying = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition())
                ppqStart = *ppq;
            if (const auto tempo = pos->getBpm(); tempo.hasValue() && *tempo > 0.0)
                bpm = *tempo;
        }
    }

    const double beatsPerSecond = bpm / 60.0;
    const double samplesPerBeat = sr / beatsPerSecond;
    const double blockEndPpq = ppqStart + (static_cast<double>(numSamples) / samplesPerBeat);

    playheadPpq.store(ppqStart, std::memory_order_release);
    hostPlaying.store(isPlaying, std::memory_order_release);

    // Live capture of incoming MIDI when armed and transport is playing
    if (captureArmed.load(std::memory_order_acquire) && isPlaying)
    {
        for (const auto metadata : midiMessages)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOnOrOff())
            {
                const double eventPpq = ppqStart + (static_cast<double>(metadata.samplePosition) / samplesPerBeat);
                pushCaptureFromAudio(msg, eventPpq);
            }
        }
    }

    // Clear raw master MIDI so only routed slot MIDI exits the plugin
    midiMessages.clear();

    snapshotBuffer.consume();
    const PlaybackSnapshot& snap = snapshotBuffer.getReadBuffer();

    const int numSlots = std::clamp(snap.numSlots, 1, kMaxSlots);
    bool anySolo = false;
    for (int s = 0; s < numSlots; ++s)
    {
        if (snap.slots[static_cast<size_t>(s)].soloed)
        {
            anySolo = true;
            break;
        }
    }

    std::array<bool, kMaxSlots> slotActive {};
    bool routingChanged = hasLastSlotState && (numSlots != lastNumSlots);
    for (int s = 0; s < numSlots; ++s)
    {
        const auto& slot = snap.slots[static_cast<size_t>(s)];
        slotActive[static_cast<size_t>(s)] = !slot.muted && (!anySolo || slot.soloed);
        if (hasLastSlotState && s < lastNumSlots)
        {
            if (slotActive[static_cast<size_t>(s)] != lastSlotActive[static_cast<size_t>(s)]
                || slot.midiChannel != lastSlotChannel[static_cast<size_t>(s)]
                || slot.transpose != lastSlotTranspose[static_cast<size_t>(s)])
            {
                routingChanged = true;
            }
        }
        lastSlotActive[static_cast<size_t>(s)] = slotActive[static_cast<size_t>(s)];
        lastSlotChannel[static_cast<size_t>(s)] = slot.midiChannel;
        lastSlotTranspose[static_cast<size_t>(s)] = slot.transpose;
    }
    lastNumSlots = numSlots;
    hasLastSlotState = true;

    const bool transportStopped = wasPlaying && !isPlaying;
    const bool loopJump = isPlaying && wasPlaying && (ppqStart < lastPpqStart - 1e-6);

    if (transportStopped || loopJump || routingChanged)
        panicAllNotes(midiMessages, 0);

    if (isPlaying && numSamples > 0)
    {
        for (const auto& note : snap.notes)
        {
            if (note.startBeat >= blockEndPpq)
                break;

            const double noteEnd = note.endBeat();
            if (noteEnd < ppqStart)
                continue;

            if (note.slotMask == 0)
                continue;

            const bool triggerOn = (note.startBeat >= ppqStart && note.startBeat < blockEndPpq);
            const bool triggerOff = (noteEnd >= ppqStart && noteEnd < blockEndPpq);

            if (!triggerOn && !triggerOff)
                continue;

            for (int s = 0; s < numSlots; ++s)
            {
                if (!slotActive[static_cast<size_t>(s)])
                    continue;
                if ((note.slotMask & (uint64_t{ 1 } << s)) == 0)
                    continue;

                const auto& slot = snap.slots[static_cast<size_t>(s)];
                const int ch = std::clamp(slot.midiChannel, 1, 16);
                const int outPitch = std::clamp(note.pitch + slot.transpose, 0, 127);

                if (triggerOn)
                {
                    const int sampleOffset = std::clamp(
                        static_cast<int>(std::llround((note.startBeat - ppqStart) * samplesPerBeat)),
                        0, numSamples - 1);
                    const auto onMsg = juce::MidiMessage::noteOn(ch, outPitch, note.velocity);
                    midiMessages.addEvent(onMsg, sampleOffset);
                    virtualMidiRouter.pushFromAudioThread(onMsg, s);

                    auto& count = activeNoteCounts[static_cast<size_t>(ch - 1)][static_cast<size_t>(outPitch)];
                    if (count < 255)
                        ++count;
                }

                if (triggerOff)
                {
                    const int sampleOffset = std::clamp(
                        static_cast<int>(std::llround((noteEnd - ppqStart) * samplesPerBeat)),
                        0, numSamples - 1);
                    const auto offMsg = juce::MidiMessage::noteOff(ch, outPitch);
                    midiMessages.addEvent(offMsg, sampleOffset);
                    virtualMidiRouter.pushFromAudioThread(offMsg, s);

                    auto& count = activeNoteCounts[static_cast<size_t>(ch - 1)][static_cast<size_t>(outPitch)];
                    if (count > 0)
                        --count;
                }
            }
        }
    }

    wasPlaying = isPlaying;
    lastPpqStart = ppqStart;
}

juce::AudioProcessorEditor* OrchSplitAudioProcessor::createEditor()
{
    return new OrchSplitAudioProcessorEditor(*this);
}

void OrchSplitAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto tree = uiModel.toValueTree();
    tree.setProperty("virtualMidiMode", static_cast<int>(virtualMidiRouter.getMode()), nullptr);

    if (const auto xml = tree.createXml())
        copyXmlToBinary(*xml, destData);
}

void OrchSplitAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr)
        return;

    const auto tree = juce::ValueTree::fromXml(*xml);
    if (!tree.isValid())
        return;

    uiModel.fromValueTree(tree);
    const int modeInt = tree.getProperty("virtualMidiMode", 0);
    virtualMidiRouter.setMode(static_cast<VirtualMidiMode>(std::clamp(modeInt, 0, 2)));

    publishModelToAudio();
}

} // namespace orchsplit

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new orchsplit::OrchSplitAudioProcessor();
}
