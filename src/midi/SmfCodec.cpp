#include "midi/SmfCodec.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace orchsplit
{

namespace
{
double computeTicksToBeats(int timeFormat) noexcept
{
    if (timeFormat > 0)
        return 1.0 / static_cast<double>(timeFormat);

    // Negative timeFormat encodes SMPTE: upper byte = -fps, lower byte = ticks per frame.
    // Fallback to 120 BPM (2.0 beats/sec) to convert SMPTE seconds to PPQ beats.
    const int rawFps = -(timeFormat >> 8);
    const double fps = (rawFps == 29) ? 29.97 : (rawFps > 0 ? static_cast<double>(rawFps) : 30.0);
    const int rawTpf = (timeFormat & 0xFF);
    const double tpf = rawTpf > 0 ? static_cast<double>(rawTpf) : 40.0;
    return 2.0 / (fps * tpf);
}

bool writeMidiFileToDisk(const juce::File& file, const juce::MidiFile& midiFile)
{
    if (file.existsAsFile())
        file.deleteFile();

    juce::FileOutputStream stream(file);
    if (!stream.openedOk())
        return false;

    const bool ok = midiFile.writeTo(stream);
    stream.flush();
    return ok;
}

juce::MidiMessageSequence buildSlotSequence(const std::vector<NoteEvent>& notes,
                                            const SlotConfig& slot,
                                            int slotIndex,
                                            bool includeTempoMeta)
{
    juce::MidiMessageSequence seq;
    seq.addEvent(juce::MidiMessage::textMetaEvent(3, slot.name), 0.0);
    if (includeTempoMeta)
    {
        seq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0.0);
        seq.addEvent(juce::MidiMessage::tempoMetaEvent(500000), 0.0);
    }

    const int channel = std::clamp(slot.midiChannel, 1, 16);
    const uint64_t maskBit = (uint64_t{ 1 } << slotIndex);
    double firstNoteStartTick = -1.0;

    for (const auto& note : notes)
    {
        if ((note.slotMask & maskBit) == 0)
            continue;

        const int outPitch = std::clamp(note.pitch + slot.transpose, 0, 127);
        const double startTick = std::round(std::max(0.0, note.startBeat) * static_cast<double>(SmfCodec::kExportTpqn));
        const double endBeat = std::max(note.startBeat + 0.01, note.startBeat + note.lengthBeats);
        const double endTick = std::round(endBeat * static_cast<double>(SmfCodec::kExportTpqn));

        if (firstNoteStartTick < 0.0 || startTick < firstNoteStartTick)
            firstNoteStartTick = startTick;

        seq.addEvent(juce::MidiMessage::noteOn(channel, outPitch, note.velocity), startTick);
        seq.addEvent(juce::MidiMessage::noteOff(channel, outPitch), std::max(startTick + 1.0, endTick));
    }

    // Anchor the MIDI clip at beat 0 (tick 0) with a silent channel event when notes start later,
    // so DAWs preserve leading empty space on drag & drop instead of trimming to the first note.
    if (firstNoteStartTick > 0.0)
        seq.addEvent(juce::MidiMessage::controllerEvent(channel, 123, 0), 0.0);

    seq.sort();
    seq.updateMatchedPairs();
    return seq;
}
} // namespace

bool SmfCodec::importFromFile(const juce::File& file,
                              std::vector<NoteEvent>& outNotes,
                              uint32_t& nextId)
{
    juce::FileInputStream stream(file);
    if (!stream.openedOk())
        return false;

    juce::MidiFile midiFile;
    if (!midiFile.readFrom(stream))
        return false;

    const double ticksToBeats = computeTicksToBeats(midiFile.getTimeFormat());
    std::vector<NoteEvent> imported;

    struct PendingNote
    {
        double startBeat = 0.0;
        uint8_t velocity = 100;
    };

    for (int t = 0; t < midiFile.getNumTracks(); ++t)
    {
        const auto* track = midiFile.getTrack(t);
        if (track == nullptr)
            continue;

        std::array<std::array<std::vector<PendingNote>, 128>, 16> pending {};

        for (int e = 0; e < track->getNumEvents(); ++e)
        {
            const auto* holder = track->getEventPointer(e);
            if (holder == nullptr)
                continue;

            const auto& msg = holder->message;
            const double beat = std::max(0.0, msg.getTimeStamp() * ticksToBeats);

            if (msg.isNoteOn())
            {
                const int ch = std::clamp(msg.getChannel() - 1, 0, 15);
                const int pitch = std::clamp(msg.getNoteNumber(), 0, 127);
                const uint8_t vel = static_cast<uint8_t>(std::clamp<int>(msg.getVelocity(), 1, 127));
                pending[static_cast<size_t>(ch)][static_cast<size_t>(pitch)].push_back({ beat, vel });
            }
            else if (msg.isNoteOff())
            {
                const int ch = std::clamp(msg.getChannel() - 1, 0, 15);
                const int pitch = std::clamp(msg.getNoteNumber(), 0, 127);
                auto& stack = pending[static_cast<size_t>(ch)][static_cast<size_t>(pitch)];
                if (!stack.empty())
                {
                    const auto start = stack.front();
                    stack.erase(stack.begin());

                    NoteEvent note;
                    note.id = nextId++;
                    note.pitch = pitch;
                    note.velocity = start.velocity;
                    note.startBeat = start.startBeat;
                    note.lengthBeats = std::max(0.01, beat - start.startBeat);
                    note.slotMask = 0;
                    imported.push_back(note);
                }
            }
        }
    }

    std::sort(imported.begin(), imported.end(), [](const NoteEvent& a, const NoteEvent& b)
    {
        if (a.startBeat < b.startBeat)
            return true;
        if (b.startBeat < a.startBeat)
            return false;
        return a.pitch < b.pitch;
    });

    outNotes = std::move(imported);
    return !outNotes.empty();
}

bool SmfCodec::exportSlotToFile(const juce::File& file,
                                const std::vector<NoteEvent>& notes,
                                const SlotConfig& slot,
                                int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= kMaxSlots)
        return false;

    const uint64_t maskBit = (uint64_t{ 1 } << slotIndex);
    const bool hasAnyNote = std::any_of(notes.begin(), notes.end(), [maskBit](const NoteEvent& n)
    {
        return (n.slotMask & maskBit) != 0;
    });

    if (!hasAnyNote)
        return false;

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(kExportTpqn);
    midiFile.addTrack(buildSlotSequence(notes, slot, slotIndex, true));

    return writeMidiFileToDisk(file, midiFile);
}

bool SmfCodec::exportAllToFile(const juce::File& file,
                               const std::vector<NoteEvent>& notes,
                               const std::vector<SlotConfig>& slots)
{
    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(kExportTpqn);

    // Track 0: Conductor / tempo meta track for clean Type 1 DAW import
    juce::MidiMessageSequence metaTrack;
    metaTrack.addEvent(juce::MidiMessage::textMetaEvent(3, "OrchSplit"), 0.0);
    metaTrack.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0.0);
    metaTrack.addEvent(juce::MidiMessage::tempoMetaEvent(500000), 0.0);
    midiFile.addTrack(metaTrack);

    int exportedTracks = 0;
    const int count = std::min(static_cast<int>(slots.size()), kMaxSlots);
    for (int i = 0; i < count; ++i)
    {
        const uint64_t maskBit = (uint64_t{ 1 } << i);
        const bool hasNotes = std::any_of(notes.begin(), notes.end(), [maskBit](const NoteEvent& n)
        {
            return (n.slotMask & maskBit) != 0;
        });

        if (!hasNotes)
            continue;

        midiFile.addTrack(buildSlotSequence(notes, slots[static_cast<size_t>(i)], i, false));
        ++exportedTracks;
    }

    if (exportedTracks == 0)
        return false;

    return writeMidiFileToDisk(file, midiFile);
}

} // namespace orchsplit
