#include "LatencyMonitor.h"

#include <cassert>
#include <cstdio>

// ---------------------------------------------------------------------------
// Unit tests for LatencyMonitor deadline violation detection.
// No external testing framework — uses assert() and manual pass messages.
// ---------------------------------------------------------------------------

// A timing that exceeds the deadline must be flagged.
static void test_violation_detected() {
    LatencyMonitor mon;
    mon.register_stage("s", 500);   // 500 us deadline

    mon.record("s", 300);           // within — no violation
    assert(mon.violation_count("s") == 0);

    mon.record("s", 501);           // over by 1 us — violation
    assert(mon.violation_count("s") == 1);

    std::printf("[PASS] violation_detected\n");
}

// Timings at or below the deadline must not increment the counter.
static void test_no_false_positives() {
    LatencyMonitor mon;
    mon.register_stage("s", 10'000);   // 10 ms deadline

    for (int i = 0; i < 50; ++i)
        mon.record("s", 9'999);         // all within

    assert(mon.violation_count("s") == 0);

    // Exactly at deadline is NOT a violation (> not >=).
    mon.record("s", 10'000);
    assert(mon.violation_count("s") == 0);

    std::printf("[PASS] no_false_positives\n");
}

// Each individual over-deadline recording increments the counter.
static void test_multiple_violations_counted() {
    LatencyMonitor mon;
    mon.register_stage("s", 1'000);   // 1 ms deadline

    mon.record("s",   500);   // OK
    mon.record("s", 2'000);   // violation #1
    mon.record("s", 3'000);   // violation #2
    mon.record("s",   800);   // OK
    mon.record("s", 1'500);   // violation #3

    assert(mon.violation_count("s") == 3);
    std::printf("[PASS] multiple_violations_counted\n");
}

// Querying an unknown stage must return 0 without crashing.
static void test_unknown_stage_returns_zero() {
    LatencyMonitor mon;
    assert(mon.violation_count("nonexistent") == 0);
    std::printf("[PASS] unknown_stage_returns_zero\n");
}

// Violations are counted independently per stage.
static void test_independent_stages() {
    LatencyMonitor mon;
    mon.register_stage("fast", 1'000);
    mon.register_stage("slow", 50'000);

    mon.record("fast", 2'000);   // violation in fast
    mon.record("slow", 2'000);   // OK for slow

    assert(mon.violation_count("fast") == 1);
    assert(mon.violation_count("slow") == 0);
    std::printf("[PASS] independent_stages\n");
}

int main() {
    std::printf("=== Deadline Violation Tests ===\n");

    test_violation_detected();
    test_no_false_positives();
    test_multiple_violations_counted();
    test_unknown_stage_returns_zero();
    test_independent_stages();

    std::printf("\nAll tests passed.\n");
    return 0;
}
