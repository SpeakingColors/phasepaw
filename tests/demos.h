// Synthetic kicks and basslines for the tests, taken from prototype.cpp.
#pragma once
#include "../core/phasepaw_core.h"
#include <string>
using namespace phasepaw;
using Vec = std::vector<double>;

static const double SR = 48000.0;
static const double TB = 8192.0 / 22050.0; // one beat, about 161.5 BPM (same as the mockup)

static Vec genKick(double f1, bool shortKick, int n) {
    Vec k(static_cast<size_t>(n)); double ph = 0, mx = 0, prev = 0; unsigned seed = 12345;
    for (int i = 0; i < n; ++i) {
        const double t = i / SR;
        const double f = f1 + 3.35 * f1 * std::exp(-t / 0.024) + 1100 * std::exp(-t / 0.004);
        ph += 2 * kPi * f / SR;
        const double env = (shortKick ? std::exp(-t / 0.055) : (0.5 + 0.5 * std::exp(-t / 0.09)) * std::exp(-t / 0.3)) * std::min(1.0, t / 0.0008);
        const double tail = std::min(1.0, (TB - t) / 0.02);
        double v = std::tanh(2.4 * std::sin(ph) * env) / std::tanh(2.4);
        seed = (seed * 1103515245u + 12345u) & 0x7fffffffu;
        const double nz = seed / double(0x3fffffff) - 1, hp = nz - prev; prev = nz;
        v += 0.22 * hp * std::exp(-t / 0.004) + 0.10 * std::sin(2 * kPi * 3200 * t) * std::exp(-t / 0.0025);
        v *= std::max(0.0, tail);
        k[size_t(i)] = v; mx = std::max(mx, std::abs(v));
    }
    for (auto& v : k) v *= 0.9 / mx;
    return k;
}
struct Note { double start, len, semi, rel; };
static double noteEnv(double t, double len, double att, double rel) {
    if (t < 0 || t > len + rel) return 0;
    return std::min(1.0, t / att) * (t < len ? 1.0 : std::max(0.0, 1 - (t - len) / rel));
}
static Vec genNotes(double f0, double phDeg, const std::vector<Note>& notes, int n) {
    Vec b(size_t(n), 0.0); const double phi = phDeg * kPi / 180;
    for (const auto& nt : notes) {
        const double f = f0 * std::pow(2.0, nt.semi / 12.0);
        const int nh = std::min(110, int(4800 / f));
        std::vector<double> amps;
        for (int h = 1; h <= nh; ++h) amps.push_back((h == 1 ? 1.7 : 1 / std::pow(h, 0.92)) / (1 + std::pow(h * f / 2600, 2)));
        const int n0 = std::max(0, int(nt.start * SR)), n1 = std::min(n, int(std::ceil((nt.start + nt.len + nt.rel) * SR)));
        for (int i = n0; i < n1; ++i) {
            const double lt = i / SR - nt.start; if (lt < 0) continue;
            const double e = noteEnv(lt, nt.len, 0.003, nt.rel); if (e == 0) continue;
            const double w = 2 * kPi * f * lt + phi, c1 = std::cos(w); double sp = 0, sc = std::sin(w), sm = 0;
            for (int h = 0; h < nh; ++h) { sm += amps[size_t(h)] * sc; const double ns = 2 * c1 * sc - sp; sp = sc; sc = ns; }
            b[size_t(i)] += e * sm;
        }
    }
    return b;
}
using Pattern = std::vector<std::vector<Note>>; // notes per beat
static Pattern pattern(const std::string& name) {
    const double e8 = 0.5 * TB, s = 0.25 * TB, r = 0.015;
    auto off = [&](double n) { return std::vector<Note>{{e8, 0.13, n, 0.04}}; };
    auto roll = [&](double a, double b, double c) { return std::vector<Note>{{s, 0.07, a, r}, {2 * s, 0.07, b, r}, {3 * s, 0.07, c, r}}; };
    if (name == "sub") return {{{0, 0.26, 0, 0.04}}};
    if (name == "oct80") return {{{0, 0.12, 0, 0.04}, {e8, 0.12, 12, 0.04}}};
    if (name == "off") return {off(0)};
    if (name == "offoct") return {off(0), off(12), off(0), off(12)};
    if (name == "rolloct") return {roll(0, 12, 0)};
    if (name == "offmel") return {off(0), off(0), off(3), off(5)};
    if (name == "rollmel") return {roll(0, 0, 0), roll(0, 0, 3), roll(5, 5, 5), roll(3, 3, -2)};
    if (name == "onmel") return {{{0, 0.3, 0, 0.04}}, {{0, 0.3, 0, 0.04}}, {{0, 0.3, -2, 0.04}}, {{0, 0.3, 3, 0.04}}};
    if (name == "house") return {{{0, 0.1, 0, 0.04}, {3 * s, 0.06, 0, r}}, {{e8, 0.1, 0, 0.04}}, {{0, 0.1, 3, 0.04}, {3 * s, 0.06, 3, r}}, {{e8, 0.1, 5, 0.04}}};
    return {{{0, 0.26, 0, 0.04}}};
}
static void makeDemo(const std::string& name, int beats, Vec& kick, Vec& bass) {
    const int nb = int(std::lround(TB * SR)); const double f = 43.65;
    const Vec k1 = genKick(f, false, nb); const Pattern p = pattern(name);
    std::vector<Vec> bb; double mx = 1e-9;
    for (const auto& notes : p) { bb.push_back(genNotes(f, 150, notes, nb)); for (double v : bb.back()) mx = std::max(mx, std::abs(v)); }
    kick.assign(size_t(nb * beats), 0.0); bass.assign(size_t(nb * beats), 0.0);
    for (int b = 0; b < beats; ++b) for (int i = 0; i < nb; ++i) {
        kick[size_t(b * nb + i)] = k1[size_t(i)];
        bass[size_t(b * nb + i)] = bb[size_t(b) % bb.size()][size_t(i)] * 0.75 / mx;
    }
}
