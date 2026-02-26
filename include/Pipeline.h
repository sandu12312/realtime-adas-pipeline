#pragma once

#include "SafeQueue.h"
#include "LatencyMonitor.h"
#include "ThreadWorker.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

// Data packet flowing through the pipeline.
// Each stage reads fields from earlier stages and writes its own outputs.
struct Frame {
    uint64_t id         = 0;
    std::chrono::steady_clock::time_point created_at;

    // Sensor stage: raw readings
    std::array<float, 16> raw_data{};

    // Preprocessing stage: filtered readings + noise estimate
    std::array<float, 16> filtered_data{};
    float noise_estimate    = 0.0f;

    // Algorithm stage: obstacle and lane results
    bool  obstacle_detected = false;
    float obstacle_distance = 100.0f;   // metres
    float lane_offset       = 0.0f;     // metres, positive = drifting right

    // Actuator stage: commands sent to vehicle
    float brake_cmd = 0.0f;   // 0.0 (none) … 1.0 (full brake)
    float steer_cmd = 0.0f;   // -1.0 (left) … +1.0 (right)
};

// Wires together the four pipeline stages and their inter-stage queues.
class Pipeline {
public:
    explicit Pipeline(int num_frames = 60);
    ~Pipeline();

    // Starts all stage threads and blocks until the pipeline finishes.
    void run();

    // Prints the latency report produced by LatencyMonitor.
    void print_stats() const;

private:
    int num_frames_;

    SafeQueue<Frame> sensor_queue_;   // sensor   → preproc
    SafeQueue<Frame> preproc_queue_;  // preproc  → algorithm
    SafeQueue<Frame> algo_queue_;     // algorithm → actuator

    LatencyMonitor monitor_;

    std::vector<std::unique_ptr<ThreadWorker>> workers_;
};
