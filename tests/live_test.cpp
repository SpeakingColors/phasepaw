#include "../src/Live.h"
#include "demos.h"
#include <chrono>
#include <cstdio>
static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); if (! ok_) ++fails; std::printf("%s ", ok_ ? "ok:  " : "FAIL:"); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
using F = std::vector<float>;
static F fl(const Vec& v) { return F(v.begin(), v.end()); }
int main()
{
    Vec kick, bass; makeDemo("sub", 40, kick, bass); const F k = fl(kick), b = fl(bass);
    for (bool deep : { false, true }) for (int mode : { 0, 1, 2, 3 })
    {
        pp::Set s; s.deep = deep; s.s.on = mode > 0; if (mode == 1) { s.s.pol = -1; s.s.timeMs = -3.2; } if (mode >= 2) { s.s.rotDeg = 47; s.s.timeMs = 2.5; } if (mode == 3) s.s.bandDeg[4] = 60; pp::Mover m; m.prepare(SR, deep, pp::Mover::design(SR, s)); F l = b, r(b.size()); for (size_t i = 0; i < r.size(); ++i) r[i] = -.5f * b[i]; const size_t n = 200000; const auto t = std::chrono::steady_clock::now(); for (size_t i = 0; i < n; i += 333) m.process(&l[i], &r[i], 333); const double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / (double(n) / SR) * 100;
        Fixer f(SR, pp::Mover::halfFor(SR, deep)); f.design(s.s); const auto want = f.run(Vec(bass.begin(), bass.begin() + 200000)); double e = 0; const int B = pp::Mover::blockFor(SR); for (size_t i = size_t(m.latency()); i < n; ++i) { e = std::max(e, std::abs(l[i] - want[i - size_t(B)])); e = std::max(e, std::abs(r[i] + .5 * want[i - size_t(B)])); } CHECK(e < 1e-5, "%s, setting %d: same as the tested core (%.0e), CPU %.2f %%", deep ? "per band" : "simple  ", mode, e, cpu);
        if (mode < 2) { bool exact = true; const size_t d = size_t(m.latency()) + (mode ? size_t(std::lround(-3.2 * SR / 1000)) : 0); for (size_t i = d; i < n; ++i) exact = exact && l[i] == (mode ? -b[i - d] : b[i - d]); CHECK(exact, "   bit for bit the same bass, only moved"); }
    }
    { pp::Mover m; pp::Set s; m.prepare(SR, false, pp::Mover::design(SR, s)); F l(96000), r; for (size_t i = 0; i < l.size(); ++i) l[i] = .5f * float(std::sin(2 * kPi * 50 * double(i) / SR)); r = l; for (size_t i = 0; i < l.size(); i += 256) { if (i % 9600 < 256 && ! m.busy()) { s.s.rotDeg = double((i / 9600 * 37) % 360); s.s.timeMs = double(i / 9600 % 7) - 3; s.s.pol = i / 9600 % 2 ? -1 : 1; m.set(pp::Mover::design(SR, s)); } m.process(&l[i], &r[i], int(std::min<size_t>(256, l.size() - i))); } double j = 0; for (size_t i = 6000; i < l.size(); ++i) j = std::max(j, double(std::abs(l[i] - 2 * l[i - 1] + l[i - 2]))); CHECK(j < 1e-3, "changing every 0.2 s: no clicks (largest bend %.1e, the tone itself 2.1e-05)", j); }
    for (double sr : { 48000., 96000. }) for (const char* name : { "sub", "oct80", "off", "rolloct", "offmel", "house" })
    {
        makeDemo(name, 32, kick, bass); F a = fl(kick), c = fl(bass); if (sr > 50000) { auto up = [](const F& x) { F o(x.size() * 2); for (size_t i = 0; i + 1 < x.size(); ++i) { o[2 * i] = x[i]; o[2 * i + 1] = .5f * (x[i] + x[i + 1]); } return o; }; a = up(a); c = up(c); }
        pp::Listener L; L.prepare(sr); for (size_t i = 0; i + 512 < a.size(); i += 512) { L.feed(&a[i], &c[i], 512); if (i % 2048 == 0) L.work(); } L.work(); pp::Set s; const auto t = std::chrono::steady_clock::now(); const auto v = L.look(s); const double ms = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() * 1000; const auto fix = L.align(s); const auto w = L.look(fix);
        CHECK(v.data && v.trace && v.hits >= 12 && w.corr > v.corr + .2 && w.corr > .8 * w.best && w.gain > v.gain + 1 && ! v.unstable, "%-8s %.0f kHz: line-up %+.2f to %+.2f (most %+.2f), low end %+.1f to %+.1f dB, %d hits, note %.1f Hz, flip %d turn %.0f shift %.2f, picture %.1f ms", name, sr / 1000, v.corr, w.corr, w.best, v.gain, w.gain, v.hits, v.noteHz, fix.s.pol, fix.s.rotDeg, fix.s.timeMs, ms);
        // the real sound after the fix, measured again
        pp::Mover m; m.prepare(sr, false, pp::Mover::design(sr, fix)); F l = c, r = c; m.process(l.data(), r.data(), int(l.size())); const size_t d = size_t(m.latency()); F a2(a.size()); for (size_t i = d; i < a.size(); ++i) a2[i] = a[i - d]; pp::Listener M; M.prepare(sr); for (size_t i = 0; i + 512 < a.size(); i += 512) { M.feed(&a2[i], &l[i], 512); if (i % 2048 == 0) M.work(); } M.work(); const auto q = M.look({}); CHECK(std::abs(q.corr - w.corr) < .05, "   measured on the processed sound: %+.2f", q.corr);
    }
    { makeDemo("sub", 40, kick, bass); const size_t beat = size_t(std::lround(TB * SR)); Vec free(bass.size()); unsigned z = 7; for (size_t q = 0; q < 40; ++q) { z = z * 1664525u + 1013904223u; const auto nt = genNotes(43.65, double(z % 360), pattern("sub")[0], int(beat)); for (size_t i = 0; i < beat; ++i) free[q * beat + i] = .3 * nt[i]; } const F a = fl(kick), c = fl(free); pp::Listener L; L.prepare(SR); for (size_t i = 0; i + 512 < a.size(); i += 512) { L.feed(&a[i], &c[i], 512); L.work(); } CHECK(L.look({}).unstable, "a bass without retrigger is found"); }
    { pp::Listener L; L.prepare(SR); F a(48000), c(48000, NAN); L.feed(a.data(), c.data(), 48000); L.work(); const auto v = L.look({}); CHECK(! v.data && std::isfinite(v.corr), "silence and bad input: no data, no crash"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails != 0;
}
