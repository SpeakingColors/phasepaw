// PhasePaw in real time: the core's maths, block by block. No JUCE, so the tests run without a host.
//  Mover:    applies polarity, phase rotation and time shift to the sound of this track. Fixed delay, no clicks when it changes.
//  Listener: follows kick and bass, finds the hits, and works out everything the window shows.
#pragma once
#include "../core/phasepaw_core.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace pp
{
using namespace phasepaw; using CD = cd; using Vec = std::vector<double>;
struct Set { Settings s; bool full = false, deep = false; Settings eff() const { auto q = s; if (full) { q.lo = 20; q.hi = 1e6; } return q; } };
inline bool same(const Set& a, const Set& b) { return a.full == b.full && a.deep == b.deep && a.s.on == b.s.on && a.s.pol == b.s.pol && a.s.rotDeg == b.s.rotDeg && a.s.timeMs == b.s.timeMs && a.s.bandDeg == b.s.bandDeg && a.s.lo == b.s.lo && a.s.hi == b.s.hi; }
inline int scaleOf(double sr) { return sr > 128000 ? 4 : sr > 64000 ? 2 : 1; }

/** FFT with its tables worked out beforehand. */
class Fft
{
public:
    explicit Fft(size_t size) : n(size), w(size / 2) { for (size_t i = 0; i < n / 2; ++i) w[i] = std::polar(1.0, -2 * kPi * double(i) / double(n)); }
    void run(CD* a, bool inv) const
    {
        for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
        for (size_t len = 2; len <= n; len <<= 1) { const size_t h = len / 2, st = n / len; for (size_t i = 0; i < n; i += len) for (size_t k = 0; k < h; ++k) { const CD t = w[k * st], x = a[i + k + h]; const double ti = inv ? -t.imag() : t.imag(); const CD y(x.real() * t.real() - x.imag() * ti, x.real() * ti + x.imag() * t.real()); a[i + k + h] = a[i + k] - y; a[i + k] += y; } }
        if (inv) for (size_t i = 0; i < n; ++i) a[i] /= double(n);
    }
    size_t n;
private:
    std::vector<CD> w;
};
/** One finished setting of the mover. pure: only a delay and maybe a flip, so the sound itself stays bit for bit the same. */
struct Move { bool pure = true; int delay = 0; float sign = 1; std::vector<std::vector<CD>> parts; };

class Mover
{
public:
    static int blockFor(double sr) { return 512 * scaleOf(sr); } static int halfFor(double sr, bool deep) { return (deep ? 16384 : 2048) * scaleOf(sr); }
    static int latencyFor(double sr, bool deep) { return halfFor(sr, deep) + int(std::ceil(.010 * sr)) + blockFor(sr); }
    /** Slow (some ms): call it away from the audio thread. */
    static std::shared_ptr<const Move> design(double sr, const Set& set)
    {
        const auto s = set.eff(); const int half = halfFor(sr, set.deep), B = blockFor(sr); auto m = std::make_shared<Move>(); bool turn = false; if (s.on) { turn = std::abs(wrapPi(s.rotDeg * kPi / 180)) > 1e-6; for (double b : s.bandDeg) turn = turn || std::abs(wrapPi(b * kPi / 180)) > 1e-6; } Fixer f(sr, half);
        if (! turn) { const int mx = f.maxShift; m->sign = s.on && s.pol < 0 ? -1.f : 1.f; m->delay = half + mx + (s.on ? std::clamp(int(std::lround(s.timeMs * sr / 1000)), -mx, mx) : 0); return m; }
        f.design(s); m->pure = false; Vec h(size_t(2 * half + 1 + f.shift), 0.); for (size_t i = 0; i < f.h.size(); ++i) h[i + size_t(f.shift)] = f.sign * f.h[i]; const Fft fft(size_t(2 * B)); for (size_t at = 0; at < h.size(); at += size_t(B)) { std::vector<CD> p(size_t(2 * B)); for (size_t i = 0; i < size_t(B) && at + i < h.size(); ++i) p[i] = h[at + i]; fft.run(p.data(), false); m->parts.push_back(std::move(p)); } return m;
    }
    void prepare(double rate, bool deepMode, std::shared_ptr<const Move> first)
    {
        sr = rate; deep = deepMode; B = blockFor(sr); fft = std::make_unique<Fft>(size_t(2 * B)); const int longest = 2 * halfFor(sr, deep) + 2 * int(std::ceil(.010 * sr)) + 1; P = longest / B + 1; spec.assign(size_t(P), std::vector<CD>(size_t(2 * B))); at = 0; fill = 0; in.assign(size_t(2 * B), {}); acc.assign(size_t(2 * B), {}); size_t r = 1; while (int(r) < longest + 2 * B) r <<= 1; hist[0].assign(r, 0.f); hist[1].assign(r, 0.f); pos = 0; for (auto& o : out) o.assign(size_t(B), 0.f); cur = std::move(first); next.reset(); A.assign(size_t(B), {}); C = A;
    }
    int latency() const { return latencyFor(sr, deep); }
    /** Hands over a new setting; the last one is given back so it can be thrown away elsewhere. */
    void set(std::shared_ptr<const Move> m) { next = std::move(m); }
    bool busy() const { return next != nullptr; }
    std::shared_ptr<const Move> old;
    void process(float* L, float* R, int n)
    {
        const size_t mask_ = hist[0].size() - 1; for (int i = 0; i < n; ++i) { const float l = std::isfinite(L[i]) ? L[i] : 0.f, r = std::isfinite(R[i]) ? R[i] : 0.f; L[i] = out[0][size_t(fill)]; R[i] = out[1][size_t(fill)]; hist[0][pos & mask_] = l; hist[1][pos & mask_] = r; ++pos; in[size_t(B + fill)] = CD(l, r); if (++fill == B) { block(); fill = 0; } }
    }
private:
    void block()
    {
        at = (at + P - 1) % P; auto& s = spec[size_t(at)]; std::copy(in.begin(), in.end(), s.begin()); fft->run(s.data(), false); std::copy(in.begin() + B, in.end(), in.begin()); auto give = [&](const std::vector<std::complex<float>>& a) { for (size_t i = 0; i < size_t(B); ++i) { out[0][i] = a[i].real(); out[1][i] = a[i].imag(); } };
        render(*cur, A); if (next) { render(*next, C); for (size_t i = 0; i < size_t(B); ++i) { const float t = (float(i) + .5f) / float(B), k = t * t * (3 - 2 * t); A[i] += (C[i] - A[i]) * k; } old = std::move(cur); cur = std::move(next); next.reset(); } give(A);
    }
    void render(const Move& m, std::vector<std::complex<float>>& o)
    {
        const size_t mask_ = hist[0].size() - 1; if (m.pure) { size_t q = pos - size_t(B) - size_t(m.delay); for (size_t i = 0; i < size_t(B); ++i, ++q) o[i] = { m.sign * hist[0][q & mask_], m.sign * hist[1][q & mask_] }; return; }
        std::fill(acc.begin(), acc.end(), CD()); for (size_t p = 0; p < m.parts.size() && int(p) < P; ++p) { const CD* x = spec[(size_t(at) + p) % size_t(P)].data(); const CD* h = m.parts[p].data(); for (size_t k = 0; k < acc.size(); ++k) acc[k] += CD(x[k].real() * h[k].real() - x[k].imag() * h[k].imag(), x[k].real() * h[k].imag() + x[k].imag() * h[k].real()); } fft->run(acc.data(), true); for (size_t i = 0; i < size_t(B); ++i) o[i] = { float(acc[size_t(B) + i].real()), float(acc[size_t(B) + i].imag()) };
    }
    double sr = 48000; bool deep = false; int B = 512, P = 1, at = 0, fill = 0; size_t pos = 0; std::unique_ptr<Fft> fft; std::vector<std::vector<CD>> spec; std::vector<CD> in, acc; std::vector<float> hist[2], out[2]; std::vector<std::complex<float>> A, C; std::shared_ptr<const Move> cur, next;
};

/** Everything the window shows. */
struct View
{
    static constexpr int T = 700, NR = 73, NT = 81; bool data = false, still = false, moving = false, unstable = false; double corr = 0, best = 0, gain = 0, gainBest = 0, vx = 0, vy = 0, v0x = 0, v0y = 0, noteHz = 0, bestRot = 0, bestTime = 0; std::array<double, kBands> bc {}, bc0 {}, reach {}, level {}; std::array<double, NR> rot {}; std::array<double, NT> time {}; std::array<float, T> a {}, b {}, b0 {}; bool trace = false; int hits = 0;      // a: the other track, b: this track after, b0: this track before
    double rotAt(double deg) const { const double x = std::fmod(deg + 720, 360) / 5; const int i = int(x); return rot[size_t(i)] + (rot[size_t(std::min(i + 1, NR - 1))] - rot[size_t(i)]) * (x - i); } double timeAt(double ms) const { const double x = std::clamp((ms + 10) * 4, 0., NT - 1.001); const int i = int(x); return time[size_t(i)] + (time[size_t(i + 1)] - time[size_t(i)]) * (x - i); }
};
/** still: the track that stays, moving: the track the plugin is on. feed() belongs to the audio thread, the rest to one worker; align() and bandAt() may come from anywhere. */
class Listener
{
public:
    std::atomic<bool> hitsOnMoving { false };      // when the plugin sits on the kick track
    void prepare(double rate) { std::lock_guard<std::mutex> g(m); sr = rate; const int k = scaleOf(sr); N = 16384 * k; hop = 4096 * k; an = std::make_unique<Analyzer>(sr, N, hop); an->kmax = std::min(N / 2 - 1, int(std::ceil(2000. * N / sr))); an->reset(); px.assign(size_t(an->kmax + 1), 0.); fft = std::make_unique<Fft>(size_t(N)); fftL = std::make_unique<Fft>(size_t(2 * N)); fftS = std::make_unique<Fft>(4096); size_t r = 1; while (double(r) < sr * 3) r <<= 1; fifo[0].assign(r, 0.f); fifo[1].assign(r, 0.f); wr = 0; rd = 0; mem[0].assign(r, 0.); mem[1].assign(r, 0.); seen = 0; frameAt = 0; hitAt.clear(); segs.clear(); vecs.clear(); env = slow = top = 0; since = 1e9; lastA = lastB = -1e18; dirty = true; bufX.assign(size_t(N), {}); }
    void feed(const float* still, const float* moving, int n) { const size_t k = fifo[0].size() - 1; auto w = wr.load(std::memory_order_relaxed); for (int i = 0; i < n; ++i, ++w) { fifo[0][w & k] = still[i]; fifo[1][w & k] = moving[i]; } wr.store(w, std::memory_order_release); }
    void forget() { std::lock_guard<std::mutex> g(m); an->reset(); std::fill(px.begin(), px.end(), 0.); segs.clear(); vecs.clear(); hitAt.clear(); dirty = true; }
    /** Reads what came in. True when there is something new to show. */
    bool work()
    {
        std::lock_guard<std::mutex> g(m); const size_t k = mem[0].size() - 1; auto w = wr.load(std::memory_order_acquire), r = rd; if (w - r > k) r = w - k; bool news = false; for (; r < w; ++r)
        {
            const double a = std::isfinite(fifo[0][r & k]) ? fifo[0][r & k] : 0., b = std::isfinite(fifo[1][r & k]) ? fifo[1][r & k] : 0.; mem[0][seen & k] = a; mem[1][seen & k] = b; ++seen; onset(hitsOnMoving.load(std::memory_order_relaxed) ? b : a); if (std::abs(a) > 1e-4) lastA = double(seen); if (std::abs(b) > 1e-4) lastB = double(seen);
            if (seen >= size_t(N) && seen - frameAt >= size_t(hop)) { frameAt = seen; if (frame()) news = true; } if (! hitAt.empty() && seen >= hitAt.front() + size_t(.62 * sr)) { hit(hitAt.front()); hitAt.erase(hitAt.begin()); news = true; }
        } rd = r; if (news) dirty = true; return news;
    }
    bool take() { std::lock_guard<std::mutex> g(m); const bool d = dirty; dirty = false; return d; }
    /** The whole picture for these settings. */
    View look(const Set& set)
    {
        std::lock_guard<std::mutex> g(m); View v; const auto s = set.eff(); v.still = double(seen) - lastA < sr * 2; v.moving = double(seen) - lastB < sr * 2; v.hits = int(vecs.size()); double wt = 0, wp = 0; for (int k = 1; k <= an->kmax; ++k) { const double q = mask(an->freq(k), s); wt += q * an->W[size_t(k)]; wp += q * px[size_t(k)]; } v.data = an->frames > 1 && wt > 1e-9; trace(v, s); if (! v.data) return v; auto off = s; off.on = false;
        v.corr = an->lineup(s); const CD a = vec(s), b = vec(off); v.vx = a.imag() / wt; v.vy = a.real() / wt; v.v0x = b.imag() / wt; v.v0y = b.real() / wt; reach(v, s, set.deep, wt); v.best = std::max({ v.best, std::abs(v.corr), 1e-6 }); auto dB = [&](double c) { return 10 * std::log10(std::max(1e-4, 1 + 2 * c * wt / std::max(1e-12, wp))); }; v.gain = dB(v.corr); v.gainBest = dB(v.best);
        for (int i = 0; i < View::NR; ++i) { auto q = s; q.on = true; q.rotDeg = i * 5; v.rot[size_t(i)] = an->lineup(q); } for (int i = 0; i < View::NT; ++i) { auto q = s; q.on = true; q.timeMs = -10 + i * .25; v.time[size_t(i)] = an->lineup(q); }
        { int bi = 0; for (int i = 0; i < View::NR; ++i) if (v.rot[size_t(i)] > v.rot[size_t(bi)]) bi = i; double bc = -9; for (int d = -5; d <= 5; ++d) { auto q = s; q.on = true; q.rotDeg = std::fmod(bi * 5 + d + 360., 360.); const double c = an->lineup(q); if (c > bc) { bc = c; v.bestRot = q.rotDeg; } } bi = 0; for (int i = 0; i < View::NT; ++i) if (v.time[size_t(i)] > v.time[size_t(bi)]) bi = i; bc = -9; for (int d = -5; d <= 5; ++d) { auto q = s; q.on = true; q.timeMs = std::clamp(-10 + bi * .25 + d * .05, -10., 10.); const double c = an->lineup(q); if (c > bc) { bc = c; v.bestTime = q.timeMs; } } }
        double top_ = -1e9; for (int i = 0; i < kBands; ++i) { const auto j = size_t(i); double w = 0; const CD c = band(i, s, w), c0 = band(i, off, w); v.bc[j] = w > 0 ? c.real() / w : 0; v.bc0[j] = w > 0 ? c0.real() / w : 0; v.reach[j] = w > 0 ? std::abs(c) / w : 0; v.level[j] = 10 * std::log10(std::max(1e-12, w)); top_ = std::max(top_, v.level[j]); } for (auto& l : v.level) l -= top_;
        v.noteHz = note(s); v.unstable = shaky(); return v;
    }
    /** The best setting in one click. */
    Set align(Set set) const
    {
        std::lock_guard<std::mutex> g(m); auto s = set.eff(); auto a = an->autoAlign(s, set.deep); a.timeMs = std::round(a.timeMs * 20) / 20; if (! set.deep) { const double c = an->lineup(a); auto t = a; t.rotDeg = 0; t.timeMs = 0; for (const auto& [p, r, d] : { std::tuple<int, double, double> { 1, 0, 0 }, { -1, 0, 0 }, { a.pol, a.rotDeg, 0 }, { a.pol, 0, a.timeMs } }) { t.pol = p; t.rotDeg = r; t.timeMs = d; if (an->lineup(t) >= c - .01) { a = t; break; } } } a.lo = set.s.lo; a.hi = set.s.hi; set.s = a; return set;
    }
    /** Line-up of one band when it is turned by deg. */
    double bandAt(const Set& set, int i, double deg) const { std::lock_guard<std::mutex> g(m); auto s = set.eff(); s.on = true; s.bandDeg[size_t(i)] = deg; double w = 0; const CD c = band(i, s, w); return w > 0 ? c.real() / w : 0; }
private:
    void onset(double a)
    {
        const double x = std::abs(a); peak = std::max(peak, x); if (++cnt < 48 * scaleOf(sr)) return; const double dt = cnt / sr; cnt = 0; since += dt; env = peak; peak = 0; top = std::max(env, top * std::exp(-dt / 3)); if (env > .28 * top && env > 2 * slow && env > 1e-3 && since > .14) { hitAt.push_back(seen - size_t(48 * scaleOf(sr))); since = 0; } slow = std::max(env, slow * std::exp(-dt / .05));
    }
    bool frame()
    {
        const size_t k = mem[0].size() - 1, n = size_t(N); double ea = 0, eb = 0; for (size_t i = 0; i < n; ++i) { const size_t q = (seen - n + i) & k; bufX[i] = CD(mem[0][q], mem[1][q]) * an->win[i]; ea += mem[0][q] * mem[0][q]; eb += mem[1][q] * mem[1][q]; } if (ea < 1e-7 * double(n) || eb < 1e-7 * double(n)) return false; fft->run(bufX.data(), false); const double keep = std::exp(-double(hop) / sr / 4);
        for (int i = 1; i <= an->kmax; ++i) { const auto j = size_t(i); const CD p = bufX[j], q = std::conj(bufX[n - j]), X = (p + q) * .5, B = (p - q) * CD(0, -.5); an->C[j] = an->C[j] * keep + X * std::conj(B); an->W[j] = an->W[j] * keep + std::abs(X) * std::abs(B); px[j] = px[j] * keep + std::norm(X) + std::norm(B); } ++an->frames; return true;
    }
    static constexpr double kPre = .1; struct Seg { std::vector<CD> X, B; };
    void hit(size_t t0)
    {
        const size_t k = mem[0].size() - 1, n = size_t(2 * N), pre = size_t(kPre * sr); if (t0 < pre) return; std::vector<CD> z(n); const size_t len = size_t(.66 * sr), ed = size_t(.05 * sr); double eb = 0; for (size_t i = 0; i < len; ++i) { const size_t q = (t0 - pre + i) & k; if (t0 - pre + i >= seen) break; const double w = i < ed ? .5 - .5 * std::cos(kPi * double(i) / double(ed)) : i > len - ed ? .5 - .5 * std::cos(kPi * double(len - i) / double(ed)) : 1; z[i] = CD(mem[0][q], mem[1][q]) * w; eb += mem[1][q] * mem[1][q]; } fftL->run(z.data(), false);
        Seg s; const int top_ = std::min(2047, int(2000. * double(n) / sr)); s.X.assign(2048, {}); s.B = s.X; CD c; double w = 0; for (int i = 1; i <= top_; ++i) { const auto j = size_t(i); const CD p = z[j], q = std::conj(z[n - j]); s.X[j] = (p + q) * .5; s.B[j] = (p - q) * CD(0, -.5); const double f = i * sr / double(n); if (f > 25 && f < 250) { c += s.X[j] * std::conj(s.B[j]); w += std::abs(s.X[j]) * std::abs(s.B[j]); } } segs.assign(1, std::move(s)); if (eb > 1e-7 * double(len) && w > 0 && std::abs(c) > .05 * w) { vecs.push_back(c / std::abs(c)); if (vecs.size() > 16) vecs.erase(vecs.begin()); }
    }
    /** The start phase changes from hit to hit, and no bar pattern explains it. */
    bool shaky() const { if (vecs.size() < 12) return false; for (size_t lag : { 1u, 2u, 3u, 4u, 8u }) { double s = 0; int n = 0; for (size_t i = lag; i < vecs.size(); ++i, ++n) s += (vecs[i] * std::conj(vecs[i - lag])).real(); if (n && s / n > .75) return false; } return true; }
    CD vec(const Settings& s) const { CD c; for (int k = 1; k <= an->kmax; ++k) { const double f = an->freq(k), q = mask(f, s); if (q > 1e-3) c += q * an->C[size_t(k)] * std::conj(gain(f, s)); } return c; }
    CD band(int i, const Settings& s, double& w) const { const double lo = 25 * std::pow(2., i / 3. - 1. / 6), hi = 25 * std::pow(2., i / 3. + 1. / 6); const int a = std::max(1, int(std::ceil(lo * N / sr))), b = std::min(an->kmax, std::max(a, int(std::floor(hi * N / sr)))); CD c; w = 0; for (int k = a; k <= b; ++k) { c += an->C[size_t(k)] * std::conj(gain(an->freq(k), s)); w += an->W[size_t(k)]; } return c; }
    void reach(View& v, const Settings& s, bool deep, double wt) const { double bg = 0, bb = 0; std::array<CD, kBands> sb; for (int t = -40; t <= 40; ++t) { const double d = t * .25; CD c; sb.fill({}); const CD st = std::polar(1., 2 * kPi * sr / N * d / 1000); CD r(1, 0); for (int k = 1; k <= an->kmax; ++k) { r *= st; const double f = an->freq(k), q = mask(f, s); if (q < 1e-3) continue; const CD e = q * an->C[size_t(k)] * r; c += e; sb[size_t(bandIndex(f))] += e; } bg = std::max(bg, std::abs(c)); double z = 0; for (auto& x : sb) z += std::abs(x); bb = std::max(bb, z); } v.best = (deep ? bb : bg) / wt; }
    double note(const Settings& s) const { double best = 0; int at = 0; auto mg = [&](int k) { double e = 0; if (! segs.empty()) { const int j = int(std::lround(an->freq(k) * 2 * N / sr)); if (j < 2048) e = std::abs(segs[0].B[size_t(j)]); } return e; }; for (int k = 2; k < an->kmax; ++k) if (mask(an->freq(k), s) > .5 && mg(k) > best) { best = mg(k); at = k; } if (! at) return 0; const double a = mg(at - 1), b = mg(at), c = mg(at + 1), d = a - 2 * b + c; return (at + (d != 0 ? std::clamp(.5 * (a - c) / d, -.5, .5) : 0)) * sr / N; }
    void trace(View& v, const Settings& s) const
    {
        if (segs.empty()) return; const auto& q = segs[0]; const double df = sr / (2. * N), fs = df * 4096; std::vector<CD> z(4096), y(4096); const double sc = 4096. / (2. * N); auto put = [&](std::vector<CD>& o, size_t k, CD a, CD b) { o[k] = a + CD(0, 1) * b; o[4096 - k] = std::conj(a) + CD(0, 1) * std::conj(b); };
        for (size_t k = 1; k < 2048; ++k) { const double f = double(k) * df, w = mask(f, s) * (f < 1900 ? 1. : 0.) * sc; put(z, k, q.X[k] * w, q.B[k] * w * gain(f, s)); put(y, k, q.B[k] * w, CD()); } fftS->run(z.data(), true); fftS->run(y.data(), true);
        for (int i = 0; i < View::T; ++i) { const double t = (kPre + .35 * i / (View::T - 1)) * fs; const auto j = size_t(t); const double r = t - double(j); const CD a = z[j] * (1 - r) + z[j + 1] * r, b = y[j] * (1 - r) + y[j + 1] * r; v.a[size_t(i)] = float(a.real()); v.b[size_t(i)] = float(a.imag()); v.b0[size_t(i)] = float(b.real()); } v.trace = true;
    }
    mutable std::mutex m; double sr = 48000; int N = 16384, hop = 4096, cnt = 0; std::unique_ptr<Analyzer> an; std::unique_ptr<Fft> fft, fftL, fftS; std::vector<double> px; std::vector<float> fifo[2]; std::atomic<size_t> wr { 0 }; size_t rd = 0, seen = 0, frameAt = 0; std::vector<double> mem[2]; std::vector<size_t> hitAt; std::vector<Seg> segs; std::vector<CD> vecs, bufX; double env = 0, slow = 0, top = 0, peak = 0, since = 1e9, lastA = -1e18, lastB = -1e18; bool dirty = true;
};
}
