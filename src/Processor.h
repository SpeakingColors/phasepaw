#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Live.h"
#include "kit/Kit.h"

class PhaseProcessor : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::Thread
{
public:
    PhaseProcessor(); ~PhaseProcessor() override;
    void prepareToPlay(double, int) override; void releaseResources() override {} void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { run(b, false); } void processBlockBypassed(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { run(b, true); }
    bool isBusesLayoutSupported(const BusesLayout&) const override; juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; } const juce::String getName() const override { return "PhasePaw"; }
    bool acceptsMidi() const override { return false; } bool producesMidi() const override { return false; } double getTailLengthSeconds() const override { return .1; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram(int) override {} const juce::String getProgramName(int) override { return "Default"; } void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override; void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState apvts; kit::Presets presets; pp::Listener ears; std::atomic<double> rate { 48000 }; std::atomic<bool> watched { false }; std::atomic<float> keyPeak { 0 };
    static const juce::StringArray& keys(); pp::Set settings() const; bool onKick() const { return raw.at("track")->load() > .5f; } float get(const juce::String& id) const { return raw.at(id)->load(); } void put(const juce::String& id, float v);
    void apply(const pp::Set&); bool autoAlign(); bool aligned() const; pp::View view(int& version) const; void applyNow() { handleAsyncUpdate(); } void finishWork();
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout(); void run(juce::AudioBuffer<float>&, bool); void run() override; void handleAsyncUpdate() override; void build(); void send(const pp::Set&);
    std::map<juce::String, std::atomic<float>*> raw; std::atomic<float> *rFull, *rLo, *rHi, *rLow, *rMono;      // for the audio thread, without any look-up
    std::unique_ptr<pp::Mover> mover; juce::SpinLock lock; std::vector<float> keyMono, mainMono, spare, spareDry0, spareDry1, wait; size_t waitAt = 0; juce::dsp::LinkwitzRileyFilter<float> lowF, highF; float lowMix = 0, monMix = 0, loNow = 0, hiNow = 0, bypMix = 0; std::array<std::vector<float>, 2> dry; size_t dryAt = 0; pp::Set sent, autoSet; bool haveAuto = false; std::atomic<bool> deepNow { false }; bool trackNow = false; mutable juce::CriticalSection viewLock; pp::View shown; int shownVersion = 0; 
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhaseProcessor)
};
