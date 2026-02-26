#pragma once

#include <string>
#include <map>
#include <mutex>
#include <cstdint>
#include <climits>

// Tracks processing latency statistics per named pipeline stage.
// Thread-safe: can be called from multiple worker threads simultaneously.
class LatencyMonitor {
public:
    // Register a stage before recording measurements.
    // deadline_us: maximum allowed processing time in microseconds.
    void register_stage(const std::string& name, int64_t deadline_us);

    // Record a measurement for a stage.
    // Logs a warning to stderr if duration_us exceeds the deadline.
    void record(const std::string& name, int64_t duration_us);

    // Print min/avg/max and violation count for every registered stage.
    void print_report() const;

    // Returns how many deadline violations have been recorded for a stage.
    // Used by tests; returns 0 for unknown stage names.
    uint64_t violation_count(const std::string& name) const;

private:
    struct StageStats {
        std::string name;
        int64_t     deadline_us = 0;
        uint64_t    count       = 0;
        int64_t     total_us    = 0;
        int64_t     min_us      = INT64_MAX;
        int64_t     max_us      = 0;
        uint64_t    violations  = 0;
    };

    mutable std::mutex                 mutex_;
    std::map<std::string, StageStats>  stages_;
};
