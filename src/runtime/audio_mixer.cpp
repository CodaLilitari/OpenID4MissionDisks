#include "audio_mixer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace id4 {

void AudioMixer::reset() {
    std::lock_guard<std::mutex> lk(mtx_);
    for (auto& c : ch_) {
        c = Channel{};
    }
    soundLevel_ = 7;
    beepSamplesLeft_ = 0;
    beepPhase_ = 0.0;
}

void AudioMixer::play(int channel, int castId, const SoundData& snd, bool loop) {
    if (channel < 1 || channel > kNumChannels || snd.samples.empty()) return;
    std::lock_guard<std::mutex> lk(mtx_);
    Channel& c = ch_[channel - 1];
    c.castId = castId;
    c.sound = &snd;
    c.samplePos = 0.0;
    c.playing = true;
    c.looping = loop;
    c.fadeGain = 1.0;
    c.fadeRate = 0.0;
    c.stopOnFadeEnd = false;
}

void AudioMixer::stop(int channel) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (channel == 0) {
        for (auto& c : ch_) {
            c.playing = false;
            c.sound = nullptr;
            c.castId = 0;
        }
    } else if (channel >= 1 && channel <= kNumChannels) {
        Channel& c = ch_[channel - 1];
        c.playing = false;
        c.sound = nullptr;
        c.castId = 0;
    }
}

bool AudioMixer::isBusy(int channel) const {
    if (channel < 1 || channel > kNumChannels) return false;
    std::lock_guard<std::mutex> lk(mtx_);
    return ch_[channel - 1].playing;
}

int AudioMixer::activeCastId(int channel) const {
    if (channel < 1 || channel > kNumChannels) return 0;
    std::lock_guard<std::mutex> lk(mtx_);
    return ch_[channel - 1].playing ? ch_[channel - 1].castId : 0;
}

void AudioMixer::setChannelVolume(int channel, int vol0to255) {
    if (channel < 1 || channel > kNumChannels) return;
    std::lock_guard<std::mutex> lk(mtx_);
    ch_[channel - 1].volume = std::clamp(vol0to255, 0, 255);
}

int AudioMixer::channelVolume(int channel) const {
    if (channel < 1 || channel > kNumChannels) return 0;
    std::lock_guard<std::mutex> lk(mtx_);
    return ch_[channel - 1].volume;
}

void AudioMixer::setSoundLevel(int level0to7) {
    std::lock_guard<std::mutex> lk(mtx_);
    soundLevel_ = std::clamp(level0to7, 0, 7);
}

int AudioMixer::soundLevel() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return soundLevel_;
}

void AudioMixer::fadeIn(int channel, int ticks) {
    if (channel < 1 || channel > kNumChannels) return;
    std::lock_guard<std::mutex> lk(mtx_);
    Channel& c = ch_[channel - 1];
    double sec = std::max(0.05, double(ticks) / 60.0);
    c.fadeGain = 0.0;
    c.fadeRate = 1.0 / (sec * kOutputRate);
    c.stopOnFadeEnd = false;
}

void AudioMixer::fadeOut(int channel, int ticks) {
    if (channel < 1 || channel > kNumChannels) return;
    std::lock_guard<std::mutex> lk(mtx_);
    Channel& c = ch_[channel - 1];
    if (!c.playing) return;
    double sec = std::max(0.05, double(ticks) / 60.0);
    c.fadeRate = -1.0 / (sec * kOutputRate);
    c.stopOnFadeEnd = true;
}

void AudioMixer::playBeep() {
    std::lock_guard<std::mutex> lk(mtx_);
    beepSamplesLeft_ = kOutputRate / 10; // 100ms 880 Hz system beep
}

void AudioMixer::advanceHeadless(double dtMs) {
    if (dtMs <= 0.0) return;
    std::lock_guard<std::mutex> lk(mtx_);
    double outFrames = (dtMs * kOutputRate) / 1000.0;
    for (auto& c : ch_) {
        if (!c.playing || !c.sound || c.sound->samples.empty()) continue;
        double step = double(c.sound->sampleRate) / double(kOutputRate);
        c.samplePos += outFrames * step;
        if (c.fadeRate != 0.0) {
            c.fadeGain += c.fadeRate * outFrames;
            if (c.fadeGain <= 0.0) {
                c.fadeGain = 0.0;
                c.fadeRate = 0.0;
                if (c.stopOnFadeEnd) c.playing = false;
            } else if (c.fadeGain >= 1.0) {
                c.fadeGain = 1.0;
                c.fadeRate = 0.0;
            }
        }
        if (c.samplePos >= double(c.sound->samples.size())) {
            if (c.looping) {
                c.samplePos = std::fmod(c.samplePos, double(c.sound->samples.size()));
            } else {
                c.playing = false;
            }
        }
    }
    if (beepSamplesLeft_ > 0) {
        beepSamplesLeft_ = std::max(0, beepSamplesLeft_ - static_cast<int>(outFrames));
    }
}

void AudioMixer::mixStereo(int16_t* outStereo, size_t numFrames) {
    std::lock_guard<std::mutex> lk(mtx_);
    double master = double(soundLevel_) / 7.0;
    for (size_t i = 0; i < numFrames; ++i) {
        double mix = 0.0;
        for (auto& c : ch_) {
            if (!c.playing || !c.sound || c.sound->samples.empty()) continue;
            const auto& s = c.sound->samples;
            size_t idx = static_cast<size_t>(c.samplePos);
            if (idx >= s.size()) {
                if (c.looping) {
                    c.samplePos = std::fmod(c.samplePos, double(s.size()));
                    idx = static_cast<size_t>(c.samplePos);
                } else {
                    c.playing = false;
                    continue;
                }
            }
            double frac = c.samplePos - double(idx);
            int16_t s0 = s[idx];
            int16_t s1 = (idx + 1 < s.size()) ? s[idx + 1] : (c.looping ? s[0] : s0);
            double sample = double(s0) + (double(s1) - double(s0)) * frac;

            if (c.fadeRate != 0.0) {
                c.fadeGain += c.fadeRate;
                if (c.fadeGain <= 0.0) {
                    c.fadeGain = 0.0;
                    c.fadeRate = 0.0;
                    if (c.stopOnFadeEnd) c.playing = false;
                } else if (c.fadeGain >= 1.0) {
                    c.fadeGain = 1.0;
                    c.fadeRate = 0.0;
                }
            }

            mix += sample * (double(c.volume) / 255.0) * c.fadeGain * master;
            c.samplePos += double(c.sound->sampleRate) / double(kOutputRate);
            if (c.samplePos >= double(s.size())) {
                if (c.looping) c.samplePos = std::fmod(c.samplePos, double(s.size()));
                else c.playing = false;
            }
        }
        if (beepSamplesLeft_ > 0) {
            mix += std::sin(beepPhase_) * 7000.0 * master;
            beepPhase_ += 2.0 * 3.14159265358979323846 * 880.0 / double(kOutputRate);
            --beepSamplesLeft_;
        }
        int32_t clamped = std::clamp<int32_t>(static_cast<int32_t>(mix), -32767, 32767);
        outStereo[i * 2 + 0] = static_cast<int16_t>(clamped);
        outStereo[i * 2 + 1] = static_cast<int16_t>(clamped);
    }
}

} // namespace id4
