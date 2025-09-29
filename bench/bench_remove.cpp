// bench_remove.cpp
//
// Бенчмарки УДАЛЕНИЯ (remove) из AvlTreeMap по трём сценариям:
//  - BM_Remove_Best     : наилучший — строим дерево возрастающей вставкой,
//                         удаляем по убыванию (часто удаляются «крайние» листья).
//  - BM_Remove_Average  : средний — строим сбалансированно, удаляем в случайном порядке.
//  - BM_Remove_Worst    : наихудший — строим сбалансированно, удаляем «медианами»,
//                         т.е. последовательностью построения MakeBalancedOrder (часто бьём по корню/высоким узлам).
//
// ПАМЯТКА по запуску (фиксируем окружение, см. README/CMakeLists):
//   sudo cpupower frequency-set --governor performance
//   echo 1 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo
//   setarch $(uname -m) -R taskset -c 2 \
//     ./bench_remove --benchmark_min_time=2s --benchmark_repetitions=5 \
//     --benchmark_out=remove.json --benchmark_out_format=json
//
// Графики — в Python из JSON Google Benchmark.
// Сборка: -O3 -g -fno-omit-frame-pointer (см. CMakeLists.txt)

#include <benchmark/benchmark.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "avl_tree_map.h"
#include "common_bench.h"

// -----------------------------------------------------------------------------
// Шаблон бенчмарка удаления.
// build_order(n, seed)  — порядок ключей для ПОСТРОЕНИЯ дерева (вне измерения).
// remove_order(n, seed) — порядок ключей для УДАЛЕНИЯ (внутри измерения).
// label                 — пометка сценария для отчёта.
// -----------------------------------------------------------------------------
template <typename BuildOrderMaker, typename RemoveOrderMaker>
static void BenchRemoveTemplate(benchmark::State& state,
                                BuildOrderMaker&& build_order,
                                RemoveOrderMaker&& remove_order,
                                const char* label) {
    InitLatCfgOnce();

    const int N = static_cast<int>(state.range(0));
    const uint32_t seed = 42;

    // Разовый прогрев до измерений (стабилизируем коды, аллокатор, кэши).
    Warmup(N);

    // Последовательности ключей:
    const std::vector<int> build = build_order(N, seed);
    const std::vector<int> dels  = remove_order(N, seed);

    // Опциональный сбор пер-операционных латентностей (TSC-циклы).
    const auto& cfg = LatCfg();
    std::vector<uint64_t> lat;
    if (cfg.enabled()) {
        lat.reserve((N + cfg.sample_every - 1) / cfg.sample_every);
    }

    std::string payload = "val";

    for (auto _ : state) {
        // --- Подготовка дерева (вне измеряемой секции) ---
        state.PauseTiming();
        AvlTreeMap dict;
        for (int k : build) {
            // Заполняем дерево. Для удаления нам важно, чтобы все ключи были в дереве.
            // Используем insert (если ключи уникальны — будет true).
            dict.insert(k, payload);
        }
        state.ResumeTiming();

        // --- Измеряем только remove() ---
        for (int i = 0; i < N; ++i) {
            const int key = dels[i];

            uint64_t t0 = 0;
            const bool sample = cfg.enabled() && (i % cfg.sample_every == 0);
            if (sample) t0 = read_tsc_cycles();

            bool ok = dict.remove(key);

            if (sample) {
                const uint64_t t1 = read_tsc_cycles();
                lat.push_back(t1 - t0);
            }
            benchmark::DoNotOptimize(ok);
        }

        state.SetItemsProcessed(state.items_processed() + N);
        // Байт-контр: условно считаем, что "обработали" ключи (по 4 байта каждый).
        state.SetBytesProcessed(state.bytes_processed() + static_cast<int64_t>(N) * sizeof(int));

        benchmark::ClobberMemory();
    }

    // Дамп латентностей в CSV (если включено переменными окружения).
    DumpLatenciesCsv(label, N, lat);

    state.SetLabel(std::string(label) + " N=" + std::to_string(N));
}

// ----------------------------- Конкретные сценарии ---------------------------

// Best: строим возрастающей последовательностью (0..N-1),
//       удаляем в обратном порядке (N-1..0).
// Идея: часто удаляются «крайние» элементы, которые являются листьями,
//       что минимизирует глубину перестроений.
static void BM_Remove_Best(benchmark::State& state) {
    BenchRemoveTemplate(
        state,
        /* build */ [](int N, uint32_t /*seed*/) {
            return MakeAscendingOrder(N);
        },
        /* remove */ [](int N, uint32_t /*seed*/) {
            std::vector<int> v = MakeAscendingOrder(N);
            std::reverse(v.begin(), v.end());
            return v;
        },
        "Best(build asc, remove desc)"
    );
}

// Average: дерево построено сбалансированно, удаляем в случайном порядке.
// Это даёт «среднюю» локальность по путям и типичное количество ребалансов.
static void BM_Remove_Average(benchmark::State& state) {
    BenchRemoveTemplate(
        state,
        /* build */ [](int N, uint32_t /*seed*/) {
            return MakeBalancedOrder(N);
        },
        /* remove */ [](int N, uint32_t seed) {
            return MakeRandomOrder(N, seed);
        },
        "Average(build bal, remove rand)"
    );
}

// Worst: дерево построено сбалансированно, удаляем «медианами»
// (той же последовательностью, которой дерево строили бы медианами).
// Часто попадаем в корень/верхние уровни → больше перестроений и перемещений.
static void BM_Remove_Worst(benchmark::State& state) {
    BenchRemoveTemplate(
        state,
        /* build */ [](int N, uint32_t /*seed*/) {
            return MakeBalancedOrder(N);
        },
        /* remove */ [](int N, uint32_t /*seed*/) {
            return MakeBalancedOrder(N); // median-first удаление
        },
        "Worst(build bal, remove median-first)"
    );
}

// ------------------------- Регистрация и параметры ---------------------------

BENCHMARK(BM_Remove_Best)   ->RangeMultiplier(2)->Range(1<<8, 1<<16);
BENCHMARK(BM_Remove_Average)->RangeMultiplier(2)->Range(1<<8, 1<<16);
BENCHMARK(BM_Remove_Worst)  ->RangeMultiplier(2)->Range(1<<8, 1<<16);
