#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <numeric>
#include <vector>

namespace orchsplit
{

inline constexpr int kDefaultNumSlots = 16;
inline constexpr int kMaxSlots = 64;

struct NoteEvent
{
    uint32_t id = 0;
    int pitch = 60;
    uint8_t velocity = 100;
    double startBeat = 0.0;
    double lengthBeats = 1.0;
    uint64_t slotMask = 0;

    double endBeat() const noexcept { return startBeat + lengthBeats; }
};

struct SlotConfig
{
    juce::String name;
    juce::Colour colour;
    int midiChannel = 1;
    int transpose = 0;
    bool muted = false;
    bool soloed = false;
};

inline juce::Colour getDefaultSlotColour(int index) noexcept
{
    static constexpr std::array<uint32_t, 16> kPalette {
        0xFFE05252, // 1: Crimson Red
        0xFFE88A38, // 2: Warm Amber
        0xFFE5C038, // 3: Gold
        0xFF8CD147, // 4: Lime Green
        0xFF34C77B, // 5: Emerald
        0xFF2CB5C0, // 6: Teal
        0xFF3E92EB, // 7: Sky Blue
        0xFF6B6CE8, // 8: Indigo
        0xFFA663E8, // 9: Violet
        0xFFDB5EB5, // 10: Magenta
        0xFFFF7A8A, // 11: Coral Pink
        0xFFFFA66B, // 12: Peach
        0xFF63D9B5, // 13: Mint
        0xFF56C3E8, // 14: Cyan
        0xFF9EA8FF, // 15: Periwinkle
        0xFFD4A05A  // 16: Ochre
    };

    const auto base = juce::Colour(kPalette[static_cast<size_t>(index % 16)]);
    const int cycle = index / 16;
    if (cycle == 0)
        return base;
    return base.withRotatedHue(0.08f * static_cast<float>(cycle));
}

inline SlotConfig makeDefaultSlot(int index)
{
    SlotConfig s;
    s.name = "Slot " + juce::String(index + 1);
    s.colour = getDefaultSlotColour(index);
    s.midiChannel = (index % 16) + 1;
    s.transpose = 0;
    s.muted = false;
    s.soloed = false;
    return s;
}

inline std::vector<SlotConfig> makeDefaultSlots(int count = kDefaultNumSlots)
{
    std::vector<SlotConfig> slots;
    const int n = std::clamp(count, 1, kMaxSlots);
    slots.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        slots.push_back(makeDefaultSlot(i));
    return slots;
}

class VoiceSplitter
{
public:
    static constexpr double kOverlapToleranceBeats = 0.05;

    static std::vector<std::vector<size_t>> groupVoices(const std::vector<NoteEvent>& notes)
    {
        std::vector<std::vector<size_t>> groups;
        if (notes.empty())
            return groups;

        std::vector<size_t> order(notes.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&notes](size_t a, size_t b)
        {
            if (notes[a].startBeat < notes[b].startBeat)
                return true;
            if (notes[b].startBeat < notes[a].startBeat)
                return false;
            return notes[a].pitch > notes[b].pitch;
        });

        size_t idx = 0;
        while (idx < order.size())
        {
            const size_t firstIdx = order[idx];
            const double groupStart = notes[firstIdx].startBeat;
            double groupMinEnd = notes[firstIdx].endBeat();

            std::vector<size_t> group;
            group.push_back(firstIdx);
            ++idx;

            while (idx < order.size())
            {
                const size_t candIdx = order[idx];
                const double candStart = notes[candIdx].startBeat;
                const bool simultaneous = (candStart <= groupStart + kOverlapToleranceBeats);
                const bool overlapping = (candStart < groupMinEnd - kOverlapToleranceBeats);

                if (!simultaneous && !overlapping)
                    break;

                group.push_back(candIdx);
                groupMinEnd = std::min(groupMinEnd, notes[candIdx].endBeat());
                ++idx;
            }

            std::sort(group.begin(), group.end(), [&notes](size_t a, size_t b)
            {
                if (notes[a].pitch != notes[b].pitch)
                    return notes[a].pitch > notes[b].pitch;
                return notes[a].startBeat < notes[b].startBeat;
            });

            groups.push_back(std::move(group));
        }

        return groups;
    }

    static std::vector<uint32_t> getVoiceNoteIds(const std::vector<NoteEvent>& notes, int voiceIndexZeroBased)
    {
        std::vector<uint32_t> ids;
        if (voiceIndexZeroBased < 0 || notes.empty())
            return ids;

        const auto groups = groupVoices(notes);
        const auto targetIdx = static_cast<size_t>(voiceIndexZeroBased);
        for (const auto& group : groups)
        {
            if (targetIdx < group.size())
                ids.push_back(notes[group[targetIdx]].id);
        }
        return ids;
    }

    static void autoSplit(std::vector<NoteEvent>& notes, const std::vector<int>& targetSlots)
    {
        if (notes.empty() || targetSlots.empty())
            return;

        const auto groups = groupVoices(notes);
        for (const auto& group : groups)
        {
            for (size_t k = 0; k < group.size(); ++k)
            {
                const size_t slotPos = std::min(k, targetSlots.size() - 1);
                const int targetSlot = std::clamp(targetSlots[slotPos], 0, kMaxSlots - 1);
                notes[group[k]].slotMask = (uint64_t{ 1 } << targetSlot);
            }
        }
    }
};

struct PlaybackSnapshot
{
    std::vector<NoteEvent> notes;
    std::array<SlotConfig, kMaxSlots> slots {};
    int numSlots = kDefaultNumSlots;
};

class OrchestrationModel
{
public:
    std::vector<NoteEvent> notes;
    std::vector<SlotConfig> slots = makeDefaultSlots(kDefaultNumSlots);
    uint32_t nextNoteId = 1;

    uint32_t allocateId() noexcept { return nextNoteId++; }

    int getNumSlots() const noexcept { return static_cast<int>(slots.size()); }

    bool addSlot()
    {
        if (static_cast<int>(slots.size()) >= kMaxSlots)
            return false;

        slots.push_back(makeDefaultSlot(static_cast<int>(slots.size())));
        return true;
    }

    bool removeSlot(int index)
    {
        if (slots.size() <= 1 || index < 0 || index >= static_cast<int>(slots.size()))
            return false;

        slots.erase(slots.begin() + index);

        const uint64_t lowMask = (index == 0) ? 0ULL : ((uint64_t{ 1 } << index) - 1ULL);
        for (auto& n : notes)
        {
            const uint64_t low = n.slotMask & lowMask;
            const uint64_t high = (index + 1 < kMaxSlots) ? ((n.slotMask >> (index + 1)) << index) : 0ULL;
            n.slotMask = low | high;
        }
        return true;
    }

    void sortNotes()
    {
        std::sort(notes.begin(), notes.end(), [](const NoteEvent& a, const NoteEvent& b)
        {
            if (a.startBeat < b.startBeat)
                return true;
            if (b.startBeat < a.startBeat)
                return false;
            return a.pitch < b.pitch;
        });
    }

    PlaybackSnapshot makeSnapshot() const
    {
        PlaybackSnapshot snap;
        snap.notes = notes;
        std::sort(snap.notes.begin(), snap.notes.end(), [](const NoteEvent& a, const NoteEvent& b)
        {
            if (a.startBeat < b.startBeat)
                return true;
            if (b.startBeat < a.startBeat)
                return false;
            return a.pitch < b.pitch;
        });
        snap.numSlots = std::clamp(static_cast<int>(slots.size()), 1, kMaxSlots);
        for (int i = 0; i < snap.numSlots; ++i)
            snap.slots[static_cast<size_t>(i)] = slots[static_cast<size_t>(i)];
        return snap;
    }

    std::vector<int> getActiveTargetSlots() const
    {
        std::vector<int> active;
        for (int i = 0; i < static_cast<int>(slots.size()); ++i)
        {
            if (!slots[static_cast<size_t>(i)].muted)
                active.push_back(i);
        }
        return active;
    }

    juce::ValueTree toValueTree() const
    {
        juce::ValueTree root("OrchSplitState");
        root.setProperty("nextNoteId", static_cast<int64_t>(nextNoteId), nullptr);

        juce::ValueTree slotsTree("Slots");
        for (int i = 0; i < static_cast<int>(slots.size()); ++i)
        {
            const auto& s = slots[static_cast<size_t>(i)];
            juce::ValueTree st("Slot");
            st.setProperty("index", i, nullptr);
            st.setProperty("name", s.name, nullptr);
            st.setProperty("colour", s.colour.toString(), nullptr);
            st.setProperty("midiChannel", s.midiChannel, nullptr);
            st.setProperty("transpose", s.transpose, nullptr);
            st.setProperty("muted", s.muted, nullptr);
            st.setProperty("soloed", s.soloed, nullptr);
            slotsTree.addChild(st, -1, nullptr);
        }
        root.addChild(slotsTree, -1, nullptr);

        juce::ValueTree notesTree("Notes");
        for (const auto& n : notes)
        {
            juce::ValueTree nt("Note");
            nt.setProperty("id", static_cast<int64_t>(n.id), nullptr);
            nt.setProperty("pitch", n.pitch, nullptr);
            nt.setProperty("velocity", static_cast<int>(n.velocity), nullptr);
            nt.setProperty("startBeat", n.startBeat, nullptr);
            nt.setProperty("lengthBeats", n.lengthBeats, nullptr);
            nt.setProperty("slotMask", static_cast<int64_t>(n.slotMask), nullptr);
            notesTree.addChild(nt, -1, nullptr);
        }
        root.addChild(notesTree, -1, nullptr);

        return root;
    }

    void fromValueTree(const juce::ValueTree& root)
    {
        if (!root.isValid() || !root.hasType("OrchSplitState"))
            return;

        slots.clear();
        notes.clear();

        nextNoteId = static_cast<uint32_t>(std::max<int64_t>(1, root.getProperty("nextNoteId", 1)));

        if (auto slotsTree = root.getChildWithName("Slots"); slotsTree.isValid() && slotsTree.getNumChildren() > 0)
        {
            const int count = std::clamp(slotsTree.getNumChildren(), 1, kMaxSlots);
            for (int i = 0; i < count; ++i)
            {
                const auto st = slotsTree.getChild(i);
                SlotConfig s = makeDefaultSlot(i);
                s.name = st.getProperty("name", s.name);
                if (st.hasProperty("colour"))
                    s.colour = juce::Colour::fromString(st.getProperty("colour").toString());
                s.midiChannel = std::clamp<int>(st.getProperty("midiChannel", (i % 16) + 1), 1, 16);
                s.transpose = std::clamp<int>(st.getProperty("transpose", 0), -24, 24);
                s.muted = static_cast<bool>(st.getProperty("muted", false));
                s.soloed = static_cast<bool>(st.getProperty("soloed", false));
                slots.push_back(std::move(s));
            }
        }
        else
        {
            slots = makeDefaultSlots(kDefaultNumSlots);
        }

        uint32_t maxSeenId = 0;
        if (auto notesTree = root.getChildWithName("Notes"); notesTree.isValid())
        {
            notes.reserve(static_cast<size_t>(notesTree.getNumChildren()));
            for (const auto& nt : notesTree)
            {
                NoteEvent n;
                n.id = static_cast<uint32_t>(static_cast<int64_t>(nt.getProperty("id", 0)));
                if (n.id == 0)
                    n.id = allocateId();
                maxSeenId = std::max(maxSeenId, n.id);
                n.pitch = std::clamp<int>(nt.getProperty("pitch", 60), 0, 127);
                n.velocity = static_cast<uint8_t>(std::clamp<int>(nt.getProperty("velocity", 100), 1, 127));
                n.startBeat = std::max(0.0, static_cast<double>(nt.getProperty("startBeat", 0.0)));
                n.lengthBeats = std::max(0.01, static_cast<double>(nt.getProperty("lengthBeats", 1.0)));
                n.slotMask = static_cast<uint64_t>(static_cast<int64_t>(nt.getProperty("slotMask", 0)));
                notes.push_back(n);
            }
        }

        if (nextNoteId <= maxSeenId)
            nextNoteId = maxSeenId + 1;

        sortNotes();
    }
};

} // namespace orchsplit
