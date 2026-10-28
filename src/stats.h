#pragma once
/*
 * stats.h
 */

#include "timer.h"

struct ScenarioInfo {
	const char *name;
	bool realtime;
	bool stress;
	int duration_s;
	int period_ms;
};

void print_scenario_header(const ScenarioInfo &s);
void print_jitter_stats(const JitterResult &r);
void append_csv(const char *path, const JitterResult &r, const ScenarioInfo &s);
void print_comparison_table(const JitterResult *results,
			    const ScenarioInfo *infos, int count);
