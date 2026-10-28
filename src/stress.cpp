/*
 * stress.cpp
 *
 * CPU, RAM, диск и мрежа стрес нишки, задаване на приоритет и affinity.
 * Всичко е Windows-специфично — директен WinAPI без абстракция.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h> // мрежови стрес — UDP сокети

#include <atomic>
#include <cstring> // memset
#include <thread>
#include <vector>

#pragma comment(lib, "ws2_32.lib") // MSVC: автоматично линкване на Winsock

#include "stress.h"

// ────────────────────────────────────────────────────────────
// Приоритет
// ────────────────────────────────────────────────────────────

/*
 * set_thread_priority()
 *
 * Windows дефинира 32 нива на приоритет (0–31).
 * Нивата 16–31 са Realtime диапазонът и изискват Admin права.
 *
 * SetPriorityClass задава класа на целия процес.
 * SetThreadPriority позиционира нишката в рамките на класа (±2).
 *
 * REALTIME_PRIORITY_CLASS + TIME_CRITICAL = ниво 26.
 * На това ниво нишката може да измести мишката, клавиатурата
 * и системни нишки. Ако програмата влезе в безкраен цикъл —
 * системата замръзва. Използвай само за кратко измерване.
 *
 * Без Admin права SetPriorityClass(REALTIME) мълчаливо се проваля
 * и процесът остава с HIGH_PRIORITY_CLASS.
 */
bool set_thread_priority(bool realtime)
{
	HANDLE hProc = GetCurrentProcess();
	HANDLE hThread = GetCurrentThread();

	DWORD want_class =
	    realtime ? REALTIME_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS;
	int want_thread =
	    realtime ? THREAD_PRIORITY_TIME_CRITICAL : THREAD_PRIORITY_NORMAL;

	SetPriorityClass(hProc, want_class);
	SetThreadPriority(hThread, want_thread);

	// Четем обратно: без Admin права REALTIME тихо става HIGH
	return GetPriorityClass(hProc) == want_class &&
	       GetThreadPriority(hThread) == want_thread;
}

/*
 * realtime_available()
 *
 * Проверява дали процесът наистина може да получи REALTIME приоритет.
 *
 * Без Admin права SetPriorityClass(REALTIME) връща успех, но Windows
 * тихо задава HIGH_PRIORITY_CLASS — върнатата стойност не казва нищо.
 * Затова задаваме REALTIME, четем обратно с GetPriorityClass и
 * възстановяваме първоначалния клас.
 */
bool realtime_available()
{
	HANDLE hProc = GetCurrentProcess();
	DWORD original = GetPriorityClass(hProc);

	SetPriorityClass(hProc, REALTIME_PRIORITY_CLASS);
	bool ok = GetPriorityClass(hProc) == REALTIME_PRIORITY_CLASS;

	SetPriorityClass(hProc, original);
	return ok;
}

// ────────────────────────────────────────────────────────────
// Affinity
// ────────────────────────────────────────────────────────────

/*
 * set_thread_affinity()
 *
 * SetThreadAffinityMask задава Hard Affinity — битова маска на
 * ядрата, на които нишката може да се изпълнява.
 * mask = 1 (бит 0) означава само Core 0.
 *
 * Ефект: елиминира latency от миграция между ядра и L1/L2
 * cache miss-ове след преместване. Планировчикът по подразбиране
 * използва Soft Affinity — опитва се да върне нишката на същото
 * ядро, но не е гарантирано при натоварване.
 */
void set_thread_affinity(int core_index)
{
	DWORD_PTR mask = static_cast<DWORD_PTR>(1) << core_index;
	SetThreadAffinityMask(GetCurrentThread(), mask);
}

// ────────────────────────────────────────────────────────────
// Стрес нишки
// ────────────────────────────────────────────────────────────

/*
 * cpu_worker()
 *
 * Безкрайна FPU математика → 100% натоварване на едно ядро.
 *
 * volatile предотвратява компилатора да оптимизира изчислението
 * като мъртъв код — без него целият цикъл може да изчезне.
 * Операцията x = x*x - x + 1.5 стресира FPU и е числено стабилна.
 */
static void cpu_worker(std::atomic<bool> &running)
{
	volatile double x = 1.000001;
	while (running.load(std::memory_order_relaxed)) {
		for (int i = 0; i < 50000; ++i)
			x = x * x - x + 1.5;
	}
}

/*
 * ram_worker()
 *
 * Непрекъснато VirtualAlloc → memset → VirtualFree.
 *
 * VirtualAlloc с MEM_COMMIT | MEM_RESERVE алоцира памет директно
 * от OS и изисква физически страници при всяко извикване.
 * За разлика от malloc(), не взима от вече заделен heap — всяка
 * итерация генерира нови Page Faults и натоварва VMM.
 *
 * memset е задължителен: без него Windows прави lazy allocation —
 * страниците съществуват виртуално, но нямат физически backing.
 * Едва при запис OS отделя реална RAM.
 */
static void ram_worker(std::atomic<bool> &running)
{
	const size_t BLOCK = 8 * 1024 * 1024; // 8 MB на итерация

	while (running.load(std::memory_order_relaxed)) {
		void *p = VirtualAlloc(nullptr, BLOCK, MEM_COMMIT | MEM_RESERVE,
				       PAGE_READWRITE);
		if (p) {
			memset(p, 0xCD, BLOCK);
			VirtualFree(p, 0, MEM_RELEASE);
		}
		Sleep(10); // 10 ms пауза — предотвратява OOM при бърза итерация
	}
}

/*
 * disk_worker()
 *
 * Непрекъснато записване и четене на временен файл.
 *
 * FILE_FLAG_NO_BUFFERING + FILE_FLAG_WRITE_THROUGH заобикалят
 * кеша на Windows I/O Manager — всяка операция достига физически
 * до диска. Това натоварва I/O подсистемата и Storage Driver Stack-а,
 * генерирайки прекъсвания, които планировчикът трябва да обработи.
 *
 * Ефектът върху jitter: всяко дисково прекъсване може временно
 * да отклони планировчика от измервателната нишка — видим spike
 * в резултатите при нормален приоритет.
 *
 * GetTempPath / GetTempFileName: стандартен WinAPI начин за
 * създаване на временен файл без хардкоднат път.
 */
static void disk_worker(std::atomic<bool> &running)
{
	const DWORD BUF_SIZE =
	    512 * 1024; // 512 KB на операция (кратно на сектор)
	char tmp_dir[MAX_PATH];
	char tmp_file[MAX_PATH];

	GetTempPathA(MAX_PATH, tmp_dir);
	GetTempFileNameA(tmp_dir, "rtb", 0, tmp_file);

	// Буфер, изравнен на 4096 байта — изискване на FILE_FLAG_NO_BUFFERING
	void *buf = VirtualAlloc(nullptr, BUF_SIZE, MEM_COMMIT | MEM_RESERVE,
				 PAGE_READWRITE);
	if (!buf)
		return;
	memset(buf, 0xAB, BUF_SIZE);

	while (running.load(std::memory_order_relaxed)) {
		// Запис
		HANDLE hf = CreateFileA(
		    tmp_file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
		    FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH, nullptr);
		if (hf != INVALID_HANDLE_VALUE) {
			DWORD written;
			WriteFile(hf, buf, BUF_SIZE, &written, nullptr);
			CloseHandle(hf);
		}

		// Четене
		hf =
		    CreateFileA(tmp_file, GENERIC_READ, 0, nullptr,
				OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);
		if (hf != INVALID_HANDLE_VALUE) {
			DWORD read;
			ReadFile(hf, buf, BUF_SIZE, &read, nullptr);
			CloseHandle(hf);
		}

		Sleep(20); // 20 ms пауза — предотвратява прекомерно износване
			   // на SSD
	}

	VirtualFree(buf, 0, MEM_RELEASE);
	DeleteFileA(tmp_file);
}

/*
 * network_worker()
 *
 * Непрекъснато изпращане на UDP пакети до localhost (127.0.0.1).
 *
 * Защо UDP, а не TCP?
 *   TCP изисква установена връзка и потвърждения — добавя overhead
 *   от TCP стека. UDP е по-директен: всеки sendto() минава през
 *   Winsock → NDIS → loopback драйвер и генерира мрежово прекъсване.
 *   Целта не е реален трафик, а активиране на Network Driver Stack-а
 *   и генериране на допълнителни прекъсвания за планировчика.
 *
 * WSAStartup / WSACleanup: задължителна инициализация на Winsock.
 *   Без нея всички socket операции връщат WSANOTINITIALISED.
 */
static void network_worker(std::atomic<bool> &running)
{
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return;

	SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (sock == INVALID_SOCKET) {
		WSACleanup();
		return;
	}

	sockaddr_in dest{};
	dest.sin_family = AF_INET;
	dest.sin_port = htons(19999); // произволен порт — никой не слуша
	dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1

	const char payload[512] = {}; // 512 байта нули

	while (running.load(std::memory_order_relaxed)) {
		sendto(sock, payload, sizeof(payload), 0,
		       reinterpret_cast<sockaddr *>(&dest), sizeof(dest));
		Sleep(5); // ~200 пакета/сек — достатъчно за активиране на
			  // мрежовия стек
	}

	closesocket(sock);
	WSACleanup();
}

// ────────────────────────────────────────────────────────────
// StressEngine
// ────────────────────────────────────────────────────────────

void StressEngine::start(int cpu_threads)
{
	if (cpu_threads <= 0) {
		SYSTEM_INFO si;
		GetSystemInfo(&si);
		// Оставяме Core 0 свободен за измервателната нишка
		cpu_threads = static_cast<int>(si.dwNumberOfProcessors) - 1;
		if (cpu_threads < 1)
			cpu_threads = 1;
	}

	running_.store(true);

	for (int i = 0; i < cpu_threads; ++i)
		threads_.emplace_back([this] { cpu_worker(running_); });

	threads_.emplace_back([this] { ram_worker(running_); });
	threads_.emplace_back([this] { disk_worker(running_); });
	threads_.emplace_back([this] { network_worker(running_); });

	Sleep(500); // Изчакай нишките да достигнат пълно натоварване
}

void StressEngine::stop()
{
	running_.store(false);
	for (auto &t : threads_)
		if (t.joinable())
			t.join();
	threads_.clear();
}
