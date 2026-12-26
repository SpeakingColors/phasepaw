#include "Processor.h"
#include "Editor.h"
using juce::String;
static String bid(int i) { return "b" + String(i + 1); }
static const char* const kBandNames[] { "25", "31", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630" };
juce::AudioProcessorValueTreeState::ParameterLayout PhaseProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l; using C = juce::AudioParameterChoice; using B = juce::AudioParameterBool; using R = juce::NormalisableRange<float>; auto id = [](const String& s) { return juce::ParameterID { s, 1 }; };
    auto f = [&](const String& i, const String& n, R r, float d, std::function<String(float, int)> show) { l.add(std::make_unique<juce::AudioParameterFloat>(id(i), n, r, d, juce::AudioParameterFloatAttributes().withStringFromValueFunction(std::move(show)))); }; auto deg = [](float v, int) { return String(juce::roundToInt(v)) + " deg"; }; auto hz = [](float v, int) { return String(juce::roundToInt(v)) + " Hz"; };
    l.add(std::make_unique<B>(id("on"), "Fixer on", true)); l.add(std::make_unique<B>(id("flip"), "Flip polarity", false)); f("rot", "Phase rotation", R(0, 360, 1), 0, deg); f("time", "Time shift", R(-10, 10, .05f), 0, [](float v, int) { return (v >= 0 ? "+" : "") + String(v, 2) + " ms"; }); f("lo", "Band low", R(20, 120, 1), 20, hz); f("hi", "Band high", R(60, 500, 1), 200, hz); l.add(std::make_unique<B>(id("full"), "Full band", false));
    l.add(std::make_unique<B>(id("deep"), "Per band fix", false, juce::AudioParameterBoolAttributes().withAutomatable(false))); l.add(std::make_unique<C>(id("track"), "This track", juce::StringArray { "Bass", "Kick" }, 0, juce::AudioParameterChoiceAttributes().withAutomatable(false))); l.add(std::make_unique<B>(id("mono"), "Listen mono", false)); l.add(std::make_unique<B>(id("low"), "Listen low end", false)); for (int i = 0; i < pp::kBands; ++i) f(bid(i), String("Turn ") + kBandNames[i] + " Hz", R(0, 360, 1), 0, deg); return l;
}
const juce::StringArray& PhaseProcessor::keys() { static const juce::StringArray k = [] { juce::StringArray s { "flip", "rot", "time", "lo", "hi", "full" }; for (int i = 0; i < pp::kBands; ++i) s.add(bid(i)); return s; }(); return k; }
static std::vector<kit::Presets::P> factory() { auto p = [](const char* n, float flip, float hi, float full) { kit::Presets::P x; x.name = n; x.v = { { "flip", flip }, { "rot", 0.f }, { "time", 0.f }, { "lo", 20.f }, { "hi", hi }, { "full", full } }; for (int i = 0; i < pp::kBands; ++i) x.v[bid(i)] = 0; return x; }; return { p("Init (no change)", 0, 200, 0), p("Flip polarity", 1, 200, 0), p("Sub tight 20 to 150", 0, 150, 0), p("Low mids 20 to 300", 0, 300, 0), p("Full band", 0, 200, 1) }; }
PhaseProcessor::PhaseProcessor() : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true).withInput("Kick", juce::AudioChannelSet::stereo(), true)), Thread("PhasePaw"), apvts(*this, nullptr, "PhasePaw", layout()), presets(apvts, "PhasePaw", keys(), factory())
{
    for (auto* q : getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(q)) raw[r->paramID] = apvts.getRawParameterValue(r->paramID); rFull = raw["full"]; rLo = raw["lo"]; rHi = raw["hi"]; rLow = raw["low"]; rMono = raw["mono"]; setLatencySamples(pp::Mover::latencyFor(48000, false));
}
PhaseProcessor::~PhaseProcessor() { stopThread(4000); cancelPendingUpdate(); }
bool PhaseProcessor::isBusesLayoutSupported(const BusesLayout& l) const { const auto o = l.getMainOutputChannelSet(), m = juce::AudioChannelSet::mono(), s = juce::AudioChannelSet::stereo(); if ((o != s && o != m) || l.getMainInputChannelSet() != o) return false; if (l.inputBuses.size() < 2) return true; const auto k = l.getChannelSet(true, 1); return k.isDisabled() || k == m || k == s; }
pp::Set PhaseProcessor::settings() const { pp::Set q; q.s.on = get("on") > .5f; q.s.pol = get("flip") > .5f ? -1 : 1; q.s.rotDeg = std::fmod(get("rot"), 360.f); q.s.timeMs = get("time"); q.s.lo = get("lo"); q.s.hi = juce::jmax(get("hi"), std::ceil(get("lo") * 1.2f)); q.full = get("full") > .5f; q.deep = get("deep") > .5f; static const auto n = [] { std::array<String, pp::kBands> a; for (int i = 0; i < pp::kBands; ++i) a[(size_t) i] = bid(i); return a; }(); for (size_t i = 0; i < n.size(); ++i) q.s.bandDeg[i] = std::fmod(get(n[i]), 360.f); return q; }
void PhaseProcessor::put(const String& id, float v) { auto* q = apvts.getParameter(id); const float to = q->convertTo0to1(v); if (q->getValue() == to) return; q->beginChangeGesture(); q->setValueNotifyingHost(to); q->endChangeGesture(); }
void PhaseProcessor::apply(const pp::Set& q) { put("on", q.s.on); put("flip", q.s.pol < 0); put("rot", (float) q.s.rotDeg); put("time", (float) q.s.timeMs); for (int i = 0; i < pp::kBands; ++i) put(bid(i), (float) q.s.bandDeg[(size_t) i]); }
bool PhaseProcessor::autoAlign() { int n; if (! view(n).data) return false; apply(ears.align(settings())); autoSet = settings(); haveAuto = true; return true; }
bool PhaseProcessor::aligned() const { return haveAuto && pp::same(autoSet, settings()); }
pp::View PhaseProcessor::view(int& version) const { const juce::ScopedLock l(viewLock); version = shownVersion; return shown; }
void PhaseProcessor::build()
{
    const auto q = settings(); auto m = std::make_unique<pp::Mover>(); m->prepare(rate.load(), q.deep, pp::Mover::design(rate.load(), q)); const int lat = m->latency(); std::vector<float> w((size_t) lat, 0.f); std::array<std::vector<float>, 2> d { w, w }; { const juce::SpinLock::ScopedLockType l(lock); std::swap(mover, m); std::swap(wait, w); waitAt = 0; std::swap(dry, d); dryAt = 0; sent = q; deepNow = q.deep; } setLatencySamples(lat);
}
void PhaseProcessor::prepareToPlay(double sr, int block)
{
    stopThread(4000); rate = sr > 0 ? sr : 48000; const auto n = (size_t) juce::jmax(512, block); keyMono.assign(n, 0); mainMono = spare = spareDry0 = spareDry1 = keyMono; trackNow = onKick(); ears.hitsOnMoving = trackNow; ears.prepare(rate); juce::dsp::ProcessSpec sp { rate, (juce::uint32) n, 2 }; for (auto* f : { &lowF, &highF }) { f->prepare(sp); f->reset(); } lowF.setType(juce::dsp::LinkwitzRileyFilterType::lowpass); highF.setType(juce::dsp::LinkwitzRileyFilterType::highpass); loNow = hiNow = 0; build(); startThread(Priority::low);
}
void PhaseProcessor::handleAsyncUpdate() { if (! mover || (get("deep") > .5f) == deepNow) return; stopThread(4000); build(); startThread(Priority::low); }
void PhaseProcessor::send(const pp::Set& q) { auto m = pp::Mover::design(rate.load(), q); std::shared_ptr<const pp::Move> old; const juce::SpinLock::ScopedLockType l(lock); if (! mover || q.deep != deepNow || mover->busy()) return; old = std::move(mover->old); mover->set(std::move(m)); sent = q; }
void PhaseProcessor::run()
{
    double lastLook = 0; pp::Set looked; bool first = true; while (! threadShouldExit())
    {
        const auto q = settings(); if (q.deep != deepNow) triggerAsyncUpdate(); else if (! pp::same(q, sent)) send(q); if (onKick() != trackNow) { trackNow = onKick(); ears.hitsOnMoving = trackNow; ears.forget(); } ears.work(); const double now = juce::Time::getMillisecondCounterHiRes();
        if (watched.load() && now - lastLook > 60 && (ears.take() || first || ! pp::same(q, looked) || now - lastLook > 700)) { auto v = ears.look(q); looked = q; first = false; lastLook = juce::Time::getMillisecondCounterHiRes(); const juce::ScopedLock l(viewLock); shown = v; ++shownVersion; }
        Thread::wait(watched.load() || ! pp::same(settings(), sent) ? 12 : 40);
    }
}
void PhaseProcessor::finishWork() { ears.work(); auto v = ears.look(settings()); const juce::ScopedLock l(viewLock); shown = v; ++shownVersion; }
void PhaseProcessor::run(juce::AudioBuffer<float>& b, bool byp)
{
    juce::ScopedNoDenormals nd; const int n = b.getNumSamples(); if (! n || ! getMainBusNumOutputChannels()) return; auto main = getBusBuffer(b, false, 0); if (isNonRealtime()) { const auto q = settings(); if (q.deep == deepNow && ! pp::same(q, sent)) send(q); } const juce::SpinLock::ScopedTryLockType l(lock); if (! l.isLocked() || ! mover) { main.clear(); return; }
    const auto* kb = getBusCount(true) > 1 ? getBus(true, 1) : nullptr; const int kc = kb && kb->isEnabled() ? kb->getNumberOfChannels() : 0; float* L = main.getWritePointer(0); float* R0 = main.getNumChannels() > 1 ? main.getWritePointer(1) : nullptr; const float* k0 = nullptr; const float* k1 = nullptr; if (kc) { auto kbuf = getBusBuffer(b, true, 1); k0 = kbuf.getReadPointer(0); k1 = kbuf.getReadPointer(kc > 1 ? 1 : 0); }
    const float lo = rFull->load() > .5f ? 5.f : rLo->load(), hi = rFull->load() > .5f ? 18000.f : juce::jmax(rHi->load(), lo * 1.2f); if (lo != loNow) { highF.setCutoffFrequency(juce::jmax(5.f, lo > 20.5f ? lo : 5.f)); loNow = lo; } if (hi != hiNow) { lowF.setCutoffFrequency(juce::jmin(hi, (float) rate.load() * .45f)); hiNow = hi; } const float lowTo = rLow->load() > .5f && ! byp ? 1.f : 0.f, monTo = rMono->load() > .5f && ! byp ? 1.f : 0.f, bypTo = byp ? 1.f : 0.f, st = 1.f / (float) (rate.load() * .015); const int step = (int) keyMono.size(); float pk = 0; const bool cutLow = lo > 20.5f; auto high = [&](int c, float v) { const float h = highF.processSample(c, v); return cutLow ? h : v; };
    for (int i = 0; i < n; i += step)
    {
        const int m = juce::jmin(step, n - i); float* x = L + i; float* y = R0 ? R0 + i : spare.data(); if (! R0) std::copy(x, x + m, y); for (int q = 0; q < m; ++q) { keyMono[(size_t) q] = kc ? (k0[i + q] + k1[i + q]) * .5f : 0.f; mainMono[(size_t) q] = (x[q] + y[q]) * .5f; pk = juce::jmax(pk, std::abs(keyMono[(size_t) q])); }
        ears.feed(keyMono.data(), mainMono.data(), m); std::array<float, 2> in; const size_t len = wait.size(); size_t da = dryAt; for (int q = 0; q < m; ++q) { in = { x[q], y[q] }; for (size_t c = 0; c < 2; ++c) { const float o = dry[c][da]; dry[c][da] = in[c]; (c ? spareDry1 : spareDry0)[(size_t) q] = o; } if (++da == len) da = 0; } dryAt = da; mover->process(x, y, m);
        for (int q = 0; q < m; ++q)
        {
            const float k = wait[waitAt]; wait[waitAt] = keyMono[(size_t) q]; if (++waitAt == len) waitAt = 0; auto go = [st](float& v, float to) { v = v < to ? juce::jmin(to, v + st) : juce::jmax(to, v - st); }; go(lowMix, lowTo); go(monMix, monTo); go(bypMix, bypTo); float a = x[q], c = y[q]; if (bypMix > 0) { a += (spareDry0[(size_t) q] - a) * bypMix; c += (spareDry1[(size_t) q] - c) * bypMix; }
            const float la = high(0, lowF.processSample(0, a + k)), lc = high(1, lowF.processSample(1, c + k)); const float w = juce::jmax(lowMix, monMix); if (w > 0) { float p = a + k, r = c + k; p += (la - p) * lowMix; r += (lc - r) * lowMix; const float mo = (p + r) * .5f; p += (mo - p) * monMix; r += (mo - r) * monMix; a += (p - a) * w; c += (r - c) * w; } x[q] = a; y[q] = c;
        }
    }
    if (pk > keyPeak.load()) keyPeak = pk;
}
void PhaseProcessor::getStateInformation(juce::MemoryBlock& m) { if (auto x = apvts.copyState().createXml()) copyXmlToBinary(*x, m); }
void PhaseProcessor::setStateInformation(const void* d, int n) { if (auto x = getXmlFromBinary(d, n)) if (x->hasTagName(apvts.state.getType())) apvts.replaceState(juce::ValueTree::fromXml(*x)); }
juce::AudioProcessorEditor* PhaseProcessor::createEditor() { return new PhaseEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaseProcessor(); }
