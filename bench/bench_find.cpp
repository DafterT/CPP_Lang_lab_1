// bench_find.cpp
//
// Бенчмарки ПОИСКА (find) в AvlTreeMap по трём сценариям:
//  - BM_Find_Best     : лучший случай — дерево сбалансировано, ищем существующие ключи по возрастанию
//  - BM_Find_Average  : средний — дерево сбалансировано, ищем существующие ключи в случайном порядке
//  - BM_Find_Worst    : худший — дерево сбалансировано, ищем ОТСУТСТВУЮЩИЕ ключи (мимо дерева)
//
// ПАМЯТКА по запуску (как и для insert):
//   sudo cpupower frequency-set --governor performance
//   echo 1 | sudo tee /sys/devices/system/cpu/intel_pstate/no_turbo   # Intel: off Turbo
//   setarch $(uname -m) -R taskset -c 2 \
//     ./bench_find --benchmark_out=find.json --benchmark_out_format=json
//
// Для графиков — используем встроенные форматы Google Benchmark или CSV латентностей.
// Сборка: -O3 -g -fno-omit-frame-pointer (см. CMakeLists.txt)

#include <benchmark/benchmark.h>
#include <cstdint>
#include <string>
#include <vector>

#include "avl_tree_map.h"
#include "common_bench.h"

// ------------------------------ Базовый шаблон -------------------------------
//
// Во всех сценариях строим ДЕРЕВО ОДИН РАЗ (вне измерений) в почти
// сбалансированном виде (вставляем "медианы"). Измеряем только вызовы find().
//
template <typename QueryMaker>
static void BenchFindTemplate(benchmark::State& state,
                              QueryMaker&& make_queries,
                              const char* tag) {
    InitLatCfgOnce();

    const int N     = static_cast<int>(state.range(0));
    const uint32_t seed = 42;

    // Разовый прогрев (соберёт коды/разгонит аллокатор)
    Warmup(N);

    // 1) Готовим СБАЛАНСИРОВАННОЕ дерево (вне измерений)
    std::vector<int> build = MakeBalancedOrder(N);
    AvlTreeMap dict;
    std::string payload = "val";
    for (int k : build) {
        dict.insert(k, payload);
    }

    // 2) Готовим последовательность запросов (существующие/несуществующие — зависит от сценария)
    std::vector<int> queries = make_queries(N, seed);

    // 3) Опциональный сбор пер-операционных латентностей (TSC-циклы)
    const auto& cfg = LatCfg();
    std::vector<uint64_t> lat;
    if (cfg.enabled()) {
        lat.reserve((static_cast<int>(queries.size()) + cfg.sample_every - 1) / cfg.sample_every);
    }

    std::string out; out.reserve(16);
    for (auto _ : state) {
        // Подготовки внутри цикла не требуется — find() не мутирует дерево
        for (int q : queries) {
            uint64_t t0 = 0;
            const bool sample = cfg.enabled() && ((&q - queries.data()) % cfg.sample_every == 0);
            if (sample) t0 = read_tsc_cycles();

            bool ok = dict.find(q, out);

            if (sample) {
                const uint64_t t1 = read_tsc_cycles();
                lat.push_back(t1 - t0);
            }
            benchmark::DoNotOptimize(ok);
            benchmark::DoNotOptimize(out.data());
        }
        state.SetItemsProcessed(state.items_processed() + static_cast<long>(queries.size()));
        benchmark::ClobberMemory();
    }

    // Дамп латентностей в CSV — вне измеряемой секции.
    DumpLatenciesCsv(tag, N, lat);

    state.SetLabel(std::string("N=") + std::to_string(N));
}

// ----------------------------- Конкретные бенчи ------------------------------

// Лучший случай: ищем существующие ключи по возрастанию (предсказуемость ветвлений + локальность)
static void BM_Find_Best(benchmark::State& state) {
    BenchFindTemplate(state,
        [](int N, uint32_t /*seed*/) {
            return MakeAscendingOrder(N); // существующие, 0..N-1
        },
        "best");
}

// Средний случай: ищем существующие ключи в случайном порядке (хуже локальность/предсказуемость)
static void BM_Find_Average(benchmark::State& state) {
    BenchFindTemplate(state,
        [](int N, uint32_t seed) {
            return MakeRandomOrder(N, seed); // существующие, но перемешанные
        },
        "avg");
}

// Худший случай: ищем отсутствующие ключи (все мимо дерева), в случайном порядке
static void BM_Find_Worst(benchmark::State& state) {
    BenchFindTemplate(state,
        [](int N, uint32_t seed) {
            auto v = MakeRandomOrder(N, seed);
            for (int& x : v) x += N; // сдвигаем за пределы, чтобы точно не существовали
            return v;
        },
        "worst_absent");
}

// ------------------------- Регистрация и параметры ---------------------------

BENCHMARK(BM_Find_Best)   ->RangeMultiplier(2)->Range(1<<8, 1<<16);
BENCHMARK(BM_Find_Average)->RangeMultiplier(2)->Range(1<<8, 1<<16);
BENCHMARK(BM_Find_Worst)  ->RangeMultiplier(2)->Range(1<<8, 1<<16);
