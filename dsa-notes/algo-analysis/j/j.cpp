#ifndef ALGO_ANALYSIS_J_CPP
#define ALGO_ANALYSIS_J_CPP

#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <functional>
#include <queue>
#include <set>
#include <map>
#include <chrono>
#include <random>
#include <climits>
using namespace std;

// =============================================================
// J. ИНСТРУМЕНТЫ АНАЛИЗА
// =============================================================
// Зеркало md: A. Бенчмарк-харнесс (прогрев, повторы, медиана, разрешение
// таймера) → B. Счётчик операций (instrumented-структуры, сверка с теорией,
// ограничения) → C. Профилировочный каркас (RAII-секции, накопительная
// статистика) → D. Статистика замеров (медиана, перцентили, cv) → E. Сравнение
// реализаций (A/B, таблица роста, crossover, эмпирическая степень).
// AnalysisTools наследует OlympiadTechniques (i.cpp) — измерительный слой
// ветки: превращает оценки из i в проверяемые числа. Самостоятельная
// реализация (по мотивам e.md A.1/A.3 и B.2 — там одна функция без
// реппов/медианы); имя benchmark_median не скрывает benchmark из e.cpp A.1.
// Недетерминированы только замеры времени; счётчики и таблицы роста на
// счётчике детерминированы — для них даны точные ожидания. main — при сборке
// файла как корня (__INCLUDE_LEVEL__ == 0) или с -DALGO_ANALYSIS_J_MAIN;
// при include из k.cpp уровень 1, main нет.

#if defined(__INCLUDE_LEVEL__) && __INCLUDE_LEVEL__ == 0
#ifndef ALGO_ANALYSIS_J_MAIN
#define ALGO_ANALYSIS_J_MAIN
#endif
#endif

#ifndef INSIDE_ALGO_ANALYSIS_J
#define INSIDE_ALGO_ANALYSIS_J
#include "../i/i.cpp"
#endif

struct AnalysisTools : OlympiadTechniques {

// ===== A. БЕНЧМАРК-ХАРНЕСС =====

// --- A.1. Результат замера: центр и хвост распределения ---
struct BenchResult { double median_us, mean_us, min_us, p90_us, p99_us, stddev_us; int reps; };

// --- A.2. Перцентиль: индекс ⌈p/100·m⌉−1 с зажимом в границы ---
// Соглашение фиксировано и не меняется между замерами.
double percentile_sorted(const vector<double>& s, double p) {
    int m = (int)s.size();
    if (m == 0) return 0.0;
    int idx = (int)ceil(p / 100.0 * m) - 1;
    return s[max(0, min(idx, m - 1))];
}

// --- A.3. benchmark_median: прогрев + повторы + медиана ---
// func(n) вызывается warmup раз (результаты выбрасываются: холодный кэш, TLB,
// ленивая загрузка страниц), затем reps раз с замером.
BenchResult benchmark_median(function<void(int)> func, int n, int reps = 15, int warmup = 3) {
    for (int i = 0; i < warmup; i++) func(n);
    vector<double> times(reps);
    for (int i = 0; i < reps; i++) {
        auto t0 = chrono::steady_clock::now();
        func(n);
        times[i] = chrono::duration<double, micro>(chrono::steady_clock::now() - t0).count();
    }
    vector<double> s = times; sort(s.begin(), s.end());
    BenchResult r{}; r.reps = reps;
    r.min_us = s.front(); r.p90_us = percentile_sorted(s, 90); r.p99_us = percentile_sorted(s, 99);
    r.median_us = (reps % 2) ? s[reps / 2] : (s[reps / 2 - 1] + s[reps / 2]) / 2.0;
    double sum = 0, var = 0;
    for (double t : times) sum += t;
    r.mean_us = sum / reps;
    for (double t : times) var += (t - r.mean_us) * (t - r.mean_us);
    r.stddev_us = (reps > 1) ? sqrt(var / (reps - 1)) : 0.0;
    return r;
}

// --- A.4. bench_batched: пачка повторов в одном замере ---
// Если T(n) сравнимо с разрешением таймера, шум доминирует: измеряем batch
// вызовов одним замером и делим на batch (наносекунды на вызов).
double bench_batched(function<void(int)> func, int n, int batch = 100, int reps = 9) {
    vector<double> per_call(reps);
    for (int r = 0; r < reps; r++) {
        auto t0 = chrono::steady_clock::now();
        for (int b = 0; b < batch; b++) func(n);
        per_call[r] = chrono::duration<double, nano>(chrono::steady_clock::now() - t0).count() / batch;
    }
    sort(per_call.begin(), per_call.end());
    return per_call[reps / 2];
}

// ===== B. СЧЁТЧИК ОПЕРАЦИЙ =====

// --- B.1. Instrumented-счётчик: сравнения, обмены, чтения ---
struct OpsCounter {
    long long comparisons = 0, swaps = 0, reads = 0;
    void reset() { comparisons = swaps = reads = 0; }
    long long total() const { return comparisons + swaps + reads; }
};

// --- B.2. Сортировка вставками со счётчиком ---
// Худший (обратный порядок): n(n−1)/2 сравнений; лучший: n−1, 0 обменов.
void insertion_sort_counted(vector<int>& a, OpsCounter& c) {
    for (int i = 1; i < (int)a.size(); i++) {
        int key = a[i], j = i - 1;
        c.reads++;
        while (j >= 0) {
            c.comparisons++;
            if (a[j] <= key) break;
            a[j + 1] = a[j];
            c.reads++; c.swaps++;
            j--;
        }
        a[j + 1] = key;
        c.swaps++;
    }
}

// --- B.3. Сортировка слиянием со счётчиком ---
// Сравнений между n log₂n / 2 и n log₂n; буфер — O(n) памяти (f.md B).
void merge_counted(vector<int>& a, int lo, int mid, int hi, vector<int>& buf, OpsCounter& c) {
    int i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        c.comparisons++;
        buf[k++] = (a[i] <= a[j]) ? a[i++] : a[j++];
        c.reads += 2;
    }
    while (i < mid) { buf[k++] = a[i++]; c.reads += 2; }
    while (j < hi)  { buf[k++] = a[j++]; c.reads += 2; }
    for (int t = lo; t < hi; t++) { a[t] = buf[t]; c.swaps++; }
}

void merge_sort_counted(vector<int>& a, int lo, int hi, vector<int>& buf, OpsCounter& c) {
    if (hi - lo <= 1) return;
    int mid = lo + (hi - lo) / 2;
    merge_sort_counted(a, lo, mid, buf, c);
    merge_sort_counted(a, mid, hi, buf, c);
    merge_counted(a, lo, mid, hi, buf, c);
}

// --- B.4. Сверка счётчика с теорией ---
struct CounterCheck { long long ins_worst, ins_best, merge_cmp, merge_ub; };  // merge_ub = n·log₂n

CounterCheck verify_counters(int n) {
    vector<int> rev(n), sorted_arr(n), rnd(n), buf(n);
    for (int i = 0; i < n; i++) { rev[i] = n - i; sorted_arr[i] = i; }  // худший/лучший
    OpsCounter c1, c2, c3;
    insertion_sort_counted(rev, c1);
    insertion_sort_counted(sorted_arr, c2);               // уже отсортировано

    mt19937 rng(12345);                                   // фиксированный seed
    for (int i = 0; i < n; i++) rnd[i] = (int)(rng() % 1000000);
    merge_sort_counted(rnd, 0, n, buf, c3);
    return {c1.comparisons, c2.comparisons, c3.comparisons, (long long)(n * log2((double)n))};
}

// ===== C. ПРОФИЛИРОВОЧНЫЙ КАРКАС =====

// --- C.1. Накопительная статистика: метка → (суммарное время, вызовы) ---
struct ProfileEntry { double total_ns = 0; long long calls = 0; };

static map<string, ProfileEntry>& profile_registry() {
    static map<string, ProfileEntry> reg;
    return reg;
}

// --- C.2. RAII-секция: таймер в конструкторе, запись в деструкторе ---
// Ранние return и исключения не ломают измерение; вложенные секции дают дерево
// вызовов без внешнего профилировщика.
struct ProfileScope {
    string label;
    chrono::steady_clock::time_point start;
    explicit ProfileScope(const string& l) : label(l), start(chrono::steady_clock::now()) {}
    ~ProfileScope() {
        double ns = chrono::duration<double, nano>(chrono::steady_clock::now() - start).count();
        ProfileEntry& e = AnalysisTools::profile_registry()[label];
        e.total_ns += ns; e.calls++;
    }
};

// --- C.3. Отчёт и сброс реестра ---
void profile_report(ostream& out = cout) {
    for (auto& [label, e] : profile_registry())
        out << "  " << label << ": calls=" << e.calls << ", total=" << (e.total_ns / 1000.0)
            << " μs, avg=" << (e.calls ? e.total_ns / e.calls : 0.0) << " нс" << endl;
}

void profile_reset() { profile_registry().clear(); }

// --- C.4. Демонстрационная нагрузка с вложенными секциями ---
// Число вызовов детерминировано, время — нет.
long long profiled_workload(int n, int rounds) {
    long long acc = 0;
    for (int r = 0; r < rounds; r++) {
        ProfileScope outer("workload.total");
        for (int i = 0; i < n; i++) {
            ProfileScope inner("workload.hot");
            acc += (long long)i * i;
        }
    }
    return acc;
}

// ===== D. СТАТИСТИЧЕСКАЯ ОБРАБОТКА ЗАМЕРОВ =====

// --- D.1. Сводка по выборке ---
// compute_stats (e.md A.3) даёт mean/median/stddev/min/max; здесь добавлены
// перцентили и cv = stddev/mean — именно cv (> 0.3) решает, можно ли верить.
struct SampleSummary { double mean, median, stddev, min_v, p90, p99, cv; };

SampleSummary summarize(const vector<double>& sample) {
    SampleSummary s{};
    int m = (int)sample.size();
    if (m == 0) return s;
    vector<double> v = sample;
    sort(v.begin(), v.end());
    s.min_v = v.front(); s.p90 = percentile_sorted(v, 90); s.p99 = percentile_sorted(v, 99);
    s.median = (m % 2) ? v[m / 2] : (v[m / 2 - 1] + v[m / 2]) / 2.0;
    double sum = 0, var = 0;
    for (double x : sample) sum += x;
    s.mean = sum / m;
    for (double x : sample) var += (x - s.mean) * (x - s.mean);
    s.stddev = (m > 1) ? sqrt(var / (m - 1)) : 0.0;
    s.cv = (s.mean > 1e-12) ? s.stddev / s.mean : 0.0;
    return s;
}

// ===== E. СРАВНЕНИЕ РЕАЛИЗАЦИЙ =====

// --- E.1. A/B-бенчмарк: две реализации на одних данных ---
// Чередование прогонов: дрейф частоты CPU иначе попадёт целиком в одну из
// реализаций. speedup = t_b / t_a — во сколько раз A быстрее B.
struct ABResult { double t_a_us, t_b_us, speedup; bool reliable; };  // cv обоих <= 0.3

ABResult ab_compare(function<void(int)> a, function<void(int)> b, int n, int reps = 15) {
    for (int i = 0; i < 3; i++) { a(n); b(n); }           // общий прогрев
    vector<double> ta(reps), tb(reps);
    for (int i = 0; i < reps; i++) {
        auto s1 = chrono::steady_clock::now();
        a(n);
        ta[i] = chrono::duration<double, micro>(chrono::steady_clock::now() - s1).count();
        auto s2 = chrono::steady_clock::now();
        b(n);
        tb[i] = chrono::duration<double, micro>(chrono::steady_clock::now() - s2).count();
    }
    SampleSummary sa = summarize(ta), sb = summarize(tb);
    ABResult r{};
    r.t_a_us = sa.median; r.t_b_us = sb.median;
    r.speedup = (sa.median > 1e-12) ? sb.median / sa.median : 0.0;
    r.reliable = (sa.cv <= 0.3 && sb.cv <= 0.3);
    return r;
}

// --- E.2. Таблица роста T(n) ---
// Если T(n)/f(n) примерно постоянно — гипотеза T = Θ(f) верна; если T(n)/n
// растёт — сложность хуже линейной.
struct GrowthRow { int n; double t, per_n, per_f; };

vector<GrowthRow> growth_table(function<double(int)> cost, const vector<int>& sizes,
                               function<double(int)> f_norm) {
    vector<GrowthRow> rows;
    for (int n : sizes) {
        double t = cost(n), fn = f_norm(n);
        rows.push_back({n, t, t / max(1.0, (double)n), (fn > 1e-12) ? t / fn : 0.0});
    }
    return rows;
}

void print_growth_table(const vector<GrowthRow>& rows, const string& f_name, ostream& out = cout) {
    out << "  n\tT(n)\tT/n\tT/" << f_name << endl;
    for (auto& r : rows)
        out << "  " << r.n << "\t" << (long long)r.t << "\t" << r.per_n << "\t" << r.per_f << endl;
}

// --- E.3. Crossover по счётчику: наименьшее n с cost_a(n) >= cost_b(n) ---
int crossover_n(function<double(int)> cost_a, function<double(int)> cost_b, int hi = 100000) {
    for (int n = 2; n <= hi; n++)
        if (cost_a(n) >= cost_b(n)) return n;
    return -1;      // кроссовера нет в пределах hi
}

// --- E.4. Эмпирическая степень роста: МНК по log-log (модель e.md B.2) ---
double empirical_degree(const vector<int>& sizes, const vector<double>& times) {
    vector<double> lx, ly;
    for (int i = 0; i < (int)sizes.size(); i++)
        if (sizes[i] > 1 && times[i] > 1e-12) {
            lx.push_back(log((double)sizes[i])); ly.push_back(log(times[i]));
        }
    int m = (int)lx.size();
    if (m < 2) return 0.0;
    double mx = 0, my = 0, num = 0, den = 0;
    for (int i = 0; i < m; i++) { mx += lx[i]; my += ly[i]; }
    mx /= m; my /= m;   // средние по log-координатам — центр для МНК
    for (int i = 0; i < m; i++) {
        num += (lx[i] - mx) * (ly[i] - my); den += (lx[i] - mx) * (lx[i] - mx);
    }
    return (den > 1e-12) ? num / den : 0.0;
}

}; // struct AnalysisTools

// =============================================================
// MAIN — демонстрация
// =============================================================
#ifdef ALGO_ANALYSIS_J_MAIN
int main() {
    AnalysisTools at;

    cout << "=== A. БЕНЧМАРК-ХАРНЕСС ===" << endl;
    auto fill = [](vector<int>& v) {        // одинаковые данные для всех замеров
        mt19937 rng(7);
        for (int i = 0; i < (int)v.size(); i++) v[i] = (int)(rng() % 1000000);
    };
    auto work = [&](int n) {                // A.3: прогрев 3, повторов 15
        vector<int> v(n); fill(v); sort(v.begin(), v.end());
    };
    auto br = at.benchmark_median(work, 20000, 15, 3);
    cout << "  median=" << br.median_us << " μs, min=" << br.min_us << " μs, p90=" << br.p90_us
         << " μs, p99=" << br.p99_us << " μs, stddev=" << br.stddev_us << " μs" << endl;
    cout << "  (ожидаем: median >= min, p99 >= p90, stddev > 0; порядок — единицы мс)" << endl;
    auto tiny = [](int n) {                 // A.4: пачка из 100 вызовов
        volatile int s = 0;
        for (int i = 0; i < n; i++) s += i;
    };
    cout << "  A.4: " << at.bench_batched(tiny, 1000, 100, 9)
         << " нс на вызов (ожидаем: 100..3000 нс — порядок величины)" << endl;

    cout << "\n=== B. СЧЁТЧИК ОПЕРАЦИЙ ===" << endl;
    auto cc = at.verify_counters(1000);
    cout << "  B.2 вставки n=1000: худший " << cc.ins_worst << " (ожидаем 499500), лучший "
         << cc.ins_best << " (ожидаем 999)" << endl;
    auto cm = at.verify_counters(1024);
    cout << "  B.3 слияние n=1024: " << cm.merge_cmp << " сравнений при n log2 n = "
         << cm.merge_ub << " (ожидаем: в диапазоне [5120, 10240])" << endl;

    cout << "\n=== C. ПРОФИЛИРОВОЧНЫЙ КАРКАС ===" << endl;
    at.profile_reset();
    cout << "  C.4: acc=" << at.profiled_workload(1000, 3) << " (ожидаем 998500500)" << endl;
    at.profile_report();
    cout << "  (ожидаем: workload.total calls=3, workload.hot calls=3000)" << endl;

    cout << "\n=== D. СТАТИСТИЧЕСКАЯ ОБРАБОТКА ===" << endl;
    auto ss = at.summarize({10, 12, 11, 13, 12, 100, 11, 12, 13, 12});
    cout << "  D.1: mean=" << ss.mean << " median=" << ss.median << " min=" << ss.min_v
         << " p90=" << ss.p90 << " p99=" << ss.p99 << " cv=" << ss.cv << endl;
    cout << "  (ожидаем: mean 20.6, median 12, min 10, p90 13, p99 100, cv > 1 — среднее "
            "«уехало» из-за выброса)" << endl;

    cout << "\n=== E. СРАВНЕНИЕ РЕАЛИЗАЦИЙ ===" << endl;
    auto n_log2n = [](int n) { return (double)n * log2((double)n); };
    auto ins_worst = [](int n) { return (double)n * (n - 1) / 2.0; };
    auto ops = [&](int n) -> double {       // вставки, обратный порядок
        vector<int> v(n);
        for (int i = 0; i < n; i++) v[i] = n - i;
        AnalysisTools::OpsCounter c;
        at.insertion_sort_counted(v, c);
        return (double)c.comparisons;
    };
    auto mops = [&](int n) -> double {      // слияние, фиксированный seed
        vector<int> v(n), buf(n); fill(v);
        AnalysisTools::OpsCounter c;
        at.merge_sort_counted(v, 0, n, buf, c);
        return (double)c.comparisons;
    };
    at.print_growth_table(at.growth_table(ops, {250, 500, 1000, 2000}, n_log2n), "n log2 n");
    cout << "  (ожидаем: T/n = 124.5, 249.5, 499.5, 999.5 — растёт ⇒ Θ(n²))" << endl;
    at.print_growth_table(at.growth_table(mops, {256, 512, 1024, 2048}, n_log2n), "n log2 n");
    cout << "  (ожидаем: T/(n log2 n) почти постоянно, 0.84..0.89)" << endl;
    cout << "  E.3 crossover: n(n-1)/2 >= n log2 n начиная с n = "
         << at.crossover_n(ins_worst, n_log2n) << " (ожидаем 7)" << endl;

    vector<int> sizes = {100, 200, 400, 800, 1600};
    vector<double> t1, t2;
    for (int n : sizes) { t1.push_back(ins_worst(n)); t2.push_back(n_log2n(n)); }
    cout << "  E.4 вставки: b = " << at.empirical_degree(sizes, t1) << " (ожидаем ~2.0); слияние: b = "
         << at.empirical_degree(sizes, t2) << " (ожидаем ~1.17 — между 1 и 2)" << endl;

    auto work_b = [&](int n) {              // пузырёк на тех же данных
        vector<int> v(n); fill(v);
        for (int i = 0; i < n - 1; i++)
            for (int j = 0; j < n - 1 - i; j++)
                if (v[j] > v[j + 1]) swap(v[j], v[j + 1]);
    };
    auto ab = at.ab_compare(work, work_b, 3000, 9);
    cout << "  E.1 A/B: sort=" << ab.t_a_us << " μs, bubble=" << ab.t_b_us << " μs, speedup="
         << ab.speedup << (ab.reliable ? " (надёжно)" : " (нестабильно)") << endl;
    cout << "  (ожидаем: speedup >> 1 — sort быстрее; при n=3000 — десятки-сотни раз)" << endl;

    return 0;
}
#endif

#endif // ALGO_ANALYSIS_J_CPP
