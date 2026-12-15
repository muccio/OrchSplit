#pragma once

#include "dsp/TripleBuffer.h"
#include "midi/VirtualMidiRouter.h"
#include "model/OrchestrationModel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace orchsplit
{

struct CapturedMidiEvent
{
    int pitch = 60;
    uint8_t velocity = 100;
    bool isNoteOn = false;
    double ppq = 0.0;
};

class OrchSplitAudioProcessor : public juce::AudioProcessor
{
public:
    OrchSplitAudioProcessor();
    ~OrchSplitAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // UI Thread API
    OrchestrationModel& getModel() noexcept { return uiModel; }
    const OrchestrationModel& getModel() const noexcept { return uiModel; }

    void publishModelToAudio();
    VirtualMidiRouter& getVirtualMidiRouter() noexcept { return virtualMidiRouter; }

    void setCaptureArmed(bool armed) noexcept { captureArmed.store(armed, std::memory_order_release); }
    bool isCaptureArmed() const noexcept { return captureArmed.load(std::memory_order_acquire); }

    double getPlayheadPpq() const noexcept { return playheadPpq.load(std::memory_order_acquire); }
    bool isHostPlaying() const noexcept { return hostPlaying.load(std::memory_order_acquire); }

    int drainCapturedMidi(std::vector<CapturedMidiEvent>& outEvents);
    juce::File createTempMidiFile(const juce::String& fileName);

private:
    void pushCaptureFromAudio(const juce::MidiMessage& msg, double eventPpq) noexcept;
    void panicAllNotes(juce::MidiBuffer& midiMessages, int sampleOffset) noexcept;

    OrchestrationModel uiModel;
    TripleBuffer<PlaybackSnapshot> snapshotBuffer;
    VirtualMidiRouter virtualMidiRouter;

    std::atomic<bool> captureArmed { false };
    std::atomic<double> playheadPpq { 0.0 };
    std::atomic<bool> hostPlaying { false };

    static constexpr int kCaptureFifoSize = 2048;
    juce::AbstractFifo captureFifo { kCaptureFifoSize };
    std::array<CapturedMidiEvent, kCaptureFifoSize> captureBuffer {};

    // Audio-thread-only playback state
    std::array<std::array<uint8_t, 128>, 16> activeNoteCounts {};
    std::array<bool, kMaxSlots> lastSlotActive {};
    std::array<int, kMaxSlots> lastSlotChannel {};
    std::array<int, kMaxSlots> lastSlotTranspose {};
    int lastNumSlots = 0;
    bool hasLastSlotState = false;
    bool wasPlaying = false;
    double lastPpqStart = 0.0;

    juce::File tempDragDir;
    int tempFileCounter = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OrchSplitAudioProcessor)
};

} // namespace orchsplit
