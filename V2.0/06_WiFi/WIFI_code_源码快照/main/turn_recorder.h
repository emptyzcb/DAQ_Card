#pragma once
#include "voice_audio.h"
#include "voice_ports.h"
#include <algorithm>
#include <cmath>

class TurnRecorder {
  public:
    static constexpr size_t frame_samples = 320;
    enum class Result { listening, started, ready, storage_error };
    explicit TurnRecorder(PcmStore &clip) : clip_(clip) {}
    void reset() {
        clip_.clear();
        vad_ = {};
        head_ = used_ = submit_ = 0;
    }
    size_t submit_samples() const { return submit_; }
    Result feed(const int16_t (&frame)[frame_samples]) {
        double sum = 0, squares = 0;
        for (int16_t s : frame) {
            sum += s;
            squares += double(s) * s;
        }
        const double dc = sum / frame_samples;
        const bool before = vad_.speaking();
        vad_.update(std::sqrt(std::max(0.0, squares / frame_samples - dc * dc)));
        const bool after = vad_.speaking();
        if (!before && !after) {
            for (auto s : frame) {
                pre_[head_] = s;
                head_ = (head_ + 1) % pre_samples;
            }
            used_ = std::min(pre_samples, used_ + frame_samples);
            return Result::listening;
        }
        if (!before) {
            const size_t begin = (head_ + pre_samples - used_) % pre_samples;
            const size_t first = std::min(used_, pre_samples - begin);
            if (!clip_.append(pre_ + begin, first) || !clip_.append(pre_, used_ - first))
                return Result::storage_error;
        }
        size_t add = std::min(frame_samples, clip_.limit() - clip_.size());
        if (!clip_.append(frame, add))
            return Result::storage_error;
        if (!after || clip_.size() == clip_.limit()) {
            submit_ = after ? clip_.size() : voice::trim_end_silence(clip_.size());
            return Result::ready;
        }
        return before ? Result::listening : Result::started;
    }

  private:
    static constexpr size_t pre_samples = 3200;
    PcmStore &clip_;
    voice::Vad vad_;
    int16_t pre_[pre_samples]{};
    size_t head_ = 0, used_ = 0, submit_ = 0;
};
