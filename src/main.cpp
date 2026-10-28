/*
 * main.cpp
 *
 * Оркестрира четирите тестови сценария и отпечатва сравнителната таблица.
 *
 * Компилиране (MinGW):
 *   g++ -O2 -std=c++17 timer.cpp stress.cpp stats.cpp main.cpp -o
 *   rt_benchmark.exe -lwinmm
 *
 * Компилиране (MSVC):
 *   cl /O2 /EHsc timer.cpp stress.cpp stats.cpp main.cpp /Fe:rt_benchmark.exe
 *   /link winmm.lib
 *
 * ВАЖНО: Стартирай като Администратор.
 *   Без Admin права SetPriorityClass(REALTIME) мълчаливо се проваля —
 *   Сценарий 3 и 4 ще работят с HIGH вместо REALTIME приоритет.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstdlib>

#include "stats.h"
#include "stress.h"
#include "timer.h"

// ────────────────────────────────────────────────────────────────────────────
// Изпълнение на един сценарий
// ────────────────────────────────────────────────────────────────────────────

static JitterResult run_scenario(const ScenarioInfo &info, StressEngine &engine)
{
	print_scenario_header(info);

	// Задай приоритет на измервателната нишка
	set_thread_priority(info.realtime);

	// Обвържи с Core 0 — елиминира migration overhead и cache miss-ове
	set_thread_affinity(0);

	if (info.stress) {
		printf("  Стартиране на стрес нишки...\n");
		engine.start(); // вградена 500 ms пауза за стабилизиране
	}

	printf("  Измерване за %d секунди...\n\n", info.duration_s);

	JitterConfig cfg;
	cfg.period_ms = info.period_ms;
	cfg.duration_s = info.duration_s;

	JitterResult result = run_jitter_measurement(cfg);

	if (info.stress)
		engine.stop();

	// Върни на нормален приоритет между сценариите
	set_thread_priority(false);

	print_jitter_stats(result);
	append_csv("jitter_results.csv", result, info);

	return result;
}

// ────────────────────────────────────────────────────────────────────────────
// main
// ────────────────────────────────────────────────────────────────────────────

int main(int argc, char *argv[])
{
	SetConsoleOutputCP(CP_UTF8);

	int duration_s = 10;
	if (argc >= 2) {
		duration_s = atoi(argv[1]);
		if (duration_s < 2)
			duration_s = 2;
		if (duration_s > 300)
			duration_s = 300;
	}

	printf(
	    "╔═══════════════════════════════════════════════════════════╗\n");
	printf(
	    "║       Windows Real-Time Jitter Benchmark v3.0             ║\n");
	printf(
	    "║   Авторски инструмент — Курсов проект, ВМУ 2026           ║\n");
	printf("╚═══════════════════════════════════════════════════════════╝\n"
	       "\n");

	SYSTEM_INFO si;
	GetSystemInfo(&si);
	printf("Система: %lu логически процесора(и)\n",
	       si.dwNumberOfProcessors);
	printf("Продължителност на сценарий: %d s\n", duration_s);
	printf("Резултатите се записват в: jitter_results.csv\n\n");

	if (!realtime_available())
		printf("ВНИМАНИЕ: REALTIME приоритет не е наличен — "
		       "стартирай като Администратор.\n"
		       "  Сценарий 3 и 4 ще работят с HIGH приоритет.\n\n");

	timer_init(); // timeBeginPeriod(1) — задължително преди измерването

	// ── Четири сценария
	// ──────────────────────────────────────────────────────
	//
	// Сценарий 1 — Baseline: нормален приоритет, без натоварване.
	//   "Идеалните" условия. Показва какво дава Windows без оптимизация.
	//
	// Сценарий 2 — Реален свят: нормален приоритет, с натоварване.
	//   Симулира типична работна станция с фонови процеси.
	//   Jitter рязко нараства — ключова точка за анализа в проекта.
	//
	// Сценарий 3 — Оптимизация: Realtime приоритет, без натоварване.
	//   Показва ефекта изолирано само от промяната на приоритета.
	//
	// Сценарий 4 — Пълна оптимизация: Realtime приоритет, с натоварване.
	//   Реалният soft real-time случай. Крайният извод на проекта
	//   идва от сравнението между Сценарий 2 и Сценарий 4.

	const ScenarioInfo scenarios[] = {
	    {"NORMAL, без натоварване", false, false, duration_s, 1},
	    {"NORMAL, с натоварване", false, true, duration_s, 1},
	    {"REALTIME, без натоварване", true, false, duration_s, 1},
	    {"REALTIME, с натоварване", true, true, duration_s, 1},
	};
	const int N = 4;

	JitterResult results[N];
	StressEngine engine;

	for (int i = 0; i < N; ++i)
		results[i] = run_scenario(scenarios[i], engine);

	// ── Финална сравнителна таблица
	// ──────────────────────────────────────────
	printf("\n\n  ══════════════════════════════════════════\n");
	printf("           СРАВНИТЕЛНА ТАБЛИЦА — РЕЗЮМЕ\n");
	printf("  ══════════════════════════════════════════\n");
	print_comparison_table(results, scenarios, N);

	printf("\nРезултатите са записани в jitter_results.csv\n");

	timer_cleanup(); // timeEndPeriod(1)

	printf("Натисни Enter за изход...\n");
	getchar();
	return 0;
}
