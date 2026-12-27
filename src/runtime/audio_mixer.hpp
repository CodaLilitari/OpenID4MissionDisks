#pragma once
#include <cstdint>
#include <mutex>
#include <vector>

#include "enhancements.hpp"

namespace id4 {

class AudioMixer {
public:
    static constexpr int kOutputRate = 44100;
    static constexpr int kNumChannels = 2; // Director 4 sound channels 1 & 2

    explicit AudioMixer(bool hd = false) : outputRate_(hd ? kHdRate : kOutputRate) {}
    int outputRate() const { return outputRate_; }

    // Desktop only. Close the device and stop its callback before changing
    // the format. Reset the engine before playing the next movie.
    void selectOutput(bool hd) { outputRate_ = hd ? kHdRate : kOutputRate; }
    void reset();
    void play(int channel /*1..2*/, int castId, const SoundData& snd, bool loop = false);
    void stop(int channel /*1..2, or 0 for all*/);
    bool isBusy(int channel /*1..2*/) const;
    int activeCastId(int channel /*1..2*/) const;

    void setChannelVolume(int channel /*1..2*/, int vol0to255);
    int channelVolume(int channel /*1..2*/) const;
    void setSoundLevel(int level0to7);
    int soundLevel() const;

    void fadeIn(int channel /*1..2*/, int ticks);
    void fadeOut(int channel /*1..2*/, int ticks);
    void playBeep();

    // Advance playback state in headless mode (when no real audio device pulls samples)
    void advanceHeadless(double dtMs);

    // Pull interleaved stereo 16-bit PCM frames at outputRate()
    void mixStereo(int16_t* outStereo, size_t numFrames);

private:
    struct Channel {
        int castId = 0;
        const SoundData* sound = nullptr;
        double samplePos = 0.0;
        bool playing = false;
        bool looping = false;
        int volume = 255;       // 0..255
        double fadeGain = 1.0;  // 0..1
        double fadeRate = 0.0;  // per output sample
        bool stopOnFadeEnd = false;
    };

    int outputRate_;
    mutable std::mutex mtx_;
    Channel ch_[kNumChannels];
    int soundLevel_ = 7; // 0..7
    int beepSamplesLeft_ = 0;
    double beepPhase_ = 0.0;
};

} // namespace id4
