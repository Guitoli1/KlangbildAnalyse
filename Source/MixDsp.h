#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <juce_core/juce_core.h>

// kleine DSP-Bausteine für die Klangbild-Mischwerkzeuge
namespace mixdsp
{
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    enum Type { lowPass, highPass, bandPass };
    void set (double sr, double f, double q, Type t)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (5.0, sr * 0.45, f) / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        if (t == lowPass)       { b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0;  b2 = b0; }
        else if (t == highPass) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; }
        else                    { b0 = al / a0;          b1 = 0;             b2 = -b0; }
        a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    void reset() { z1 = z2 = 0; }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

inline float coefFor (double seconds, double sr) { return (float) (1.0 - std::exp (-1.0 / juce::jmax (1.0e-5, seconds * sr))); }
inline float toDb (float power) { return 10.0f * std::log10 (power + 1.0e-12f); }

// Verlauf für die Anzeige: der Audio-Thread schreibt, die Oberfläche liest (verlustfrei genug für eine Grafik)
template <int N, int Lanes>
struct History
{
    static constexpr int size = N;
    std::array<std::array<std::atomic<float>, N>, Lanes> v {};
    std::atomic<int> pos { 0 };
    History() { for (auto& l : v) for (auto& x : l) x.store (-100.0f); }
    void push (const std::array<float, Lanes>& vals)
    {
        const int p = (pos.load (std::memory_order_relaxed) + 1) % N;
        for (int k = 0; k < Lanes; ++k) v[(size_t) k][(size_t) p].store (vals[(size_t) k], std::memory_order_relaxed);
        pos.store (p, std::memory_order_release);
    }
    // i = 0 ist der älteste Wert, N-1 der neueste
    float get (int lane, int i, int p) const { return v[(size_t) lane][(size_t) ((p + 1 + i) % N)].load (std::memory_order_relaxed); }
};
} // namespace mixdsp
