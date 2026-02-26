#include "Pipeline.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <thread>

using Clock = std::chrono::steady_clock;

// Returns elapsed microseconds from `start` to now.
static int64_t us_since(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               Clock::now() - start)
        .count();
}

// ---------------------------------------------------------------------------
// Stage 1 – Sensor
// Generates synthetic sensor frames at ~30 FPS and pushes them downstream.
// Priority 40 — needs timely generation but not the highest of all stages.
// ---------------------------------------------------------------------------
class SensorWorker : public ThreadWorker {
public:
    SensorWorker(SafeQueue<Frame>& out, LatencyMonitor& mon, int num_frames)
        : ThreadWorker("sensor", 40)
        , out_(out), mon_(mon)
        , num_frames_(num_frames), next_id_(0)
        , rng_(42), dist_(0.0f, 1.0f) {}

protected:
    bool work() override {
        if ((int)next_id_ >= num_frames_) {
            out_.close();   // signal downstream that we are done
            return false;
        }

        auto t0 = Clock::now();

        Frame f;
        f.id         = next_id_++;
        f.created_at = t0;
        for (auto& v : f.raw_data) v = dist_(rng_);

        mon_.record("sensor", us_since(t0));

        out_.push(std::move(f));

        // Pace to ~30 FPS: sleep the remainder of the 33 ms frame budget.
        auto spent     = Clock::now() - t0;
        auto remaining = std::chrono::milliseconds(33) - spent;
        if (remaining > std::chrono::milliseconds(0))
            std::this_thread::sleep_for(remaining);

        return true;
    }

private:
    SafeQueue<Frame>& out_;
    LatencyMonitor&   mon_;
    int               num_frames_;
    uint64_t          next_id_;
    std::mt19937      rng_;
    std::uniform_real_distribution<float> dist_;
};

// ---------------------------------------------------------------------------
// Stage 2 – Preprocessing
// Applies an exponential moving-average filter and estimates noise level.
// Priority 30 — lower than sensor and algorithm.
// ---------------------------------------------------------------------------
class PreprocWorker : public ThreadWorker {
public:
    PreprocWorker(SafeQueue<Frame>& in, SafeQueue<Frame>& out, LatencyMonitor& mon)
        : ThreadWorker("preproc", 30)
        , in_(in), out_(out), mon_(mon) {}

protected:
    bool work() override {
        Frame f;
        if (!in_.pop(f)) {
            if (in_.is_closed()) {
                out_.close();   // propagate closure downstream
                return false;
            }
            return true;    // pop timed out, keep waiting
        }

        auto t0 = Clock::now();

        // Low-pass: filtered[i] = 0.7 * raw[i] + 0.3 * prev[i]
        for (size_t i = 0; i < f.raw_data.size(); ++i) {
            f.filtered_data[i] = 0.7f * f.raw_data[i] + 0.3f * prev_[i];
            prev_[i]           = f.filtered_data[i];
        }

        // Noise estimate: standard deviation of the raw readings
        float mean = 0.0f;
        for (float v : f.raw_data) mean += v;
        mean /= static_cast<float>(f.raw_data.size());

        float var = 0.0f;
        for (float v : f.raw_data) var += (v - mean) * (v - mean);
        f.noise_estimate = std::sqrt(var / static_cast<float>(f.raw_data.size()));

        mon_.record("preproc", us_since(t0));
        out_.push(std::move(f));
        return true;
    }

private:
    SafeQueue<Frame>& in_;
    SafeQueue<Frame>& out_;
    LatencyMonitor&   mon_;
    std::array<float, 16> prev_{};
};

// ---------------------------------------------------------------------------
// Stage 3 – Algorithm
// Simulates obstacle detection (thresholding) and lane offset estimation.
// Priority 50 — highest, so decisions are not delayed by other stages.
// ---------------------------------------------------------------------------
class AlgorithmWorker : public ThreadWorker {
public:
    AlgorithmWorker(SafeQueue<Frame>& in, SafeQueue<Frame>& out, LatencyMonitor& mon)
        : ThreadWorker("algorithm", 50)
        , in_(in), out_(out), mon_(mon) {}

protected:
    bool work() override {
        Frame f;
        if (!in_.pop(f)) {
            if (in_.is_closed()) {
                out_.close();
                return false;
            }
            return true;
        }

        auto t0 = Clock::now();

        // Obstacle: any filtered reading above 0.85 indicates an object
        float peak = *std::max_element(f.filtered_data.begin(), f.filtered_data.end());
        f.obstacle_detected  = (peak > 0.85f);
        f.obstacle_distance  = f.obstacle_detected ? (1.0f - peak) * 50.0f : 100.0f;

        // Lane offset: mean of left-half sensors minus mean of right-half
        float left = 0.0f, right = 0.0f;
        for (size_t i = 0;  i < 8;  ++i) left  += f.filtered_data[i];
        for (size_t i = 8;  i < 16; ++i) right += f.filtered_data[i];
        f.lane_offset = (left - right) / 8.0f * 0.5f;  // rough metres

        mon_.record("algorithm", us_since(t0));
        out_.push(std::move(f));
        return true;
    }

private:
    SafeQueue<Frame>& in_;
    SafeQueue<Frame>& out_;
    LatencyMonitor&   mon_;
};

// ---------------------------------------------------------------------------
// Stage 4 – Actuator
// Converts algorithm output to brake/steer commands and prints each frame.
// Priority 45 — below algorithm so decisions are ready before we act.
// ---------------------------------------------------------------------------
class ActuatorWorker : public ThreadWorker {
public:
    ActuatorWorker(SafeQueue<Frame>& in, LatencyMonitor& mon)
        : ThreadWorker("actuator", 45)
        , in_(in), mon_(mon) {}

protected:
    bool work() override {
        Frame f;
        if (!in_.pop(f)) {
            if (in_.is_closed()) return false;
            return true;
        }

        auto t0 = Clock::now();

        // Braking: proportional to how close the obstacle is (< 30 m → brake)
        if (f.obstacle_detected)
            f.brake_cmd = std::clamp(1.0f - f.obstacle_distance / 30.0f, 0.0f, 1.0f);
        else
            f.brake_cmd = 0.0f;

        // Steering: correct for lane offset
        f.steer_cmd = std::clamp(-f.lane_offset * 2.0f, -1.0f, 1.0f);

        auto latency_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              Clock::now() - f.created_at).count();

        std::printf("frame %4llu | obstacle=%-3s dist=%5.1f m | "
                    "brake=%.2f steer=%+.2f | latency=%3lld ms\n",
            (unsigned long long)f.id,
            f.obstacle_detected ? "YES" : "NO",
            f.obstacle_distance,
            f.brake_cmd,
            f.steer_cmd,
            (long long)latency_ms);

        mon_.record("actuator", us_since(t0));
        return true;
    }

private:
    SafeQueue<Frame>& in_;
    LatencyMonitor&   mon_;
};

// ---------------------------------------------------------------------------
// Pipeline
// ---------------------------------------------------------------------------
Pipeline::Pipeline(int num_frames)
    : num_frames_(num_frames)
    , sensor_queue_(16)
    , preproc_queue_(16)
    , algo_queue_(16)
{
    // Deadlines per stage (microseconds)
    monitor_.register_stage("sensor",    5'000);
    monitor_.register_stage("preproc",   8'000);
    monitor_.register_stage("algorithm", 15'000);
    monitor_.register_stage("actuator",  5'000);

    workers_.push_back(std::make_unique<SensorWorker>(
        sensor_queue_, monitor_, num_frames_));
    workers_.push_back(std::make_unique<PreprocWorker>(
        sensor_queue_, preproc_queue_, monitor_));
    workers_.push_back(std::make_unique<AlgorithmWorker>(
        preproc_queue_, algo_queue_, monitor_));
    workers_.push_back(std::make_unique<ActuatorWorker>(
        algo_queue_, monitor_));
}

Pipeline::~Pipeline() {
    // Ensure all threads wake up and exit even if run() was not called.
    for (auto& w : workers_) w->stop();
    sensor_queue_.close();
    preproc_queue_.close();
    algo_queue_.close();
}

void Pipeline::run() {
    for (auto& w : workers_) w->start();
    for (auto& w : workers_) w->join();
}

void Pipeline::print_stats() const {
    monitor_.print_report();
}
