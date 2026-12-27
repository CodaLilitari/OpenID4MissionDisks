#include "enhancements.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace id4 {
namespace {

constexpr int radius = 32;
constexpr int phases = 2048;
using Kernel = std::array<double, 2 * radius>;

// Blackman-windowed sinc. The table includes both ends so rounding up to
// the next integer phase never reads beyond the source padding.
std::vector<Kernel> makeBank(double bandwidth) {
    std::vector<Kernel> bank(phases + 1);
    for (int p = 0; p <= phases; ++p) {
        auto& taps = bank[p];
        double sum = 0;
        for (int i = 0; i < 2 * radius; ++i) {
            const double x = std::numbers::pi * (i - radius + 1 - double(p) / phases);
            const double window = 0.42 + 0.5 * std::cos(x / radius) + 0.08 * std::cos(2 * x / radius);
            taps[i] = window * (x == 0 ? bandwidth : std::sin(x * bandwidth) / x);
            sum += taps[i];
        }
        for (double& t : taps) t /= sum;
    }
    return bank;
}

// Periodic extension only for a clip the player actually loops. Reflect a
// one-shot around its first and last samples, including very short clips.
int extend(int i, int n, bool loop) {
    if (n == 1) return 0;
    const int period = loop ? n : 2 * (n - 1);
    i %= period;
    if (i < 0) i += period;
    return i < n ? i : period - i;
}

std::vector<double> centered(const SoundData& s) {
    const int n = int(s.samples.size());
    const int half = s.sampleRate / 48;
    std::vector<double> bias(s.samples.begin(), s.samples.end()), work(n);
    // Four symmetric running means approximate a subsonic baseline. This
    // also follows offsets that vary during a clip. No filter group delay.
    for (int pass = 0; pass < 4; ++pass) {
        double total = 0;
        for (int i = -half; i <= half; ++i) total += bias[extend(i, n, s.looping)];
        for (int i = 0; i < n; ++i) {
            work[i] = total / (2 * half + 1);
            total += bias[extend(i + half + 1, n, s.looping)] - bias[extend(i - half, n, s.looping)];
        }
        bias.swap(work);
    }
    std::vector<double> padded(n + 2 * radius);
    for (int i = -radius; i < n + radius; ++i) {
        const int j = extend(i, n, s.looping);
        padded[i + radius] = s.samples[j] - bias[j];
    }
    return padded;
}

// A few brief overloads (especially when removing a large offset) do
// not justify turning down a whole quiet clip. Carry the required loss
// backwards for lookahead, then let it recover smoothly after the peak.
void protectPeaks(std::vector<double>& signal) {
    constexpr double ceiling = 30500;
    const double attack = std::exp(-1.0 / (0.00065 * kHdRate));
    const double release = std::exp(-1.0 / (0.012 * kHdRate));
    std::vector<double> loss(signal.size());
    double next = 0;
    for (size_t i = signal.size(); i-- > 0;) {
        const double peak = std::abs(signal[i]);
        const double required = peak > ceiling ? 1.0 - ceiling / peak : 0.0;
        next = loss[i] = std::max(required, next * attack);
    }
    double previous = 0;
    for (size_t i = 0; i < signal.size(); ++i) {
        previous = std::max(previous * release, loss[i]);
        signal[i] *= 1.0 - previous;
    }
}

} // namespace

size_t hdFrames(const SoundData& s) {
    if (s.sampleRate < 4000 || s.sampleRate > 96000 || s.samples.empty()) return 0;
    return std::max<size_t>(1, (uint64_t(s.samples.size()) * kHdRate + s.sampleRate / 2) / s.sampleRate);
}

std::vector<int16_t> upscaleAudio(const SoundData& s) {
    const size_t count = hdFrames(s);
    if (!count) return {};
    static const auto full = makeBank(1.0);
    const auto low = s.sampleRate > kHdRate ? makeBank(double(kHdRate) / s.sampleRate) : std::vector<Kernel>{};
    const auto& bank = low.empty() ? full : low;
    const auto input = centered(s);
    std::vector<double> signal(count);
    double peak = 0;
    // Cover one whole period for loops. For one-shots sample on the
    // original timeline and round only the final frame count.
    // Compute both the sample index and the nearest filter phase as
    // integers. They stay in step even at nonstandard source rates.
    const uint64_t step = s.looping ? s.samples.size() : s.sampleRate;
    const uint64_t denominator = s.looping ? count : kHdRate;
    const size_t edge = s.looping ? 0 : std::min<size_t>(kHdRate / 2000, count / 8);
    for (size_t i = 0; i < count; ++i) {
        const uint64_t t = i * step;
        const size_t frame = size_t(t / denominator);
        const size_t phase = size_t(((t % denominator) * phases + denominator / 2) / denominator);
        const auto& taps = bank[phase];
        double sample = 0;
        for (size_t j = 0; j < taps.size(); ++j) sample += input[frame + 1 + j] * taps[j];
        const size_t distance = std::min(i, count - 1 - i);
        if (distance < edge)
            sample *= 0.5 - 0.5 * std::cos(std::numbers::pi * distance / edge);
        peak = std::max(peak, std::abs(sample));
        signal[i] = sample;
    }

    // Maintain a constant gain around loop boundaries. Otherwise use
    // lookahead only on clips without enough headroom. Seed triangular
    // dither per clip and preserve exact silence.
    if (peak > 30500) {
        if (s.looping) {
            for (double& v : signal) v *= 30500 / peak;
        } else protectPeaks(signal);
    }
    uint32_t state = 0x1D401996u;
    auto random = [&] {
        state = state * 1664525u + 1013904223u;
        return double(state >> 8) / 16777216.0;
    };
    std::vector<int16_t> out(count);
    for (size_t i = 0; i < count; ++i) {
        const double u = random();
        const double dither = u - random();
        if (std::abs(signal[i]) > 1e-7)
            out[i] = static_cast<int16_t>(std::lround(signal[i] + dither));
    }
    return out;
}

} // namespace id4
