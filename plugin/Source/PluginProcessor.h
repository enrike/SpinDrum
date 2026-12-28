// SpinDrum — AudioProcessor: parameters, the engine, the model, WAV recording and the plugin state.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>

#include "dsp/SpinEngine.h"
#include "Model.h"
#include "ixi/source/Limiter.h"
#include "ixi/snippets/TimedMessageLock.h"

class SpinDrumProcessor : public juce::AudioProcessor,
                          private juce::AsyncUpdater,
                          private juce::Timer
{
public:
    SpinDrumProcessor();
    ~SpinDrumProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;   // silence
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SpinDrum"; }
    bool acceptsMidi() const override { return true; }     // no MIDI yet (DECISIONS 11): kept so hosts see an instrument
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- Rec WAV (top bar) ----
    bool startRecording (juce::File& fileOut, juce::String& error);
    bool stopRecording();   // false: nothing was recorded (the empty file is deleted)
    bool isRecording() const { return recording.load(); }
    double recordingSeconds() const;
    juce::File recordDir;                    // empty = Music/SpinDrum (tests use another)

    // Declared first so that it is released after every other member (see TimedMessageLock.h)
    std::unique_ptr<ixi::TimedMessageLock> destructionLock;

    spindrum::SpinEngine engine;
    ixi::Limiter limiter;                    // at the output (ixi guide §6)
    juce::AudioProcessorValueTreeState apvts;
    spindrum::Model model { engine, apvts };

private:
    static BusesProperties makeBuses();

    void writeState (juce::MemoryBlock&);
    void readState (const void* data, int size);
    void refreshStateCache();
    void handleAsyncUpdate() override;
    void forgetPendingState (juce::uint32 applied);
    void timerCallback() override { endRecordingsOfAnotherRate(); refreshStateCache(); }
    juce::CriticalSection stateCacheLock;
    juce::MemoryBlock stateCache, pendingState;
    bool hasPendingState = false;
    juce::uint32 stateCounter = 0;           // one more with every setState, also under stateCacheLock

    std::atomic<float>* pMaster = nullptr;
    std::atomic<float>* pTempo = nullptr;
    std::atomic<float>* pSync = nullptr;
    std::atomic<float>* pPitchMin = nullptr;
    std::atomic<float>* pPitchMax = nullptr;
    std::atomic<float>* pPitchGrid = nullptr;
    std::atomic<float>* pScale = nullptr;
    std::atomic<float>* pPitchOn = nullptr;
    std::atomic<float>* pPanOn = nullptr;
    std::atomic<float>* pLimiter = nullptr;

    void endRecordingsOfAnotherRate();       // SAMPLING and Rec WAV (ixi guide §6); message thread
    std::atomic<double> currentSampleRate { 44100.0 }, recordingRate { 44100.0 };
    juce::AudioBuffer<float> monoScratch;
    // Hosts that give the song position in samples but no beats (JUCE's LV2 wrapper): while the song plays on
    // without a jump, the beats are added up block by block at each block's tempo, so tempo changes in the
    // song keep the grid (audio thread only).
    int64_t framesNextSample = -1;
    double framesNextPpq = 0.0;

    juce::TimeSliceThread writerThread { "SpinDrum recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::SpinLock writerLock;
    std::atomic<bool> recording { false };
    std::atomic<juce::int64> recordedSamples { 0 };
    juce::File recordFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpinDrumProcessor)
};
