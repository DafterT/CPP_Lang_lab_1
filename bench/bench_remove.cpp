#include <benchmark/benchmark.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "avl_tree_map.h"
#include "common_bench.h"

// ------------------------------ Базовый шаблон -------------------------------

template <typename BuildOrderMaker, typename RemoveOrderMaker>
static void BenchRemoveTemplate(benchmark::State& state,
                                BuildOrderMaker&& build_order,
                                RemoveOrderMaker&& remove_order,
                                const char* label) {
    state.PauseTiming();
    InitLatCfgOnce();

    const int N = static_cast<int>(state.range(0));
    const uint32_t seed = 42;

    Warmup(N);

    const std::vector<int> build = build_order(N, seed);
    const std::vector<int> dels  = remove_order(N, seed);

    const auto& cfg = LatCfg();
    std::vector<uint64_t> lat;
    if (cfg.enabled()) {
        lat.reserve((N + cfg.sample_every - 1) / cfg.sample_every);
    }

    const int payload_len = 16;
    std::string payload(payload_len, 'x');

    for (auto _ : state) {
        AvlTreeMap dict;
        for (int k : build) {
            dict.insert(k, payload);
        }

        state.ResumeTiming();
        for (int i = 0; i < N; ++i) {
            const int key = dels[i];

            uint64_t t0 = 0;
            const bool sample = cfg.enabled() && (i % cfg.sample_every == 0);
            if (sample) t0 = read_tsc_cycles();

            bool ok = dict.remove(key);

            if (sample) {
                const uint64_t t1 = read_tsc_cycles();
                state.PauseTiming();        
                lat.push_back(t1 - t0);
                state.ResumeTiming();
            }
            benchmark::DoNotOptimize(ok);
        }

        state.PauseTiming();
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(N) * state.iterations());
    state.SetBytesProcessed(static_cast<int64_t>(N) * sizeof(int) * state.iterations());

    state.SetComplexityN(N);
    DumpLatenciesCsv(label, N, lat);

    state.SetLabel(std::string(label) + " N=" + std::to_string(N));
}

// ----------------------------- Конкретные бенчи ---------------------------

static void BM_Remove_Average(benchmark::State& state) {
    BenchRemoveTemplate(
        state,
        /* build */ [](int N, uint32_t /*seed*/) {
            return MakeBalancedOrder(N);
        },
        /* remove */ [](int N, uint32_t seed) {
            return MakeRandomOrder(N, seed);
        },
        "Average"
    );
}

// ------------------------- Регистрация и параметры ---------------------------

BENCHMARK(BM_Remove_Average)->RangeMultiplier(2)->Range(1<<8, 1<<16)->Complexity();
