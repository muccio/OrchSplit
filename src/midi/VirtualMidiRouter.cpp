#include "midi/VirtualMidiRouter.h"

#include <algorithm>

namespace orchsplit
{

VirtualMidiRouter::VirtualMidiRouter()
    : juce::Thread("OrchSplit Virtual MIDI")
{
    for (int i = 0; i < kMaxSlots; ++i)
    {
        pendingSlotNames[static_cast<size_t>(i)] = "Slot " + juce::String(i + 1);
        activeSlotNames[static_cast<size_t>(i)] = pendingSlotNames[static_cast<size_t>(i)];
    }

    startThread(juce::Thread::Priority::high);
}

VirtualMidiRouter::~VirtualMidiRouter()
{
    signalThreadShouldExit();
    notify();
    stopThread(1000);
    closeAllDevices();
}

void VirtualMidiRouter::setMode(VirtualMidiMode newMode)
{
    modeAtomic.store(static_cast<int>(newMode), std::memory_order_release);
    devicesDirty.store(true, std::memory_order_release);
    notify();
}

void VirtualMidiRouter::updateSlotNames(const std::vector<SlotConfig>& slots)
{
    {
        const juce::SpinLock::ScopedLockType lock(nameLock);
        const int count = std::min(static_cast<int>(slots.size()), kMaxSlots);
        for (int i = 0; i < count; ++i)
            pendingSlotNames[static_cast<size_t>(i)] = slots[static_cast<size_t>(i)].name;
        for (int i = count; i < kMaxSlots; ++i)
            pendingSlotNames[static_cast<size_t>(i)] = "Slot " + juce::String(i + 1);
    }
    devicesDirty.store(true, std::memory_order_release);
    notify();
}

void VirtualMidiRouter::pushFromAudioThread(const juce::MidiMessage& msg, int slotIndex) noexcept
{
    if (!isVirtualMidiSupported())
        return;

    if (static_cast<VirtualMidiMode>(modeAtomic.load(std::memory_order_relaxed)) == VirtualMidiMode::Off)
        return;

    const int numBytes = msg.getRawDataSize();
    if (numBytes < 1 || numBytes > 3 || msg.isSysEx())
        return;

    const auto scope = fifo.write(1);
    if (scope.blockSize1 > 0)
    {
        const auto* raw = msg.getRawData();
        auto& dst = fifoBuffer[static_cast<size_t>(scope.startIndex1)];
        dst.status = raw[0];
        dst.data1 = numBytes >= 2 ? raw[1] : 0;
        dst.data2 = numBytes >= 3 ? raw[2] : 0;
        dst.slotIndex = static_cast<uint8_t>(std::clamp(slotIndex, 0, kMaxSlots - 1));
    }

    notify();
}

void VirtualMidiRouter::run()
{
    while (!threadShouldExit())
    {
        if (devicesDirty.exchange(false, std::memory_order_acq_rel))
            syncDevices();

        const int ready = fifo.getNumReady();
        if (ready > 0)
        {
            const auto scope = fifo.read(ready);
            auto dispatchRange = [this](int start, int count)
            {
                for (int i = 0; i < count; ++i)
                {
                    const auto& ev = fifoBuffer[static_cast<size_t>(start + i)];
                    const juce::MidiMessage msg(ev.status, ev.data1, ev.data2);

                    if (activeMode == VirtualMidiMode::SingleBus)
                    {
                        if (singleBusOutput != nullptr)
                            singleBusOutput->sendMessageNow(msg);
                    }
                    else if (activeMode == VirtualMidiMode::PerSlot)
                    {
                        auto& out = perSlotOutputs[ev.slotIndex];
                        if (out == nullptr)
                        {
                           #if JUCE_MAC || JUCE_LINUX
                            const juce::String devName = "OrchSplit - " + activeSlotNames[ev.slotIndex];
                            out = juce::MidiOutput::createNewDevice(devName);
                           #endif
                        }
                        if (out != nullptr)
                            out->sendMessageNow(msg);
                    }
                }
            };

            if (scope.blockSize1 > 0)
                dispatchRange(scope.startIndex1, scope.blockSize1);
            if (scope.blockSize2 > 0)
                dispatchRange(scope.startIndex2, scope.blockSize2);
        }
        else
        {
            wait(5);
        }
    }
}

void VirtualMidiRouter::syncDevices()
{
    const auto targetMode = static_cast<VirtualMidiMode>(modeAtomic.load(std::memory_order_acquire));

    std::array<juce::String, kMaxSlots> newNames;
    {
        const juce::SpinLock::ScopedLockType lock(nameLock);
        newNames = pendingSlotNames;
    }

    if (targetMode != activeMode)
    {
        closeAllDevices();
        activeMode = targetMode;

       #if JUCE_MAC || JUCE_LINUX
        if (activeMode == VirtualMidiMode::SingleBus)
            singleBusOutput = juce::MidiOutput::createNewDevice("OrchSplit Out");
       #endif
    }

    if (activeMode == VirtualMidiMode::PerSlot)
    {
        for (int i = 0; i < kMaxSlots; ++i)
        {
            if (activeSlotNames[static_cast<size_t>(i)] != newNames[static_cast<size_t>(i)])
            {
                activeSlotNames[static_cast<size_t>(i)] = newNames[static_cast<size_t>(i)];
                perSlotOutputs[static_cast<size_t>(i)].reset();
            }
        }
    }
    else
    {
        activeSlotNames = newNames;
    }
}

void VirtualMidiRouter::closeAllDevices()
{
    singleBusOutput.reset();
    for (auto& out : perSlotOutputs)
        out.reset();
}

} // namespace orchsplit
