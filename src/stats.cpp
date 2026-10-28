/*
 * stats.cpp
 *
 * Форматиране на резултатите и запис в CSV.
 * Без Windows-специфичен код — само стандартен C++.
 */
#include "stats.h"
#include <cstdio>

// ────────────────────────────────────────────────────────────
// Вътрешни помощни функции
// ────────────────────────────────────────────────────────────

/*
 * evaluate()
 *
 * Текстова оценка на резултата базирана на 99-тия перцентил (P99).
 * Използваме P99, а не максимума, защото максималната стойност
 * може да е единичен outlier — P99 е по-представителен за
 * реалното поведение на системата.
 *
 * Прагове за soft real-time приложения:
 *   < 500 μs  — приемливо за индустриален контрол и измервания
 *   < 2000 μs — приемливо за аудио/видео обработка
 *   < 10 ms   — гранично, само с допълнителна оптимизация
 *   > 10 ms   — неприемливо за всякакви RT изисквания
 */
static const char *evaluate(double p99_us)
{
	if (p99_us < 500)
		return "ОТЛИЧНО   — soft real-time приемливо";
	if (p99_us < 2000)
		return "ПРИЕМЛИВО — аудио/видео с правилна конфигурация";
	if (p99_us < 10000)
		return "ГРАНИЧНО  — изисква допълнителна оптимизация";
	return "НЕПРИЕМЛИВО — Windows не гарантира тази латентност";
}

// ────────────────────────────────────────────────────────────
// Публични функции
// ────────────────────────────────────────────────────────────

void print_scenario_header(const ScenarioInfo &s)
{
	printf(
	    "\n═══════════════════════════════════════════════════════════\n");
	printf("  СЦЕНАРИЙ   : %s\n", s.name);
	printf("  Приоритет  : %s\n",
	       s.realtime ? "REALTIME (ниво 26)" : "NORMAL (ниво 8)");
	printf("  Натоварване: %s\n",
	       s.stress ? "CPU + RAM стрес нишки" : "без натоварване");
	printf("  Период     : %d ms  |  Времетраене: %d s\n", s.period_ms,
	       s.duration_s);
	printf("═══════════════════════════════════════════════════════════\n");
}

void print_jitter_stats(const JitterResult &r)
{
	printf("  Измервания      : %zu\n", r.samples_us.size());
	printf("  Мин. jitter     : %7.1f μs\n", r.min_us);
	printf("  Средно          : %7.1f μs\n", r.avg_us);
	printf("  Макс. jitter    : %7.1f μs  (%5.2f ms)\n", r.max_us,
	       r.max_us / 1000.0);
	printf("  Стд. отклонение : %7.1f μs\n", r.stddev_us);
	printf("  99-ти перцентил : %7.1f μs  (%5.2f ms)\n", r.p99_us,
	       r.p99_us / 1000.0);
	printf("  Нарушения (>5ms): %ld\n", r.violations);
	printf("\n  Оценка: %s\n", evaluate(r.p99_us));
	printf("═══════════════════════════════════════════════════════════\n");
}

void append_csv(const char *path, const JitterResult &r, const ScenarioInfo &s)
{
	FILE *f = fopen(path, "a");
	if (!f)
		return;

	fseek(f, 0, SEEK_END);
	if (ftell(f) == 0)
		fprintf(f, "scenario,priority,stress,period_ms,"
			   "min_us,avg_us,max_us,stddev_us,p99_us,violations,"
			   "samples\n");

	// Имената на сценариите съдържат запетаи — затова са в кавички
	fprintf(f, "\"%s\",%s,%s,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%ld,%zu\n", s.name,
		s.realtime ? "REALTIME" : "NORMAL", s.stress ? "YES" : "NO",
		s.period_ms, r.min_us, r.avg_us, r.max_us, r.stddev_us,
		r.p99_us, r.violations, r.samples_us.size());

	fclose(f);
}

// Брой видими characters в UTF-8 string (брой стартови байтове)
static int utf8_visible_len(const char *s)
{
	int n = 0;
	while (*s) {
		unsigned char c = static_cast<unsigned char>(*s);
		// Continuation байтовете са 10xxxxxx — не ги броим
		if ((c & 0xC0) != 0x80)
			++n;
		++s;
	}
	return n;
}

void print_comparison_table(const JitterResult *results,
			    const ScenarioInfo *infos, int count)
{
	const int NAME_W = 30; // ширина на колоната "Сценарий" в characters

	printf("\n┌");
	for (int i = 0; i < NAME_W + 2; ++i)
		printf("─");
	printf("┬──────────┬──────────┬──────────┬───────────┐\n");

	// Header ред 1
	printf("│ Сценарий");
	for (int i = 0; i < NAME_W - 8; ++i)
		printf(" ");
	printf(" │ Средно   │ P99      │ Макс.    │ Нарушения │\n");

	// Header ред 2
	printf("│");
	for (int i = 0; i < NAME_W + 2; ++i)
		printf(" ");
	printf("│   (μs)   │   (ms)   │   (ms)   │  (>5 ms)  │\n");

	// Разделител
	printf("├");
	for (int i = 0; i < NAME_W + 2; ++i)
		printf("─");
	printf("┼──────────┼──────────┼──────────┼───────────┤\n");

	// Редове с данни
	for (int i = 0; i < count; ++i) {
		int vis = utf8_visible_len(infos[i].name);
		int pad = NAME_W - vis;
		if (pad < 0)
			pad = 0;

		printf("│ %s", infos[i].name);
		for (int j = 0; j < pad; ++j)
			printf(" ");
		printf(" │ %8.1f │ %8.2f │ %8.2f │ %9ld │\n", results[i].avg_us,
		       results[i].p99_us / 1000.0, results[i].max_us / 1000.0,
		       results[i].violations);
	}

	// Долна линия
	printf("└");
	for (int i = 0; i < NAME_W + 2; ++i)
		printf("─");
	printf("┴──────────┴──────────┴──────────┴───────────┘\n");
	printf("\nP99 = 99-ти перцентил. Приемливо за soft real-time: P99 < 2 "
	       "ms.\n");
}
