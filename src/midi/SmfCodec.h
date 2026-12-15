#pragma once

#include "model/OrchestrationModel.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <vector>

namespace orchsplit
{

class SmfCodec
{
public:
    static constexpr int kExportTpqn = 960;

    static bool importFromFile(const juce::File& file,
                               std::vector<NoteEvent>& outNotes,
                               uint32_t& nextId);

    static bool exportSlotToFile(const juce::File& file,
                                 const std::vector<NoteEvent>& notes,
                                 const SlotConfig& slot,
                                 int slotIndex);

    static bool exportAllToFile(const juce::File& file,
                                const std::vector<NoteEvent>& notes,
                                const std::vector<SlotConfig>& slots);
};

} // namespace orchsplit
