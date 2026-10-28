/*
 * timer.cpp
 *
 * Таймер с висока резолюция и измерване на jitter.
 *
 * Компилиране (MinGW):
 *   g++ -O2 -std=c++17 timer.cpp stress.cpp stats.cpp main.cpp -o
 * rt_benchmark.exe -lwinmm
 *
 * Компилиране (MSVC):
 *   cl /O2 /EHsc timer.cpp stress.cpp stats.cpp main.cpp /Fe:rt_benchmark.exe
 * /link winmm.lib
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

#include "timer.h"

// ────────────────────────────────────────────────────────────
// Таймерна резолюция
// ────────────────────────────────────────────────────────────

void timer_init()
{
	/*
	 * По подразбиране Windows мултимедийният таймер има резолюция ~15.6 ms.
	 * timeBeginPeriod(1) я намалява до ~1 ms.
	 *
	 * Без това извикване Sleep(1) спи ~15 ms и всички измервания
	 * с период под 20 ms са безсмислени.
	 *
	 * Страничен ефект: предотвратява дълбок C-state sleep на CPU между
	 * прекъсванията на таймера — леко увеличава енергопотреблението.
	 */
	timeBeginPeriod(1);
}

void timer_cleanup()
{
	timeEndPeriod(1); // Винаги двойка с timeBeginPeriod
}

// ────────────────────────────────────────────────────────────
// Прецизно четене на времето
// ────────────────────────────────────────────────────────────

/*
 * now_us() — текущо време в микросекунди.
 *
 * QueryPerformanceCounter е препоръчаният от Microsoft начин за
 * измерване на кратки интервали. Обвързан е с хардуерния TSC
 * (Time Stamp Counter) и има резолюция под 1 μs на модерен хардуер.
 *
 * QueryPerformanceFrequency се кешира при първо извикване —
 * честотата не се променя по време на изпълнение.
 */
static double now_us()
{
	static LARGE_INTEGER freq = []() {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		return f;
	}();

	LARGE_INTEGER cnt;
	QueryPerformanceCounter(&cnt);
	return static_cast<double>(cnt.QuadPart) * 1e6 /
	       static_cast<double>(freq.QuadPart);
}

// ────────────────────────────────────────────────────────────
// Измерване на jitter
// ────────────────────────────────────────────────────────────

/*
 * run_jitter_measurement()
 *
 * Изпълнява периодична задача и записва отклонението от идеалния
 * момент на събуждане при всяка итерация.
 *
 * Защо busy-wait, а не Sleep()?
 *   Sleep() предава управлението на планировчика. Когато периодът
 *   изтече, нишката влиза в Ready опашката и чака следващия quantum.
 *   Това добавя непредсказуемо закъснение — точно jitter-ът, който
 *   искаме да измерим.
 *   Busy-wait държи нишката в Running и проверява таймера непрекъснато.
 *   Цената е 100% CPU на едно ядро. В реална RTOS busy-wait е
 *   стандартна практика за прецизни периодични задачи.
 *
 * Важно: next += period, НЕ next = now() + period.
 *   Ако използваме now(), натрупваме грешката — задачата постепенно
 *   изостава. С += period грешката се самокоригира при следващото
 *   събуждане.
 */
JitterResult run_jitter_measurement(const JitterConfig &cfg)
{
	const double period_us = cfg.period_ms * 1000.0;
	const long total_cycles =
	    static_cast<long>(cfg.duration_s * 1000.0 / cfg.period_ms);
	const double violation_us = cfg.violation_thr_ms * 1000.0;

	std::vector<double> samples;
	samples.reserve(total_cycles);

	// Загряване: изхвърляме първите цикли заради branch predictor miss-ове
	// и OS scheduling jitter при стартиране на нишката.
	{
		double next = now_us() + period_us;
		for (int i = 0; i < cfg.warmup_cycles; ++i) {
			while (now_us() < next) {
			}
			next += period_us;
		}
	}

	// Основно измерване
	{
		double next = now_us() + period_us;
		for (long i = 0; i < total_cycles; ++i) {
			while (now_us() < next) {
			} // busy-wait
			double error = now_us() - next;
			if (error < 0.0)
				error = -error;
			samples.push_back(error);
			next += period_us;
		}
	}

	// Статистика
	JitterResult r{};
	r.samples_us = samples;
	long n = static_cast<long>(samples.size());

	r.min_us = *std::min_element(samples.begin(), samples.end());
	r.max_us = *std::max_element(samples.begin(), samples.end());
	r.avg_us = std::accumulate(samples.begin(), samples.end(), 0.0) / n;

	double sq = 0.0;
	for (double v : samples)
		sq += (v - r.avg_us) * (v - r.avg_us);
	r.stddev_us = std::sqrt(sq / n);

	std::vector<double> sorted = samples;
	std::sort(sorted.begin(), sorted.end());
	r.p99_us = sorted[static_cast<size_t>(n * 0.99)];

	for (double v : samples)
		if (v > violation_us)
			++r.violations;

	return r;
}
