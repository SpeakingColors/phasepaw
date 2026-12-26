#pragma once
#include "Views.h"
class PhaseBody : public kit::Shell, private juce::Timer
{
public:
    explicit PhaseBody(PhaseProcessor&); ~PhaseBody() override { stopTimer(); p.watched = false; } void paint(Graphics&) override; bool keyPressed(const juce::KeyPress&) override; void refresh() { timerCallback(); } Feed feed; void align(); void reset();
private:
    void timerCallback() override; template <class T> T* own(T* c) { parts.add(c); addAndMakeVisible(c); return c; } void flip(const char* id) { p.put(id, p.get(id) > .5f ? 0.f : 1.f); refresh(); } String hint() const;
    PhaseProcessor& p; juce::OwnedArray<juce::Component> parts; TraceView* trace; Dial* dial; BandView* bands; kit::Btn *full, *resetB, *trackB, *autoB, *deep, *onB, *pol, *mono, *low, *bestR, *bestT; Track *rot, *time; String verdict, words, level, source, band; Colour vc; double msgUntil = 0; String msg; float key = 0;
};
struct PhaseBodyHolder { explicit PhaseBodyHolder(PhaseProcessor& p) : body(p) {} PhaseBody body; };
class PhaseEditor : private PhaseBodyHolder, public kit::ShellEditor { public: explicit PhaseEditor(PhaseProcessor& p) : PhaseBodyHolder(p), kit::ShellEditor(p, body) {} PhaseBody& window() { return body; } };
