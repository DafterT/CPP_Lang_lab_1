#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "avl_tree_map.h"

// ---------- Конфиг дампа латентностей (через переменные окружения) ----------
//
// BENCH_LAT_DIR       — каталог для файлов <tag>_N<...>.csv
// BENCH_SAMPLE_EVERY  — сэмплировать каждую k-ю вставку (1 = каждую)
//
struct LatDumpCfg {
    std::string dir;     // пусто -> не дампим
    int sample_every{1}; // 1 = каждая операция
    bool enabled() const { return !dir.empty() && sample_every > 0; }
};

// Инициализация конфигурации (ленивая, по первому вызову)
void InitLatCfgOnce();

// Доступ к глобальному (singleton) конфигу латентностей
const LatDumpCfg& LatCfg();

// ---------- Генераторы наборов ключей ----------
std::vector<int> MakeBalancedOrder(int n);             // медианная последовательность
std::vector<int> MakeRandomOrder(int n, uint32_t s);   // случайная перестановка
std::vector<int> MakeAscendingOrder(int n);            // 0..N-1

// ---------- Прогрев ----------
void Warmup(int N);  // лёгкий разовый прогрев кода/кэшей
void WarmFind(AvlTreeMap& dict, int N);
void WarmRemove(const std::vector<int>& build, const std::vector<int>& dels);

// ---------- Таймер TSC ----------
uint64_t read_tsc_cycles();  // rdtsc (x86) или наносекунды (fallback)

// ---------- Утилита дампа латентностей ----------
void DumpLatenciesCsv(const char* tag, int N, const std::vector<uint64_t>& lat);
