/* audio_batch.h -- stereo frames the mixer has produced and the device has not
 * taken yet.
 *
 * The mixer's grid is fixed: cellAudioAddData fills the block the port read
 * index names, audio::step advances it, and cellAudioGetPortBlockTag reports
 * it, all on one 256-sample / 5.333 ms period. Nothing here changes that. What
 * changes is only how many of those periods are handed to the audio device in
 * one call: the mixer pushes 256 frames per period, the device pulls whole
 * @block-frame writes (1024 in the fast path), and what the device cannot take
 * on a call stays queued instead of being truncated.
 *
 * The concatenation of what is pushed is the concatenation of what is pulled,
 * byte for byte: no drop, no duplication, no resampling, no reordering. Only
 * the grouping differs, which is what makes "fewer device writes" a change the
 * samples cannot see. tests/audio_batch.cpp drives both schedules over the same
 * block sequence and compares the bytes.
 */
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace hle {
namespace audio {

class FrameFifo {
public:
    explicit FrameFifo(uint32_t capacity_frames)
        : d_(size_t(capacity_frames) * 2), capacity_(capacity_frames) {}

    uint32_t size() const { return frames_; }
    uint32_t capacity() const { return capacity_; }
    const float* data() const { return d_.data(); }

    /* Appends @frames interleaved stereo frames. False when they do not fit,
     * in which case nothing was appended and the caller must drop them. */
    bool push(const float* stereo, uint32_t frames) {
        if (frames_ + frames > capacity_) return false;
        std::memcpy(d_.data() + size_t(frames_) * 2, stereo, size_t(frames) * 8);
        frames_ += frames;
        return true;
    }

    /* Removes @frames frames from the front, keeping the rest in order. */
    void drop(uint32_t frames) {
        if (frames >= frames_) {
            frames_ = 0;
            return;
        }
        std::memmove(d_.data(), d_.data() + size_t(frames) * 2, size_t(frames_ - frames) * 8);
        frames_ -= frames;
    }

private:
    std::vector<float> d_;
    uint32_t capacity_ = 0;
    uint32_t frames_ = 0;
};

}  // namespace audio
}  // namespace hle
