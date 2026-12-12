#ifndef ALGO_ANALYSIS_I_CPP
#define ALGO_ANALYSIS_I_CPP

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
// I. ОЛИМПИАДНЫЕ ТЕХНИКИ АНАЛИЗА
// =============================================================
// Структура md: A. Эвристики оценки (операции в секунду, таблица
//                  «ограничение → сложность», скрытые множители)
//               → B. Оценка по ограничениям (подбор сложности,
//                  оценка памяти, амортизация в переборе)
//               → C. Типичные ловушки (копирование контейнеров,
//                  «O(1)», которое O(n), дублирование работы)
//               → D. Прикидочные оценки (worst/average, суммы,
//                  экспоненты в логарифмическом масштабе)
//
// OlympiadTechniques — наследует AdvancedTopics (h.cpp).
// Прикладной слой ветки: переводит асимптотику в «пройдёт / не
// пройдёт» при заданных n и TL. Переиспользует, а не дублирует:
// гармоническую сумму harmonic_sum (c.md C.2 — D.2), анализ
// сортировок bubble_sort_analysis / insertion_sort_analysis
// (c.md C.4 — D.1), статистику замеров (e.md A.3) и оценку памяти
// (f.md B) — здесь они не переписываются.
//
// Все «операции в секунду» и относительные стоимости операций —
// порядковые оценки, а не измерения конкретной машины; точные
// замеры — раздел j (AnalysisTools).

// main включается, если файл собран как корень (__INCLUDE_LEVEL__ == 0)
// или явно задан -DALGO_ANALYSIS_I_MAIN. При include из j.cpp уровень 1 —
// main не включается.

#if defined(__INCLUDE_LEVEL__) && __INCLUDE_LEVEL__ == 0
#ifndef ALGO_ANALYSIS_I_MAIN
#define ALGO_ANALYSIS_I_MAIN
#endif
#endif

#ifndef INSIDE_ALGO_ANALYSIS_I
#define INSIDE_ALGO_ANALYSIS_I
#include "../h/h.cpp"
#endif

struct OlympiadTechniques : AdvancedTopics {

// =============================================================
// A. ЭВРИСТИКИ ОЦЕНКИ
// =============================================================

// --- A.1. ops_budget: таблица допустимых асимптотик ---
// Для n и производительности ops_per_sec возвращает таблицу:
// класс сложности, ожидаемое число операций, проходит ли бюджет.
// budget = TL × ops_per_sec; здесь TL не нужен — передаём готовый
// бюджет как ops_per_sec × секунды (в демо — 1 с).
struct OpsBudgetRow {
    string cls;        // «O(n log n)» и т.п.
    double ops;        // ожидаемое число простых операций
    bool fits;         // ops <= budget
};

// Оценка числа операций класса сложности для данного n.
// Считается в double с насыщением: 2^n и n! при больших n
// выходят за пределы представимости, поэтому ограничены 1e300.
double class_ops(const string& cls, long long n) {
    double dn = (double)n;
    if (cls == "O(1)")      return 1.0;
    if (cls == "O(log n)")  return log2(max(2.0, dn));
    if (cls == "O(sqrt n)") return sqrt(max(1.0, dn));
    if (cls == "O(n)")      return dn;
    if (cls == "O(n log n)")return dn * log2(max(2.0, dn));
    if (cls == "O(n sqrt n)") return dn * sqrt(max(1.0, dn));
    if (cls == "O(n^2)")    return dn * dn;
    if (cls == "O(n^3)")    return dn * dn * dn;
    if (cls == "O(2^n)") {
        if (dn > 1000) return 1e300;      // 2^1000 ≈ 10^301
        return pow(2.0, dn);
    }
    if (cls == "O(n!)") {
        double lg = 0;                    // log10(n!) по Стирлингу
        for (long long i = 2; i <= n && i <= 100000; i++) lg += log10((double)i);
        return (lg > 300) ? 1e300 : pow(10.0, lg);
    }
    return 1e300;
}

vector<OpsBudgetRow> ops_budget(long long n, double ops_per_sec) {
    // Порядок — от дешёвого класса к дорогому (как в таблице md).
    vector<string> classes = {"O(1)", "O(log n)", "O(sqrt n)", "O(n)",
                              "O(n log n)", "O(n sqrt n)", "O(n^2)",
                              "O(n^3)", "O(2^n)", "O(n!)"};
    vector<OpsBudgetRow> table;
    for (auto& cls : classes) {
        double ops = class_ops(cls, n);
        table.push_back({cls, ops, ops <= ops_per_sec});
    }
    return table;
}

// --- A.2. cost_model: относительные стоимости операций ---
// Порядковые (не точные) веса: во сколько раз операция дороже
// простого сложения. Нужны, чтобы «скрытые множители» (A.3)
// оценивать числом, а не на глаз.
struct CostModel {
    static constexpr double add    = 1.0;    // сложение/сравнение
    static constexpr double mul    = 3.0;    // умножение
    static constexpr double divide = 10.0;   // деление, остаток
    static constexpr double sqrt_c = 20.0;   // sqrt, pow, double-функции
    static constexpr double cache  = 30.0;   // промах L1, чтение из RAM
    static constexpr double alloc  = 100.0;  // new/delete на элемент
};

// --- A.3. hidden_constants: цена одного прохода ---
// Сравнивает три варианта одного и того же прохода по n элементам:
//   * плоский массив int и сложение          — дешёвый;
//   * деление на каждой итерации             — дороже;
//   * vector<vector<int>> (двойная разыменовка) — дороже всего.
// Возвращает условные «стоимости» в единицах сложения.
double hidden_constants(long long n) {
    double flat = n * CostModel::add;
    double with_div = n * CostModel::divide;
    double nested = n * (CostModel::add + CostModel::cache);  // 2 уровня
    return nested / flat;   // во сколько раз «плоский» дешевле
}

// =============================================================
// B. ОЦЕНКА ПО ОГРАНИЧЕНИЯМ ЗАДАЧИ
// =============================================================

// --- B.1. estimate_order: подбор сложности по n и TL ---
// Возвращает самый дорогой класс, который ещё укладывается в бюджет
// (TL × 1e8 операций). Это ответ на вопрос «что максимум может
// пройти», а не «что требуется» (таблица md — про требуемое).
string estimate_order(long long n, double tl_ms) {
    double budget = tl_ms / 1000.0 * 1e8;
    vector<string> classes = {"O(1)", "O(log n)", "O(sqrt n)", "O(n)",
                              "O(n log n)", "O(n sqrt n)", "O(n^2)",
                              "O(n^3)", "O(2^n)", "O(n!)"};
    string best = "O(n!)";
    for (auto& cls : classes)
        if (class_ops(cls, n) <= budget) best = cls;
    return best;
}

// --- B.2. memory_budget: сколько влезет в лимит ---
// max_elements = limit / sizeof; сторона квадратной матрицы — корень.
pair<long long, long long> memory_budget(double limit_mb, int elem_size) {
    long long bytes = (long long)(limit_mb * 1024.0 * 1024.0);
    long long max_elems = bytes / elem_size;
    long long side = (long long)sqrt((double)max_elems);
    return {max_elems, side};
}

// --- B.3. sum_bound: гармонический ряд и перебор делителей ---
// harmonic — Σ 1/i; ln_plus_gamma — ln n + γ (асимптотика);
// divisor_pairs — Σ ⌊n/i⌋, то есть число пар (i, k) с i·k ≤ n,
// что и есть стоимость двойного цикла с шагом i.
struct SumBound {
    double harmonic;
    double ln_plus_gamma;
    long long divisor_pairs;
    double n_ln_n;          // n ln n — эталон порядка
};

SumBound sum_bound(long long n) {
    SumBound r;
    r.harmonic = 0;
    for (long long i = 1; i <= n; i++) r.harmonic += 1.0 / (double)i;
    r.ln_plus_gamma = log((double)n) + 0.5772156649 + 1.0 / (2.0 * (double)n);
    r.divisor_pairs = 0;
    for (long long i = 1; i <= n; i++) r.divisor_pairs += n / i;
    r.n_ln_n = (double)n * log((double)n);
    return r;
}

// --- B.4. triangle_ops: стоимость треугольных циклов ---
// for (i) for (j > i) — n(n−1)/2 итераций (Θ(n²) с константой ½).
long long triangle_ops(long long n) { return n * (n - 1) / 2; }

// Число троек C(n,3) — стоимость наивного 3SUM (K.3).
long long triple_ops(long long n) { return n * (n - 1) * (n - 2) / 6; }

// =============================================================
// C. ТИПИЧНЫЕ ЛОВУШКИ
// =============================================================

// --- C.1. trap_demo_copy: передача по значению в цикле ---
// Считает число скопированных элементов для двух вариантов обхода:
//   by_value     — параметр vector<int> (копия на каждый вызов);
//   by_reference — параметр const vector<int>& (копий нет).
// Возвращает {копии_по_значению, копии_по_ссылке}.
pair<long long, long long> trap_demo_copy(long long n) {
    vector<int> data(n, 1);
    long long copies_by_value = 0;
    // Модель: функция принимает вектор по значению и вызывается n раз.
    for (long long call = 0; call < n; call++)
        copies_by_value += (long long)data.size();
    // По ссылке: ни одной копии — только чтение.
    long long copies_by_ref = 0;
    return {copies_by_value, copies_by_ref};
}

// --- C.2. trap_erase_front: удаление из начала вектора ---
// erase(begin()) сдвигает хвост: n удалений стоят n(n−1)/2
// перемещений, то есть O(n²) вместо ожидаемого O(n).
long long trap_erase_front(long long n) { return n * (n - 1) / 2; }

// --- C.3. trap_string_concat: s = s + t в цикле ---
// Каждая конкатенация копирует всю текущую строку: Σ i = n(n+1)/2
// символов. Вариант += копирует ~2n символов (амортизированный рост
// ёмкости), то есть остаётся O(n).
pair<long long, long long> trap_string_concat(long long n) {
    long long naive = n * (n + 1) / 2;   // s = s + "x"
    long long append = 2 * n;            // s += "x", амортизированно
    return {naive, append};
}

// =============================================================
// D. ПРИКИДОЧНЫЕ ОЦЕНКИ (BACK-OF-ENVELOPE)
// =============================================================

// --- D.1. sort_ops: худший / лучший / средний для вставок ---
// Худший (обратный порядок) — n(n−1)/2 сравнений и перемещений;
// лучший (уже отсортировано) — n−1 сравнение;
// средний — ожидаемое число инверсий n(n−1)/4.
struct SortOps {
    long long worst, best, average;
};

SortOps sort_ops(long long n) {
    return {n * (n - 1) / 2, max(0LL, n - 1), n * (n - 1) / 4};
}

// --- D.2. exp_vs_poly: сравнение в логарифмическом масштабе ---
// Возвращает десятичные логарифмы n³, 2ⁿ и n!: разница в показателе
// и есть «насколько экспонента хуже полинома».
struct ExpVsPoly {
    double log10_poly3;
    double log10_exp2;
    double log10_fact;
};

ExpVsPoly exp_vs_poly(long long n) {
    ExpVsPoly r;
    r.log10_poly3 = 3.0 * log10((double)n);
    r.log10_exp2 = (double)n * log10(2.0);
    double lg = 0;
    for (long long i = 2; i <= n; i++) lg += log10((double)i);
    r.log10_fact = lg;
    return r;
}

// --- D.3. fits_in_seconds: перевод операций во время ---
// Секунды при заданной производительности; нужен, чтобы оценить
// «5·10⁹ операций при 10⁸ ops/с — это 50 с» без калькулятора.
double fits_in_seconds(double ops, double ops_per_sec) {
    return ops / ops_per_sec;
}

}; // struct OlympiadTechniques

// =============================================================
// MAIN — демонстрация
// =============================================================
#ifdef ALGO_ANALYSIS_I_MAIN
int main() {
    OlympiadTechniques ot;

    cout << "=== A. ЭВРИСТИКИ ОЦЕНКИ ===" << endl;

    cout << "--- A.1. Таблица допустимых асимптотик: n=100000, 1e8 ops ---" << endl;
    {
        auto table = ot.ops_budget(100000, 1e8);
        for (auto& row : table) {
            cout << "  " << row.cls << ": ops=";
            if (row.ops > 1e15) cout << ">1e15";   // не влезает в long long
            else                cout << (long long)row.ops;
            cout << (row.fits ? "  проходит" : "  не проходит") << endl;
        }
        cout << "  (ожидаем: O(n log n)=1660964 проходит, O(n^2)=1e10 нет)" << endl;
    }

    cout << "\n--- A.3. Скрытые множители: vector<vector<int>> vs плоский массив ---" << endl;
    cout << "  во сколько раз дороже: " << ot.hidden_constants(100000)
         << "x (ожидаем 31)" << endl;

    cout << "\n=== B. ОЦЕНКА ПО ОГРАНИЧЕНИЯМ ===" << endl;

    cout << "--- B.1. Подбор сложности по n и TL=1000 мс ---" << endl;
    for (long long n : {20LL, 100000LL, 1000000LL, 1000000000LL}) {
        cout << "  n=" << n << " → " << ot.estimate_order(n, 1000) << endl;
    }
    cout << "  (ожидаем: n=20 → O(2^n), n=1e5 → O(n sqrt n), "
            "n=1e6 → O(n log n), n=1e9 → O(sqrt n))" << endl;

    cout << "\n--- B.2. Оценка памяти: 256 МиБ ---" << endl;
    {
        auto [elems_int, side] = ot.memory_budget(256, 4);
        auto [elems_ll, _] = ot.memory_budget(256, 8);
        cout << "  int: " << elems_int << " элементов (ожидаем 67108864)" << endl;
        cout << "  long long: " << elems_ll << " элементов (ожидаем 33554432)" << endl;
        cout << "  матрица int: " << side << " x " << side << " (ожидаем 8192)" << endl;
    }

    cout << "\n--- B.3. Гармонический ряд и перебор делителей: n=1000 ---" << endl;
    {
        OlympiadTechniques::SumBound sb = ot.sum_bound(1000);
        cout << "  H(1000) = " << sb.harmonic << " (ожидаем 7.48547)" << endl;
        cout << "  ln n + gamma + 1/(2n) = " << sb.ln_plus_gamma
             << " (ожидаем 7.48547)" << endl;
        cout << "  число пар (i,k), i*k<=n = " << sb.divisor_pairs
             << " (ожидаем 7069)" << endl;
        cout << "  n ln n = " << sb.n_ln_n << " (ожидаем 6907.76)" << endl;
    }

    cout << "\n--- B.4. Треугольные циклы: n=100000 ---" << endl;
    cout << "  n(n-1)/2 = " << ot.triangle_ops(100000) << " (ожидаем 4999950000)"
         << endl;
    cout << "  это " << ot.fits_in_seconds(ot.triangle_ops(100000), 1e8)
         << " с при 1e8 ops/с (ожидаем 50)" << endl;

    cout << "\n=== C. ТИПИЧНЫЕ ЛОВУШКИ ===" << endl;

    cout << "--- C.1. Копирование контейнера в цикле: n=1000 ---" << endl;
    {
        auto [by_val, by_ref] = ot.trap_demo_copy(1000);
        cout << "  по значению: " << by_val << " копий (ожидаем 1000000)" << endl;
        cout << "  по ссылке:   " << by_ref << " копий (ожидаем 0)" << endl;
    }

    cout << "\n--- C.2. erase(begin()) в цикле: n=1000 ---" << endl;
    cout << "  перемещений: " << ot.trap_erase_front(1000)
         << " (ожидаем 499500)" << endl;

    cout << "\n--- C.3. s = s + t в цикле: n=1000 ---" << endl;
    {
        auto [naive, append] = ot.trap_string_concat(1000);
        cout << "  s = s + t: " << naive << " символов (ожидаем 500500)" << endl;
        cout << "  s += t:    " << append << " символов (ожидаем 2000)" << endl;
    }

    cout << "\n=== D. ПРИКИДОЧНЫЕ ОЦЕНКИ ===" << endl;

    cout << "--- D.1. Сортировка вставками: n=1000 ---" << endl;
    {
        OlympiadTechniques::SortOps so = ot.sort_ops(1000);
        cout << "  худший:  " << so.worst << " (ожидаем 499500)" << endl;
        cout << "  лучший:  " << so.best << " (ожидаем 999)" << endl;
        cout << "  средний: " << so.average << " (ожидаем 249750)" << endl;
    }

    cout << "\n--- D.2. Экспонента vs полином: n=20 (log10) ---" << endl;
    {
        OlympiadTechniques::ExpVsPoly ep = ot.exp_vs_poly(20);
        cout << "  n^3:  " << ep.log10_poly3 << " (ожидаем 3.903)" << endl;
        cout << "  2^n:  " << ep.log10_exp2 << " (ожидаем 6.0206)" << endl;
        cout << "  n!:   " << ep.log10_fact << " (ожидаем 18.386)" << endl;
    }

    cout << "\n--- D.3. Перевод операций во время ---" << endl;
    cout << "  5e9 операций при 1e8 ops/с = "
         << ot.fits_in_seconds(5e9, 1e8) << " с (ожидаем 50)" << endl;

    return 0;
}
#endif

#endif // ALGO_ANALYSIS_I_CPP
