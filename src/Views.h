// The displays and controls of the window, drawn like the mockup.
#pragma once
#include "Processor.h"
#include "kit/Shell.h"
using juce::Colour; using juce::Graphics; using juce::String; using RF = juce::Rectangle<float>; using RI = juce::Rectangle<int>; using Just = juce::Justification;
namespace hue { inline const Colour kick { 0xffFF1383 }, bass { 0xff02EBBA }, sum { 0xffFFD100 }, good { 0xff02EBBA }, warn { 0xffFFD100 }, bad { 0xffFF1383 }, dim { 0xffc3c7d2 }, grid { 0xff262b36 }, line { 0xff343746 }; }
inline float textW(const juce::Font& f, const String& t) { return juce::GlyphArrangement::getStringWidth(f, t); }
inline void say(Graphics& g, const String& t, float x, float midY, const juce::Font& f, Colour c, int j = -1) { g.setFont(f); g.setColour(c); const float w = textW(f, t) + 2; g.drawText(t, RF(x - (j == 0 ? w * .5f : j > 0 ? w : 0), midY - 12, w, 24), j < 0 ? Just::centredLeft : j ? Just::centredRight : Just::centred, false); }
inline void panel(Graphics& g, RF r, const kit::Look& L) { g.setColour(juce::Colours::black.withAlpha(.3f)); g.fillRoundedRectangle(r.translated(0, 3).expanded(1), 15); r = r.reduced(.5f); g.setColour(L.pn); g.fillRoundedRectangle(r, 14); g.setGradientFill({ juce::Colours::white.withAlpha(.055f), 0, r.getY(), juce::Colours::white.withAlpha(.01f), 0, r.getY() + 70, false }); g.fillRoundedRectangle(r, 14); g.setColour(juce::Colours::white.withAlpha(.09f)); g.drawRoundedRectangle(r, 14, 1); }
inline void heading(Graphics& g, const String& t, float x, float midY, const kit::Look& L) { g.setColour(L.pre.withAlpha(.35f)); g.fillEllipse(x - 3, midY - 6, 12, 12); g.setColour(L.pre); g.fillEllipse(x, midY - 3, 6, 6); say(g, t.toUpperCase(), x + 15, midY, kit::fBold(16, .13f), L.ttl); }
inline void glowLine(Graphics& g, const juce::Path& p, Colour c, float w, float size) { for (const auto& [m, a] : { std::pair<float, float> { 1.f, .06f }, { .6f, .1f }, { .3f, .16f } }) { if (size <= 0) break; g.setColour(c.withMultipliedAlpha(a)); g.strokePath(p, juce::PathStrokeType(w + size * m, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); } g.setColour(c); g.strokePath(p, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
inline double relTo(double c, double best) { return juce::jlimit(-1., 1., c / juce::jmax(1e-6, best)); }
inline Colour corrColour(double c) { if (c <= -.25) return hue::bad; if (c < -.15) return hue::bad.interpolatedWith(hue::warn, (float) ((c + .25) / .1)); if (c < .6) return hue::warn; if (c < .7) return hue::warn.interpolatedWith(hue::good, (float) ((c - .6) / .1)); return hue::good; }
inline String signedNum(double v, int d) { auto s = String(v, d); if (s == "-0.0" || s == "-0.00") s = s.substring(1); return (s.startsWithChar('-') ? "" : "+") + s; }

/** What the window knows: the newest picture from the listener and what follows from it. */
struct Feed { explicit Feed(PhaseProcessor& q) : p(q) {} PhaseProcessor& p; pp::View v; pp::Set set; int version = -1; bool onKick = false, keySeen = false; int state() const { if (! v.data) return 3; const double a = relTo(v.corr, v.best); return a >= .7 ? 0 : a >= -.2 ? 1 : 2; } Colour colour() const { const Colour c[] { hue::good, hue::warn, hue::bad, hue::dim }; return c[state()]; } Colour still() const { return onKick ? hue::bass : hue::kick; } Colour moving() const { return onKick ? hue::kick : hue::bass; } };

/** The button with a lamp. */
class Lamp : public kit::Btn { public: using kit::Btn::Btn; void paintButton(Graphics& g, bool hi, bool) override { const auto r = getLocalBounds().toFloat().reduced(.5f); const bool on = getToggleState(); if (on) { g.setGradientFill({ Colour(0xff7df7da), 0, 0, Colour(0xff02c79d), 0, r.getBottom(), false }); g.fillRoundedRectangle(r, 8); } else { g.setColour(ui.L().pn2); g.fillRoundedRectangle(r, 8); } g.setColour(on ? Colour(0xffb6ffee) : hi ? ui.L().selbd : hue::line); g.drawRoundedRectangle(r, 8, 1); const auto f = kit::fSemi(h, .03f); const float w = textW(f, text) + 16, x = r.getCentreX() - w * .5f; g.setColour(on ? juce::Colours::white : Colour(0xff2a2d36)); g.fillEllipse(x, r.getCentreY() - 4.5f, 9, 9); if (! on) { g.setColour(juce::Colours::black.withAlpha(.6f)); g.drawEllipse(x, r.getCentreY() - 4.5f, 9, 9, 1); } say(g, text, x + 16, r.getCentreY(), f, on ? Colour(0xff04130f) : hue::dim); } };
class AutoButton : public kit::Btn { public: using kit::Btn::Btn; void paintButton(Graphics& g, bool hi, bool down) override; };

/** A slider whose track shows the result at every position. */
class Track : public kit::ValueCtl
{
public:
    Track(kit::Ui& u, juce::RangedAudioParameter& p, const String& t, const String& tip, bool isTime, Feed& f) : kit::ValueCtl(u, p, t, tip, { [&p](float v) { return p.getText(p.convertTo0to1(v), 32); }, {} }), time(isTime), feed(f) { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); }
    void paint(Graphics&) override; void press(const juce::MouseEvent& e) override { if (! e.mods.isShiftDown()) { acc = juce::jlimit(0.f, 1.f, (e.position.x - 9) / span()); setNorm(acc); } } void move(const juce::MouseEvent& e) override { acc = juce::jlimit(0.f, 1.f, acc + (e.position.x - last.x) / span() * (e.mods.isShiftDown() ? .15f : 1.f)); setNorm(acc); } float value() const { return val; }
private:
    float span() const { return (float) getWidth() - 18; } bool time; Feed& feed;
};
class TraceView : public kit::Tipped
{
public:
    TraceView(kit::Ui& u, Feed& f) : ui(u), feed(f) { setTitle("Kick and bass"); setTooltip("Top: kick (pink) and bass (mint) on top of each other after the last kick hit, only the low end inside the chosen band. Bottom: their sum, the low end you hear in mono. Pink shading: kick and bass push in opposite directions. Green shading: they add up. Drag sideways to shift this track in time, double click to reset."); }
    void paint(Graphics&) override; void mouseMove(const juce::MouseEvent& e) override { hover = e.position.x; repaint(); } void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); } void mouseDown(const juce::MouseEvent& e) override { from = feed.p.get("time"); x0 = e.position.x; par().beginChangeGesture(); } void mouseDrag(const juce::MouseEvent& e) override { hover = e.position.x; par().setValueNotifyingHost(par().convertTo0to1(juce::jlimit(-10.f, 10.f, from + (e.position.x - x0) * 350 / ((float) getWidth() - 52)))); } void mouseUp(const juce::MouseEvent&) override { par().endChangeGesture(); } void mouseDoubleClick(const juce::MouseEvent&) override { feed.p.put("time", 0); }
private:
    juce::RangedAudioParameter& par() { return *feed.p.apvts.getParameter("time"); } kit::Ui& ui; Feed& feed; float hover = -1, from = 0, x0 = 0;
};
class Dial : public kit::Tipped { public: Dial(kit::Ui& u, Feed& f) : ui(u), feed(f) { setTitle("Phase needle"); setTooltip("One needle for the chosen band, showing the real line-up from -1 to +1: up = they add up, down = they cancel. The dashed circle is the most this kick and bass can reach; a needle touching it at the top means nothing is left to gain. Phase rotation turns the needle. A short needle means the two drift against each other, so no single phase setting lines them up fully. The dashed needle shows where it was before the fixer."); } void paint(Graphics&) override; private: kit::Ui& ui; Feed& feed; };
class BandView : public kit::Tipped
{
public:
    BandView(kit::Ui& u, Feed& f) : ui(u), feed(f) { setTitle("By frequency"); setTooltip("One bar per third-octave: how well kick and bass line up there (up and green = good, down and pink = cancelling). Ring = before. Drag a bar up or down to turn the phase of just that band, double click a bar for its best setting. A dot under the label means that band is turned. Drag the dashed lines to choose the range where the phase rotation works and where the meters look."); }
    void paint(Graphics&) override; void mouseDown(const juce::MouseEvent&) override; void mouseDrag(const juce::MouseEvent&) override; void mouseUp(const juce::MouseEvent&) override; void mouseDoubleClick(const juce::MouseEvent&) override; void mouseMove(const juce::MouseEvent&) override;
private:
    static constexpr float L0 = 38, R0 = 6, T0 = 4, B0 = 26; float pw() const { return (float) getWidth() - L0 - R0; } float ph() const { return (float) getHeight() - T0 - B0; } float X(double f) const { return L0 + (float) (std::log2(f / 20) / std::log2(40.)) * pw(); } double F(float x) const { return 20 * std::pow(40., (double) (x - L0) / pw()); } float cy() const { return T0 + ph() / 2; } float Y(double v) const { return cy() - (float) v * (ph() / 2 - 4); } int bandOf(float x) const { const double f = F(x); for (int i = 0; i < pp::kBands; ++i) if (f >= mid(i) * .8909 && f < mid(i) * 1.1225) return i; return -1; } static double mid(int i) { return 25 * std::pow(2., i / 3.); } bool live(int i) const { return i >= 0 && (feed.set.full || (mid(i) >= feed.set.s.lo / 1.15 && mid(i) <= feed.set.s.hi * 1.15)); } int edgeAt(float x) const { if (feed.set.full) return 0; return std::abs(x - X(feed.set.s.lo)) < 9 ? 1 : std::abs(x - X(feed.set.s.hi)) < 9 ? 2 : 0; } juce::RangedAudioParameter& par(const String& id) { return *feed.p.apvts.getParameter(id); }
    kit::Ui& ui; Feed& feed; int edge = 0, bar = -1; String held;
};
