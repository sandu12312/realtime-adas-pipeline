#include "LatencyMonitor.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

void LatencyMonitor::register_stage(const std::string& name, int64_t deadline_us) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& s      = stages_[name];
    s.name        = name;
    s.deadline_us = deadline_us;
}

void LatencyMonitor::record(const std::string& name, int64_t duration_us) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = stages_.find(name);
    if (it == stages_.end()) return;

    auto& s = it->second;
    s.count++;
    s.total_us += duration_us;
    s.min_us    = std::min(s.min_us, duration_us);
    s.max_us    = std::max(s.max_us, duration_us);

    if (duration_us > s.deadline_us) {
        s.violations++;

        // Timestamp in microseconds since epoch for the log line
        auto ts_us = std::chrono::duration_cast<std::chrono::microseconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();

        std::fprintf(stderr,
            "[WARNING] deadline exceeded  stage=%-10s  actual=%6lld us  "
            "deadline=%6lld us  violation=#%llu  ts=%lld us\n",
            name.c_str(),
            (long long)duration_us,
            (long long)s.deadline_us,
            (unsigned long long)s.violations,
            (long long)ts_us);
    }
}

void LatencyMonitor::print_report() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::printf("\n=== Latency Report ===\n");
    std::printf("%-12s %7s %8s %8s %8s %10s %10s\n",
        "Stage", "frames", "min us", "avg us", "max us", "deadline", "violations");
    std::printf("%-12s %7s %8s %8s %8s %10s %10s\n",
        "------------", "-------", "--------", "--------", "--------", "----------", "----------");

    for (auto& [name, s] : stages_) {
        if (s.count == 0) continue;
        double avg   = (double)s.total_us / (double)s.count;
        int64_t shown_min = (s.min_us == INT64_MAX) ? 0 : s.min_us;

        std::printf("%-12s %7llu %8lld %8.1f %8lld %9lld  %10llu\n",
            s.name.c_str(),
            (unsigned long long)s.count,
            (long long)shown_min,
            avg,
            (long long)s.max_us,
            (long long)s.deadline_us,
            (unsigned long long)s.violations);
    }
    std::printf("======================\n\n");
}

uint64_t LatencyMonitor::violation_count(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = stages_.find(name);
    if (it == stages_.end()) return 0;
    return it->second.violations;
}
