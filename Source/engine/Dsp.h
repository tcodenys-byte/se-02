// SE-02 emulation - DSP helpers
// Developed by byte.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace se02
{
constexpr double kPi = 3.14159265358979323846;

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// Pade-style tanh, accurate to ~1e-3 in [-3,3], exact asymptotes.
inline float fastTanh (float x)
{
    if (x > 4.97f) return 1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    const float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return a / b;
}

// 2^x, good to ~1e-5 relative over the audio-useful range
inline float fastExp2 (float x)
{
    x = clampf (x, -60.0f, 30.0f);
    const float fi = std::floor (x);
    const float f = x - fi;
    // minimax-ish polynomial for 2^f on [0,1)
    const float p = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * 0.0013334f))));
    return std::ldexp (p, (int) fi);
}

inline float midiToHz (float note) { return 440.0f * fastExp2 ((note - 69.0f) / 12.0f); }

// ---------------------------------------------------------------- random
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 0x9E3779B9u) : s (seed ? seed : 1u) {}
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); } // [0,1)
    inline float bi() { return uni() * 2.0f - 1.0f; }                           // [-1,1)
};

// ---------------------------------------------------------------- polyBLEP
inline float polyBlep (float t, float dt)
{
    if (t < dt) { const float x = t / dt; return x + x - x * x - 1.0f; }
    if (t > 1.0f - dt) { const float x = (t - 1.0f) / dt; return x * x + x + x + 1.0f; }
    return 0.0f;
}

// ---------------------------------------------------------------- simple filters
struct OnePoleHP
{
    float a = 0.0f, x1 = 0.0f, y1 = 0.0f;
    void setup (float fc, float fs) { a = std::exp (-2.0f * (float) kPi * fc / fs); }
    inline float process (float x) { const float y = a * (y1 + x - x1); x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0.0f; }
};

struct OnePoleLP
{
    float a = 0.0f, y = 0.0f;
    void setup (float fc, float fs) { a = 1.0f - std::exp (-2.0f * (float) kPi * fc / fs); }
    void setTau (float seconds, float fs) { a = seconds <= 0.0f ? 1.0f : 1.0f - std::exp (-1.0f / (seconds * fs)); }
    inline float process (float x) { y += a * (x - y); return y; }
    void reset (float v = 0.0f) { y = v; }
};

// ---------------------------------------------------------------- halfband decimator (2:1)
// Linear-phase windowed-sinc halfband FIR, polyphase evaluation.
class HalfbandDecimator
{
public:
    void design (int numTaps /* odd, (N-1)%4==2 */, double kaiserBeta)
    {
        n = numTaps;
        h.assign ((size_t) n, 0.0);
        const int c = n / 2;
        auto bessel0 = [] (double x) {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
            return s;
        };
        const double denom = bessel0 (kaiserBeta);
        for (int i = 0; i < n; ++i)
        {
            const int m = i - c;
            double sinc = (m == 0) ? 0.5 : std::sin (kPi * m * 0.5) / (kPi * m);
            const double r = (double) m / (double) c;
            const double w = bessel0 (kaiserBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / denom;
            h[(size_t) i] = sinc * w;
        }
        double sum = 0.0;
        for (auto v : h) sum += v;
        for (auto& v : h) v /= sum;
        buf.assign ((size_t) n * 2, 0.0f);
        pos = 0;
    }

    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }

    // consumes 2 input samples, returns 1
    inline float process (float a, float b)
    {
        push (a);
        push (b);
        // convolve (only even-indexed taps + centre are non-zero)
        double acc = 0.0;
        const int c = n / 2;
        for (int i = 0; i < n; i += 2)
            acc += h[(size_t) i] * buf[(size_t) (pos + i)];
        acc += h[(size_t) c] * buf[(size_t) (pos + c)];
        return (float) acc;
    }

private:
    inline void push (float x)
    {
        pos = (pos == 0) ? n - 1 : pos - 1;
        buf[(size_t) pos] = x;
        buf[(size_t) (pos + n)] = x;
    }
    int n = 0, pos = 0;
    std::vector<double> h;
    std::vector<float> buf;
};

// ---------------------------------------------------------------- piecewise log interpolation
struct LogCurve
{
    const float (*nodes)[2];
    int count;
    float eval (float x) const
    {
        x = clampf (x, 0.0f, 1.0f);
        for (int i = 1; i < count; ++i)
        {
            if (x <= nodes[i][0])
            {
                const float x0 = nodes[i - 1][0], x1 = nodes[i][0];
                const float t = (x - x0) / (x1 - x0);
                const float l0 = std::log (nodes[i - 1][1]), l1 = std::log (nodes[i][1]);
                return std::exp (l0 + t * (l1 - l0));
            }
        }
        return nodes[count - 1][1];
    }
};

} // namespace se02
