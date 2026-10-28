#pragma once
/*
 * stress.h
 */

#include <atomic>
#include <thread>
#include <vector>

bool set_thread_priority(bool realtime);
bool realtime_available();
void set_thread_affinity(int core_index);

class StressEngine
{
      public:
	void start(int cpu_threads = 0);
	void stop();

      private:
	std::atomic<bool> running_{false};
	std::vector<std::thread> threads_;
};
