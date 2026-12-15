#pragma once

#include "model/OrchestrationModel.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace orchsplit
{

enum class VirtualMidiMode : int
{
    Off = 0,
    SingleBus = 1,
    PerSlot = 2
};

class VirtualMidiRouter : private juce::Thread
{
public:
    VirtualMidiRouter();
    ~VirtualMidiRouter() override;

    static constexpr bool isVirtualMidiSupported() noexcept
    {
       #if JUCE_MAC || JUCE_LINUX
        return true;
       #else
        return false;
       #endif
    }

    void setMode(VirtualMidiMode newMode);
    VirtualMidiMode getMode() const noexcept { return static_cast<VirtualMidiMode>(modeAtomic.load(std::memory_order_acquire)); }

    void updateSlotNames(const std::vector<SlotConfig>& slots);

    // RT-safe: called from processBlock
    void pushFromAudioThread(const juce::MidiMessage& msg, int slotIndex) noexcept;

private:
    struct QueuedMidiEvent
    {
        uint8_t status = 0;
        uint8_t data1 = 0;
        uint8_t data2 = 0;
        uint8_t slotIndex = 0;
    };

    void run() override;
    void syncDevices();
    void closeAllDevices();

    static constexpr int kFifoCapacity = 4096;
    juce::AbstractFifo fifo { kFifoCapacity };
    std::array<QueuedMidiEvent, kFifoCapacity> fifoBuffer {};

    std::atomic<int> modeAtomic { static_cast<int>(VirtualMidiMode::Off) };
    std::atomic<bool> devicesDirty { false };

    juce::SpinLock nameLock;
    std::array<juce::String, kMaxSlots> pendingSlotNames;

    VirtualMidiMode activeMode = VirtualMidiMode::Off;
    std::array<juce::String, kMaxSlots> activeSlotNames;

    std::unique_ptr<juce::MidiOutput> singleBusOutput;
    std::array<std::unique_ptr<juce::MidiOutput>, kMaxSlots> perSlotOutputs;
};

} // namespace orchsplit
