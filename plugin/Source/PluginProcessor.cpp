// SpinDrum — AudioProcessor. SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

// Audio input only for the SAMPLING card (never sent to the output). The Standalone opens the sound card's
// inputs; in a plugin the input bus starts disabled and the host enables it when it can feed an instrument.
// The AU (an instrument, aumu) gets no input: auval and most AU hosts expect none. Same as Lauki.
AudioProcessor::BusesProperties SpinDrumProcessor::makeBuses()
{
    auto buses = BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true);
    const auto wrapper = PluginHostType::getPluginLoadedAs();
    if (wrapper == AudioProcessor::wrapperType_AudioUnit) return buses;
    return buses.withInput ("Input", AudioChannelSet::stereo(), wrapper == AudioProcessor::wrapperType_Standalone);
}

SpinDrumProcessor::SpinDrumProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "PARAMS", spindrum::createParameterLayout())
{
    pMaster = apvts.getRawParameterValue ("masterVolume");
    pTempo = apvts.getRawParameterValue ("tempo");
    pSync = apvts.getRawParameterValue ("sync");
    pPitchMin = apvts.getRawParameterValue ("pitchMin");
    pPitchMax = apvts.getRawParameterValue ("pitchMax");
    pPitchGrid = apvts.getRawParameterValue ("pitchGrid");
    pScale = apvts.getRawParameterValue ("scale");
    pPitchOn = apvts.getRawParameterValue ("pitchOn");
    pPanOn = apvts.getRawParameterValue ("panOn");
    pLimiter = apvts.getRawParameterValue ("limiter");
    model.takeLimiterDb = [this] { return limiter.takeReductionDb(); };
    writerThread.startThread();
    if (auto* mm = MessageManager::getInstanceWithoutCreating(); mm != nullptr && mm->isThisTheMessageThread())
        refreshStateCache();
    else
        triggerAsyncUpdate();
    startTimer (1000);
}

SpinDrumProcessor::~SpinDrumProcessor()
{
    destructionLock = ixi::TimedMessageLock::ifNeeded();
    stopTimer();
    cancelPendingUpdate();
    stopRecording();
    writerThread.stopThread (2000);
}

void SpinDrumProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sampleRate = sampleRate > 0 ? sampleRate : 44100.0;   // as the recorder does
    const bool another = ! exactlyEqual (currentSampleRate.exchange (sampleRate), sampleRate);
    monoScratch.setSize (2, std::max (1, samplesPerBlock) * 2, false, true, false);
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
    setLatencySamples (ixi::Limiter::latency (sampleRate));   // the same with the limiter off
    framesNextSample = -1;
    model.recorder.prepare (sampleRate, samplesPerBlock);
    if (another && (recording.load() || model.recorder.rateChanged())) triggerAsyncUpdate();   // maybe not the message thread
}

bool SpinDrumProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    return (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono())
        && (in.isDisabled() || in == AudioChannelSet::stereo() || in == AudioChannelSet::mono());
}

void SpinDrumProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    model.recorder.captureInput (buffer, getTotalNumInputChannels(), n);   // the input is never sent to the output
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
    midi.clear();

    spindrum::Params p;
    p.masterDb = pMaster->load (std::memory_order_relaxed);
    p.pitchMin = pPitchMin->load (std::memory_order_relaxed);
    p.pitchMax = std::max (pPitchMax->load (std::memory_order_relaxed), p.pitchMin + 1.0f);
    p.pitchGrid = spindrum::pitchGridFromIndex ((int) std::lround (pPitchGrid->load (std::memory_order_relaxed)));
    p.scale = spindrum::clampScale ((int) std::lround (pScale->load (std::memory_order_relaxed)));
    p.pitchOn = pPitchOn->load (std::memory_order_relaxed) >= 0.5f;
    p.panOn = pPanOn->load (std::memory_order_relaxed) >= 0.5f;
    p.bpm = pTempo->load (std::memory_order_relaxed);
    p.sync = pSync->load (std::memory_order_relaxed) >= 0.5f;
    p.paused = model.paused.load (std::memory_order_relaxed);

    // the host's tempo and position (plugins; the Standalone has no play head)
    if (wrapperType != wrapperType_Standalone)
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                if (const auto bpm = pos->getBpm(); bpm.hasValue() && *bpm > 0) p.bpm = *bpm;
                if (const auto ppq = pos->getPpqPosition(); ppq.hasValue())
                {
                    p.hostHasPosition = true;
                    p.hostPpq = *ppq;
                }
                else if (const auto samples = pos->getTimeInSamples(); samples.hasValue() && pos->getBpm().hasValue()
                                                                     && *pos->getBpm() > 0 && getSampleRate() > 0)
                {
                    // JUCE's LV2 wrapper gives the song position in samples but no ppq. While the song plays on
                    // (this block starts where the last one ended) the beats are added up at each block's
                    // tempo, so they follow the tempo changes of the song. After a start, seek or loop they
                    // come from the current tempo: exact when the song has one tempo up to there (DECISIONS.md).
                    const double beatsPerSample = *pos->getBpm() / 60.0 / getSampleRate();
                    p.hostHasPosition = true;
                    p.hostPpq = pos->getIsPlaying() && *samples == framesNextSample ? framesNextPpq
                                                                                    : (double) *samples * beatsPerSample;
                    framesNextSample = pos->getIsPlaying() ? *samples + n : -1;
                    framesNextPpq = p.hostPpq + (double) n * beatsPerSample;
                }
                p.hostPlaying = pos->getIsPlaying();
            }
    model.hostSync.store (p.hostHasPosition, std::memory_order_relaxed);

    // the output bus says how many channels the host hears: the buffer has max (inputs, outputs) channels, so a
    // mono output with a stereo input still has two (channel 0 is the one heard: it gets the mono downmix)
    const int numOut = jlimit (1, 2, std::min (buffer.getNumChannels(), getTotalNumOutputChannels()));
    float* L = buffer.getWritePointer (0);
    float* R = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R != nullptr)
        engine.process (L, R, n, p);
    else
    {
        if (monoScratch.getNumSamples() < n) { buffer.clear(); return; }   // bigger block than announced: no allocation here
        float* sL = monoScratch.getWritePointer (0);
        float* sR = monoScratch.getWritePointer (1);
        engine.process (sL, sR, n, p);
        for (int i = 0; i < n; ++i) L[i] = 0.5f * (sL[i] + sR[i]);
    }
    limiter.on.store (pLimiter->load (std::memory_order_relaxed) >= 0.5f, std::memory_order_relaxed);
    limiter.process (L, R, n);   // after Vol, before the meters, SAMPLING and Rec WAV
    engine.meter (L, R, n);
    model.recorder.process (L, R, n);

    // a file goes on only at the rate of its header, or it would play at another pitch
    if (recording.load (std::memory_order_relaxed) && exactlyEqual (recordingRate.load (std::memory_order_relaxed), currentSampleRate.load (std::memory_order_relaxed)))
    {
        const SpinLock::ScopedTryLockType lock (writerLock);
        if (lock.isLocked() && threadedWriter != nullptr)
        {
            const float* chans[2] = { L, R != nullptr ? R : L };
            if (threadedWriter->write (chans, n)) recordedSamples.fetch_add (n, std::memory_order_relaxed);
        }
    }
}

void SpinDrumProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    // JUCE's default leaves the input channels in the buffer: with an input bus, a bypass would pass the input
    // to the output. SpinDrum is an instrument: bypassed, it is silent.
    buffer.clear();
    midi.clear();
}

// ---------------------------------------------------------------- Rec WAV
bool SpinDrumProcessor::startRecording (File& fileOut, String& error)
{
    stopRecording();
    auto dir = recordDir != File() ? recordDir : File::getSpecialLocation (File::userMusicDirectory).getChildFile ("SpinDrum");
    if (! dir.createDirectory()) { error = "Cannot create " + dir.getFullPathName(); return false; }
    fileOut = dir.getChildFile ("spindrum_" + Time::getCurrentTime().formatted ("%Y_%m_%d_%H_%M_%S") + ".wav").getNonexistentSibling();
    std::unique_ptr<OutputStream> stream = std::make_unique<FileOutputStream> (fileOut);
    if (static_cast<FileOutputStream*> (stream.get())->failedToOpen()) { error = "Cannot write " + fileOut.getFullPathName(); return false; }
    const double rate = currentSampleRate.load();
    WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions {}
                                                   .withSampleRate (rate)
                                                   .withNumChannels (2)
                                                   .withBitsPerSample (24));
    if (writer == nullptr) { error = "Cannot create the WAV writer"; return false; }
    auto tw = std::make_unique<AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 65536);
    {
        const SpinLock::ScopedLockType lock (writerLock);
        threadedWriter = std::move (tw);
    }
    recordedSamples = 0;
    recordFile = fileOut;
    recordingRate = rate;
    recording = true;
    return true;
}

bool SpinDrumProcessor::stopRecording()
{
    recording = false;
    std::unique_ptr<AudioFormatWriter::ThreadedWriter> old;
    {
        const SpinLock::ScopedLockType lock (writerLock);
        old = std::move (threadedWriter);
    }
    if (old == nullptr) return false;
    old.reset();   // flushes and closes the file
    // nothing reached the file (e.g. the audio engine was stopped): do not leave an empty WAV behind. The size of
    // the file says nothing here: JUCE's WAV header alone is about 100 bytes.
    if (recordedSamples.load() == 0) { recordFile.deleteFile(); return false; }
    return true;
}

double SpinDrumProcessor::recordingSeconds() const { return (double) recordedSamples.load() / recordingRate.load(); }

void SpinDrumProcessor::endRecordingsOfAnotherRate()
{
    model.stopRecorderIfRateChanged();
    if (! recording.load() || exactlyEqual (recordingRate.load(), currentSampleRate.load())) return;
    const auto name = recordFile.getFileName();
    model.notifyToast (stopRecording() ? "Rec WAV stopped: the sample rate changed. Saved: " + name : String ("Rec WAV stopped: the sample rate changed."), true);
}

// ---------------------------------------------------------------- state (ixi-juce-guide §6, TimedMessageLock.h)
void SpinDrumProcessor::writeState (MemoryBlock& destData)
{
    ValueTree root ("SPINDRUMSTATE");
    root.setProperty ("version", 1, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (model.toValueTree(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void SpinDrumProcessor::readState (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("SPINDRUMSTATE")) return;
    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    auto m = root.getChildWithName ("MODEL");
    if (m.isValid()) model.fromValueTree (m);
}

void SpinDrumProcessor::refreshStateCache()
{
    MemoryBlock mb;
    writeState (mb);
    const ScopedLock sl (stateCacheLock);
    stateCache = std::move (mb);
}

void SpinDrumProcessor::getStateInformation (MemoryBlock& destData)
{
    const auto mm = ixi::TimedMessageLock::ifNeeded();
    if (mm == nullptr || mm->isLocked())
    {
        {
            const ScopedLock sl (stateCacheLock);
            if (hasPendingState) { destData = pendingState; return; }
        }
        writeState (destData);
        return;
    }
    const ScopedLock sl (stateCacheLock);
    destData = hasPendingState ? pendingState : stateCache;
}

void SpinDrumProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto mm = ixi::TimedMessageLock::ifNeeded();
    if (mm == nullptr || mm->isLocked())
    {
        uint32 mine;
        {   // pending while it is applied, here too: another thread that asks meanwhile must not get the old cache
            const ScopedLock sl (stateCacheLock);
            mine = ++stateCounter; pendingState.replaceAll (data, (size_t) sizeInBytes); hasPendingState = true;
        }
        readState (data, sizeInBytes);
        refreshStateCache();
        forgetPendingState (mine);
        return;
    }
    { const ScopedLock sl (stateCacheLock); ++stateCounter; pendingState.replaceAll (data, (size_t) sizeInBytes); hasPendingState = true; }
    triggerAsyncUpdate();
}

void SpinDrumProcessor::handleAsyncUpdate()
{
    endRecordingsOfAnotherRate();
    MemoryBlock mb;
    uint32 mine = 0;
    bool pending = false;
    {
        const ScopedLock sl (stateCacheLock);
        pending = hasPendingState;
        if (pending) { mb = pendingState; mine = stateCounter; }   // a copy: until the cache is new, getState needs it
    }
    if (pending) readState (mb.getData(), (int) mb.getSize());
    refreshStateCache();                                           // also asked for by a constructor off the message thread
    if (pending) forgetPendingState (mine);
}

void SpinDrumProcessor::forgetPendingState (uint32 applied)      // only after refreshStateCache()
{
    const ScopedLock sl (stateCacheLock);
    if (applied != stateCounter) return;                           // another state came meanwhile, with its own async update
    hasPendingState = false;
    pendingState.reset();
}

AudioProcessorEditor* SpinDrumProcessor::createEditor() { return new SpinDrumEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SpinDrumProcessor(); }
