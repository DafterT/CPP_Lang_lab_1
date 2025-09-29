// bench_insert.cpp
//
// Бенчмарки вставки AvlTreeMap по трём сценариям:
//  - BM_Insert_Best     : наилучший (сбалансированный) порядок вставки
//  - BM_Insert_Average  : средний (случайная перестановка)
//  - BM_Insert_Worst    : наихудший (монотонно возрастающий)
//
// ПАМЯТКА по запуску:
//   sudo cpupower frequency-set --governor performance
//   echo 1 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo   # Intel: off Turbo
//   setarch $(uname -m) -R taskset -c 2 \
//     ./bench_insert --benchmark_out=bench.json --benchmark_out_format=json
//
// Графики — в Python из JSON GB (или консольного вывода).
// Сборка: -O3 -g -fno-omit-frame-pointer (см. CMakeLists.txt)

#include <benchmark/benchmark.h>
#include <cstdint>
#include <string>
#include <vector>

#include "avl_tree_map.h"
#include "common_bench.h"

// ------------------------------ Базовый шаблон -------------------------------

template <typename KeySeqMaker>
static void BenchInsertTemplate(benchmark::State& state,
                                KeySeqMaker&& make_keys,
                                const char* tag) {
    InitLatCfgOnce();

    const int N = static_cast<int>(state.range(0));
    const int payload_len = 16;              // фиксированный размер значения
    const uint32_t seed = 42;                // фиксируем seed для воспроизводимости
    std::string payload(payload_len, 'x');   // один и тот же payload (копия попадёт в узел)

    // Генерим последовательность ключей ЗАРАНЕЕ, вне измеряемой секции.
    std::vector<int> keys = make_keys(N, seed);

    // Разовый прогрев — перед измерениями.
    Warmup(N);

    // Опциональный сбор пер-операционных латентностей (TSC-циклы).
    const auto& cfg = LatCfg();
    std::vector<uint64_t> lat;
    if (cfg.enabled()) {
        lat.reserve((N + cfg.sample_every - 1) / cfg.sample_every);
    }

    for (auto _ : state) {
        state.PauseTiming();
        AvlTreeMap dict;
        int lidx = 0;
        lat.clear();
        state.ResumeTiming();

        // Измеряем ВСТАВКУ всех N ключей.
        for (int i = 0; i < N; ++i) {
            uint64_t t0 = 0;
            const bool sample = cfg.enabled() && (i % cfg.sample_every == 0);
            if (sample) t0 = read_tsc_cycles();

            bool ok = dict.insert(keys[i], payload);

            if (sample) {
                const uint64_t t1 = read_tsc_cycles();
                if (!lat.empty() || (int)lat.capacity() > 0) {
                    lat.push_back(t1 - t0);
                    ++lidx;
                }
            }
            benchmark::DoNotOptimize(ok);
        }

        state.SetItemsProcessed(state.items_processed() + N);
        state.SetBytesProcessed(state.bytes_processed() +
                                static_cast<int64_t>(N) * (sizeof(int) + payload.size()));
        benchmark::ClobberMemory();
    }

    // Дамп латентностей в CSV — вне измеряемой секции.
    DumpLatenciesCsv(tag, N, lat);

    state.SetLabel(std::string("N=") + std::to_string(N));
}

// ----------------------------- Конкретные бенчи ------------------------------

static void BM_Insert_Best(benchmark::State& state) {
    BenchInsertTemplate(state,
        [](int n, uint32_t /*seed*/) { return MakeBalancedOrder(n); },
        "best");
}

static void BM_Insert_Average(benchmark::State& state) {
    BenchInsertTemplate(state,
        [](int n, uint32_t seed) { return MakeRandomOrder(n, seed); },
        "avg");
}

static void BM_Insert_Worst(benchmark::State& state) {
    BenchInsertTemplate(state,
        [](int n, uint32_t /*seed*/) { return MakeAscendingOrder(n); },
        "worst");
}

// ------------------------- Регистрация и параметры ---------------------------

BENCHMARK(BM_Insert_Best)   ->RangeMultiplier(2)->Range(1<<8, 1<<16);
BENCHMARK(BM_Insert_Average)->RangeMultiplier(2)->Range(1<<8, 1<<16);
BENCHMARK(BM_Insert_Worst)  ->RangeMultiplier(2)->Range(1<<8, 1<<16);
