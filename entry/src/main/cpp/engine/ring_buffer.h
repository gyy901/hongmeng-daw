// ring_buffer.h — 监听路径用的单生产者/单消费者环形缓冲（交错立体声 float）
#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace daw {

class StereoRingBuffer {
public:
    void Init(int32_t capacityFrames) {
        cap_ = capacityFrames;
        mask_ = capacityFrames - 1; // 要求 2 的幂
        data_.assign(static_cast<size_t>(capacityFrames) * 2, 0.0f);
        readPos_.store(0);
        writePos_.store(0);
    }

    // 生产者线程：写入 frames 帧（交错立体声）
    void Write(const float* interleaved, int32_t frames) {
        for (int32_t i = 0; i < frames; ++i) {
            uint64_t w = writePos_.load(std::memory_order_relaxed);
            uint64_t r = readPos_.load(std::memory_order_acquire);
            if (w - r >= static_cast<uint64_t>(cap_)) {
                // 满：丢弃最旧一帧，保持新数据可写入
                readPos_.store(r + 1, std::memory_order_release);
            }
            uint64_t idx = w & mask_;
            data_[idx * 2] = interleaved[i * 2];
            data_[idx * 2 + 1] = interleaved[i * 2 + 1];
            writePos_.store(w + 1, std::memory_order_release);
        }
    }

    // 消费者线程：读出最多 frames 帧，返回实际读取帧数（不足返回 0 且不清缓冲）
    int32_t Read(float* interleaved, int32_t frames) {
        uint64_t r = readPos_.load(std::memory_order_relaxed);
        uint64_t w = writePos_.load(std::memory_order_acquire);
        uint64_t avail = w - r;
        if (avail < static_cast<uint64_t>(frames)) {
            return 0; // 监听欠载：本次输出静音，等待积攒
        }
        for (int32_t i = 0; i < frames; ++i) {
            uint64_t idx = r & mask_;
            interleaved[i * 2] = data_[idx * 2];
            interleaved[i * 2 + 1] = data_[idx * 2 + 1];
            ++r;
        }
        readPos_.store(r, std::memory_order_release);
        return frames;
    }

    void Clear() {
        readPos_.store(0);
        writePos_.store(0);
    }

    // 调试用：当前积压帧数（弱一致读）
    uint64_t Depth() const {
        return writePos_.load(std::memory_order_relaxed) - readPos_.load(std::memory_order_relaxed);
    }

private:
    int32_t cap_ = 0;
    uint64_t mask_ = 0;
    std::vector<float> data_;
    std::atomic<uint64_t> readPos_{0};
    std::atomic<uint64_t> writePos_{0};
};

} // namespace daw
