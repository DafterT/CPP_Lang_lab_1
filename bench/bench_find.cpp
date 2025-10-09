#include <benchmark/benchmark.h>
#include <cstdint>
#include <string>
#include <vector>

#include "avl_tree_map.h"
#include "common_bench.h"

// ------------------------------ Базовый шаблон -------------------------------

template <typename QueryMaker>
static void BenchFindTemplate(benchmark::State& state,
                              QueryMaker&& make_queries,
                              const char* tag) {
    state.PauseTiming();
    InitLatCfgOnce();

    const int N = static_cast<int>(state.range(0));
    const uint32_t seed = 42;

    Warmup(N);

    std::vector<int> build = MakeBalancedOrder(N);
    AvlTreeMap dict;
    const int payload_len = 16;
    std::string payload(payload_len, 'x');
    for (int k : build) {
        dict.insert(k, payload);
    }

    std::vector<int> queries = make_queries(N, seed);

    const auto& cfg = LatCfg();
    std::vector<uint64_t> lat;
    if (cfg.enabled()) {
        lat.reserve((static_cast<int>(queries.size()) + cfg.sample_every - 1) / cfg.sample_every);
    }

    std::string out; 
    out.reserve(payload_len);

    for (auto _ : state) {
        state.ResumeTiming();
        for (size_t i = 0; i < queries.size(); ++i) {
            const int q = queries[i];

            uint64_t t0 = 0;
            const bool sample = cfg.enabled() && (i % cfg.sample_every == 0);
            if (sample) t0 = read_tsc_cycles();

            bool ok = dict.find(q, out);

            if (sample) {
                const uint64_t t1 = read_tsc_cycles();
                state.PauseTiming();         
                lat.push_back(t1 - t0);
                state.ResumeTiming();
            }

            benchmark::DoNotOptimize(ok);
            benchmark::DoNotOptimize(out.data());
        }
        state.PauseTiming();
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(N) * state.iterations());
    state.SetBytesProcessed(static_cast<int64_t>(N) * sizeof(int) * state.iterations());

    state.SetComplexityN(N);

    DumpLatenciesCsv(tag, N, lat);

    state.SetLabel(std::string("N=") + std::to_string(N));
}

// ----------------------------- Конкретные бенчи ------------------------------
static void BM_Find_Average(benchmark::State& state) {
    BenchFindTemplate(state,
        [](int N, uint32_t seed) {
            return MakeRandomOrder(N, seed);
        },
        "Average");
}

// ------------------------- Регистрация и параметры ---------------------------

BENCHMARK(BM_Find_Average)->RangeMultiplier(2)->Range(1<<8, 1<<16)->Complexity();
