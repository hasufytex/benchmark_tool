#pragma once
/*
 * timer.h — споделени типове и декларации
 */

#include <cstdint>
#include <vector>

struct JitterConfig {
	uint32_t period_ms = 1;	       // желан период (ms)
	int duration_s = 10;	       // продължителност на измерването (s)
	int warmup_cycles = 200;       // загряване (не влиза в статистиката)
	double violation_thr_ms = 5.0; // праг за нарушение (ms)
};

struct JitterResult {
	std::vector<double> samples_us;
	double min_us = 0;
	double max_us = 0;
	double avg_us = 0;
	double stddev_us = 0;
	double p99_us = 0;
	long violations = 0;
};

void timer_init();
void timer_cleanup();
JitterResult run_jitter_measurement(const JitterConfig &cfg);
