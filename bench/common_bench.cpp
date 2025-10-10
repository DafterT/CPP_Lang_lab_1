#include "common_bench.h"

#include <algorithm>
#include <benchmark/benchmark.h>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <numeric>
#include <random>
#include <string>

#include "avl_tree_map.h"

// ---------------- Конфиг латентностей ----------------

static LatDumpCfg g_lat_cfg;
static bool g_lat_inited = false;

void InitLatCfgOnce() {
    if (g_lat_inited) return;
    g_lat_inited = true;

    if (const char* d = std::getenv("BENCH_LAT_DIR")) {
        g_lat_cfg.dir = d;
    }
    if (const char* s = std::getenv("BENCH_SAMPLE_EVERY")) {
        int k = std::atoi(s);
        g_lat_cfg.sample_every = (k > 0 ? k : 1);
    }
}

const LatDumpCfg& LatCfg() {
    InitLatCfgOnce();
    return g_lat_cfg;
}

// ---------------- Генераторы ключей ------------------

static void GenBalancedRec(int lo, int hi, std::vector<int>& out) {
    if (lo > hi) return;
    int mid = lo + (hi - lo) / 2;
    out.push_back(mid);
    GenBalancedRec(lo, mid - 1, out);
    GenBalancedRec(mid + 1, hi, out);
}

std::vector<int> MakeBalancedOrder(int n) {
    std::vector<int> v;
    v.reserve(n);
    GenBalancedRec(0, n - 1, v);
    return v;
}

std::vector<int> MakeRandomOrder(int n, uint32_t seed) {
    std::vector<int> v(n);
    std::iota(v.begin(), v.end(), 0);
    std::mt19937 rng(seed);
    std::shuffle(v.begin(), v.end(), rng);
    return v;
}

std::vector<int> MakeAscendingOrder(int n) {
    std::vector<int> v(n);
    std::iota(v.begin(), v.end(), 0);
    return v;
}

// ---------------- Прогрев ----------------------------

void Warmup(int N) {
    AvlTreeMap t;
    std::string warm = "warm";
    for (int i = 0; i < N; ++i) {
        t.insert(i, warm);
    }
    benchmark::DoNotOptimize(t);
    benchmark::ClobberMemory();
}

// Прогрев поиска: N последовательных find(0..N-1).
void WarmFind(AvlTreeMap& dict, int N) {
    std::string tmp;
    tmp.reserve(16);
    for (int i = 0; i < N; ++i) {
        bool ok = dict.find(i, tmp);
        benchmark::DoNotOptimize(ok);
        benchmark::DoNotOptimize(tmp.data());
    }
    benchmark::ClobberMemory();
}

void WarmRemove(const std::vector<int>& build,
                              const std::vector<int>& dels) {
    const int N = static_cast<int>(dels.size());
    AvlTreeMap tmp;

    // локальный маленький payload, лишь бы insert прошёл
    std::string payload(16, 'x');

    for (int k : build) {
        tmp.insert(k, payload);
    }
    for (int i = 0; i < N; ++i) {
        bool ok = tmp.remove(dels[i]);
        benchmark::DoNotOptimize(ok);
    }
    benchmark::ClobberMemory();
}


// ---------------- Таймер TSC -------------------------

uint64_t read_tsc_cycles() {
#if defined(__x86_64__) || defined(__i386__)
    unsigned lo = 0, hi = 0;
    // Сериализация перед чтением TSC: lfence; rdtsc
    asm volatile("lfence; rdtsc" : "=a"(lo), "=d"(hi) :: "memory");
    return (uint64_t(hi) << 32) | lo;
#else
    // Fallback: наносекунды (единицы отличаются от «тактов»)
    using namespace std::chrono;
    return (uint64_t)duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
#endif
}

// ---------------- Дамп CSV ---------------------------

void DumpLatenciesCsv(const char* tag, int N, const std::vector<uint64_t>& lat) {
    const LatDumpCfg& cfg = LatCfg();
    if (!cfg.enabled() || lat.empty()) return;

    std::string fname = cfg.dir + "/" + std::string(tag) + "_N" + std::to_string(N) + ".csv";
    std::ofstream out(fname);
    if (!out) return;

    for (uint64_t v : lat) out << v << "\n";  // одна колонка: TSC-циклы (или fallback-«тики»)
}
