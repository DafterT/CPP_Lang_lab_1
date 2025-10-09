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
    state.PauseTiming();
    InitLatCfgOnce();

    const int N = static_cast<int>(state.range(0));
    const int payload_len = 16;              
    const uint32_t seed = 42;              
    std::string payload(payload_len, 'x'); 

    std::vector<int> keys = make_keys(N, seed);

    Warmup(N);

    const auto& cfg = LatCfg();
    std::vector<uint64_t> lat;
    if (cfg.enabled()) {
        lat.reserve((N + cfg.sample_every - 1) / cfg.sample_every);
    }

    for (auto _ : state) {
        AvlTreeMap dict;

        state.ResumeTiming();
        for (int i = 0; i < N; ++i) {
            uint64_t t0 = 0;
            const bool sample = cfg.enabled() && (i % cfg.sample_every == 0);
            if (sample) t0 = read_tsc_cycles();

            bool ok = dict.insert(keys[i], payload);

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
    state.SetBytesProcessed(static_cast<int64_t>(N) * (sizeof(int) + payload.size()) * state.iterations());

    state.SetComplexityN(N);
    DumpLatenciesCsv(tag, N, lat);

    state.SetLabel(std::string("N=") + std::to_string(N));
}

// ----------------------------- Конкретные бенчи ------------------------------

static void BM_Insert_Best(benchmark::State& state) {
    BenchInsertTemplate(state,
        [](int n, uint32_t) { return MakeBalancedOrder(n); },
        "best");
}

static void BM_Insert_Average(benchmark::State& state) {
    BenchInsertTemplate(state,
        [](int n, uint32_t seed) { return MakeRandomOrder(n, seed); },
        "avg");
}

static void BM_Insert_Worst(benchmark::State& state) {
    BenchInsertTemplate(state,
        [](int n, uint32_t) { return MakeAscendingOrder(n); },
        "worst");
}

// ------------------------- Регистрация и параметры ---------------------------

BENCHMARK(BM_Insert_Best)   ->RangeMultiplier(2)->Range(1<<8, 1<<16)->Complexity();
BENCHMARK(BM_Insert_Average)->RangeMultiplier(2)->Range(1<<8, 1<<16)->Complexity();
BENCHMARK(BM_Insert_Worst)  ->RangeMultiplier(2)->Range(1<<8, 1<<16)->Complexity();
