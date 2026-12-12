#ifndef ALGO_ANALYSIS_K_CPP
#define ALGO_ANALYSIS_K_CPP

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
// K. СОВРЕМЕННАЯ ТЕОРИЯ СЛОЖНОСТИ
// =============================================================
// Зеркало md: A. Тонкие классы (co-NP, PSPACE, EXP, иерархии)
//   → B. Параметризованная сложность (FPT, ядра, W-иерархия, ETH)
//   → C. Fine-grained сложность (APSP, 3SUM, OV, SETH)
//   → D. Сложность приближений (PTAS/FPTAS/APX, PCP)
//   → E. Коммуникационная сложность (EQUALITY, INDEX)
//   → F. Нижние границы структур данных (cell-probe, Union-Find).
//
// ModernComplexity наследует AnalysisTools (j.cpp) и замыкает ветку.
// Переиспользует, а не дублирует: UnionFind (h.md A.4 — здесь считается
// число операций), Vertex Cover (g.md C.2/C.3 — здесь обёрнут в ядро),
// границу сравнений (c.md C.1 — F.1).
//
// Конвенция честности: всё, что ГИПОТЕЗА (P≠NP, ETH, SETH, APSP, 3SUM,
// OV, UGC), помечено как гипотеза; нижняя граница указывается с моделью
// (cell-probe, сравнения, канал) — без модели утверждение бессмысленно.
// Демо считают сложность моделей, а не «доказывают» границы: выдуманных
// констант здесь нет. main — при сборке файла как корня
// (__INCLUDE_LEVEL__ == 0) или с -DALGO_ANALYSIS_K_MAIN; при include из
// другого файла main не включается.

#if defined(__INCLUDE_LEVEL__) && __INCLUDE_LEVEL__ == 0
#ifndef ALGO_ANALYSIS_K_MAIN
#define ALGO_ANALYSIS_K_MAIN
#endif
#endif

#ifndef INSIDE_ALGO_ANALYSIS_K
#define INSIDE_ALGO_ANALYSIS_K
#include "../j/j.cpp"
#endif

struct ModernComplexity : AnalysisTools {

// ===== A. ТОНКИЕ КЛАССЫ И ИХ СООТНОШЕНИЯ =====

// --- A.1. Цепочка P ⊆ NP ⊆ PSPACE ⊆ EXP ⊆ R ---
// Строгость каждого шага — известный факт, гипотеза или открытый вопрос.
struct ClassStep { string from, to, status; };

vector<ClassStep> class_chain() {
    return {{"P", "NP", "открыто (P = NP?)"},
            {"NP", "PSPACE", "открыто (NP = PSPACE?)"},
            {"PSPACE", "EXP", "открыто (PSPACE = EXP?)"},
            {"EXP", "R", "известно (иерархия по времени: EXP ⊊ R)"}};
}

// --- A.2. Импликации вокруг co-NP ---
// P = NP ⟹ NP = co-NP (P замкнут относительно дополнения); контрапозиция
// NP ≠ co-NP ⟹ P ≠ NP. Обратные импликации не доказаны.
struct Implication { string premise, conclusion; bool valid; };

vector<Implication> conp_implications() {
    return {{"P = NP", "NP = co-NP", true},       // P замкнут относительно ¬
            {"NP != co-NP", "P != NP", true},     // контрапозиция
            {"NP = co-NP", "P = NP", false},      // НЕ доказано
            {"P != NP", "NP != co-NP", false}};   // НЕ доказано
}

// --- A.3. Граница диагонализации (Бейкер–Гилл–Соловей) ---
// Есть оракулы A и B: P^A = NP^A, P^B != NP^B. Метод, работающий при
// любом оракуле, P и NP не разделит.
string diagonalization_limit() {
    return "диагонализация релятивизуется: есть оракулы в обе стороны "
           "(Бейкер–Гилл–Соловей) — метод не разделяет P и NP";
}

// --- A.4. EXP-бюджет: сколько решает 2^n при 1e8 ops/с ---
struct ExpBudget { int n; double log10_ops, seconds; };

ExpBudget exp_budget(int n, double ops_per_sec = 1e8) {
    double lg = (double)n * log10(2.0);           // log10(2^n) = n·log10(2)
    double ops = (lg > 300) ? 1e300 : pow(10.0, lg);
    return {n, lg, ops / ops_per_sec};            // (n, log10 операций, секунды)
}

// ===== B. ПАРАМЕТРИЗОВАННАЯ СЛОЖНОСТЬ =====

// --- B.1. Vertex Cover: ядро + ветвление ---
// Правило 1: вершина степени > k обязана быть в покрытии (иначе её рёбра не
// покрыть k вершинами) → включаем, k ← k−1.
// Правило 2: после изоляции степень ≤ k, значит рёбер ≤ k²; больше — «нет».
// Затем перебор на ядре — схема g.md C.2, но вход уже размера O(k²).
struct KernelResult { bool solvable; int kernel_vertices, kernel_edges, remaining_k; };

bool vc_branch(const vector<pair<int,int>>& edges, const vector<bool>& active,
               vector<bool>& covered, int k) {
    int u = -1, v = -1;
    for (auto& [a, b] : edges)
        if (active[a] && active[b] && !covered[a] && !covered[b]) { u = a; v = b; break; }
    if (u == -1) return true;   // все рёбра покрыты
    if (k == 0) return false;   // ресурс исчерпан
    covered[u] = true;
    if (vc_branch(edges, active, covered, k - 1)) return true;
    covered[u] = false; covered[v] = true;
    if (vc_branch(edges, active, covered, k - 1)) return true;
    covered[v] = false;
    return false;
}

KernelResult vertex_cover_kernel(vector<pair<int,int>> edges, int n, int k) {
    vector<bool> active(n, true), covered(n, false);
    int rem_k = k;

    // Правило 1: изолируем вершины степени > rem_k, пока есть ресурс.
    bool changed = true;
    while (changed && rem_k > 0) {
        changed = false;
        for (int v = 0; v < n && rem_k > 0; v++) {
            if (!active[v] || covered[v]) continue;
            int deg = 0;
            for (auto& [a, b] : edges)
                if (active[a] && active[b] && !covered[a] && !covered[b] &&
                    (a == v || b == v))
                    deg++;
            if (deg > rem_k) { covered[v] = true; rem_k--; changed = true; }
        }
    }

    // Размер ядра: активные непокрытые вершины и непокрытые рёбра.
    int kv = 0, ke = 0;
    for (int v = 0; v < n; v++)
        if (active[v] && !covered[v]) kv++;
    for (auto& [a, b] : edges)
        if (active[a] && active[b] && !covered[a] && !covered[b]) ke++;

    // Правило 2: рёбер больше k² — ядро не помещается, ответ «нет».
    if ((long long)ke > (long long)rem_k * rem_k) return {false, kv, ke, rem_k};
    return {vc_branch(edges, active, covered, rem_k), kv, ke, rem_k};
}

// --- B.2. FPT 2^k·n против XP n^k ---
struct FptVsXp { long long fpt_ops; double xp_ops; };   // 2^k·n и n^k

FptVsXp fpt_vs_xp(int k, long long n) {
    double lg = (double)k * log10((double)n);
    return {(long long)pow(2.0, k) * n, (lg > 300) ? 1e300 : pow(10.0, lg)};
}

// --- B.3. Ядро полиномиально: O(k²) рёбер, O(k²) вершин ---
long long kernel_bound_edges(int k) { return (long long)k * k; }
long long kernel_bound_vertices(int k) { return 2LL * k * k; }

// --- B.4. ETH: 2^{o(k)} невозможен (гипотеза); разрыв 2^{k/2} vs 2^k ---
double eth_gap(int k) { return pow(2.0, k / 2.0); }

// ===== C. FINE-GRAINED СЛОЖНОСТЬ =====

// --- C.1. 3SUM: наивно C(n,3) против известного O(n²) ---
// Гипотеза 3SUM: O(n^{2−ε}) не существует.
struct ThreeSumOps { long long naive, quadratic; };

ThreeSumOps three_sum_ops(long long n) { return {n * (n - 1) * (n - 2) / 6, n * n}; }

// --- C.2. OV: O(n²·d); SETH ⇒ OV-гипотеза (для растущей d) ---
long long ov_ops(long long n, long long d) { return n * n * d; }

// --- C.3. APSP: Флойд–Уоршелл O(n³) против n² log n ---
// APSP-гипотеза: O(n^{3−ε}) не существует.
struct ApspOps { double cubic, quadratic_log; };

ApspOps apsp_ops(long long n) {
    double dn = (double)n;
    return {dn * dn * dn, dn * dn * log2(max(2.0, dn))};   // n³ и n²·log₂n
}

// --- C.4. Условная нижняя граница: формулировка ---
// Любое «не быстрее» обязано нести гипотезу и модель — функция собирает
// корректную строку, чтобы демо не печатало голых чисел.
string conditional_lower_bound(const string& problem, const string& bound, const string& hyp) {
    return problem + ": не быстрее " + bound + " при условии (" + hyp + ")";
}

// ===== D. СЛОЖНОСТЬ ПРИБЛИЖЕНИЙ =====

// --- D.1. MAX-3SAT: точный максимум перебором 2^n ---
struct Clause3 { int a, b, c; };   // литералы; знак = отрицание

int max_3sat_brute(const vector<Clause3>& clauses, int n_vars) {
    int best = 0;
    for (int mask = 0; mask < (1 << n_vars); mask++) {
        int sat = 0;
        for (auto& cl : clauses) {
            auto val = [&](int lit) -> bool {          // истинность литерала
                bool v = (mask >> (abs(lit) - 1)) & 1;
                return (lit > 0) ? v : !v;
            };
            if (val(cl.a) || val(cl.b) || val(cl.c)) sat++;
        }
        best = max(best, sat);
    }
    return best;
}

// --- D.2. Классический разрыв 7/8 ---
// Все 8 клозов над 3 переменными: любая оценка обнуляет ровно один клоз,
// значит максимум = 7 из 8. Случайное назначение даёт 7/8 в среднем, а
// PCP-теорема говорит, что PTAS для MAX-3SAT нет при P != NP.
struct MaxSatGap { int clauses, best, n_vars; double ratio; };

MaxSatGap max_3sat_all_clauses_3vars() {
    vector<Clause3> clauses;
    for (int m = 0; m < 8; m++)
        clauses.push_back({(m & 1) ? 1 : -1, (m & 2) ? 2 : -2,
                           (m & 4) ? 3 : -3});
    int best = max_3sat_brute(clauses, 3);
    return {(int)clauses.size(), best, 3, (double)best / (double)clauses.size()};
}

// --- D.3. FPTAS: время poly(n, 1/ε); модель n³/ε ---
// Важно, что зависимость от ε полиномиальна, а не экспоненциальна.
double fptas_ops(long long n, double eps) { return (double)n * n * n / eps; }

// --- D.4. APX: гарантия ALG <= alpha * OPT ---
double apx_guarantee(double alpha, double opt) { return alpha * opt; }

// ===== E. КОММУНИКАЦИОННАЯ СЛОЖНОСТЬ =====

// --- E.1. EQUALITY: детерминированно n+1 бит (Ω(n)) ---
long long equality_deterministic_bits(long long n) { return n + 1; }

// --- E.2. EQUALITY: рандомизированно O(log(1/δ)) — хеш входа ---
long long equality_randomized_bits(double delta) { return (long long)ceil(log2(1.0 / delta)); }

// --- E.3. INDEX: при односторонней передаче Ω(n) бит ---
long long index_lower_bound_bits(long long n) { return n; }

// --- E.4. Модель важна: одна задача — разные ответы ---
string communication_statement(const string& problem, long long bits, const string& model) {
    return problem + ": требуется Ω(" + to_string(bits) + ") бит в модели " + model;
}

// ===== F. НИЖНИЕ ГРАНИЦЫ ДЛЯ СТРУКТУР ДАННЫХ =====

// --- F.1. Статический поиск: Ω(log n) в модели сравнений (c.md C.1) ---
// Сравнение даёт не больше двух исходов; бинпоиск границу достигает.
long long comparison_lower_bound(long long n) { return (long long)ceil(log2((double)max(2LL, n))); }

// --- F.2. Cell-probe: бинпоиск делает ⌈log₂n⌉ обращений к ячейкам ---
long long cell_probe_binary_search(long long n) { return comparison_lower_bound(n); }

// --- F.3. Динамическая связность: форма границы log n / log log n ---
// Известные нижние границы в cell-probe модели; точные текущие результаты —
// предмет активных исследований, здесь фиксируется только форма.
double dynamic_connectivity_bound(long long n) {
    double lg = log2((double)max(2LL, n));
    return lg / log2(max(2.0, lg));
}

// --- F.4. Union-Find (h.md A.4): измеренное число операций ---
// Сценарий: цепочка unite(i,i+1) и find всех вершин. На этом входе счётчик
// детерминирован и даёт ровно 6n−6 на 2n−1 вызов, то есть O(1) на вызов.
long long union_find_ops(int n) {
    UnionFind uf(n);
    for (int i = 0; i + 1 < n; i++) uf.unite(i, i + 1);
    for (int i = 0; i < n; i++) uf.find(i);
    return uf.ops;
}

// --- F.5. Статус утверждения о нижней границе ---
// Корректны только два вида: теорема (с моделью) и условная граница (с
// гипотезой). Открытый вопрос не превращается в доказательство.
struct LowerBoundClaim { string problem, kind, detail; };   // kind: теорема / условно / открыто

vector<LowerBoundClaim> lower_bound_claims() {
    return {
        {"статический поиск", "теорема",
         "Ω(log n) сравнений (модель сравнений), достигается бинпоиском"},
        {"динамическая связность", "теорема",
         "Ω(log n / log log n) на операцию в cell-probe модели"},
        {"динамические задачи на графах", "условно",
         "нижние границы из APSP-гипотезы (гипотеза, не теорема)"},
        {"динамическая связность в RAM", "открыто", "точная сложность неизвестна"},
        {"O(1) худшее время для динамических задач", "открыто",
         "существование таких структур неизвестно"},
    };
}

}; // struct ModernComplexity

// =============================================================
// MAIN — демонстрация
// =============================================================
#ifdef ALGO_ANALYSIS_K_MAIN
int main() {
    ModernComplexity mc;

    cout << "=== A. ТОНКИЕ КЛАССЫ ===" << endl;
    for (auto& s : mc.class_chain())
        cout << "  " << s.from << " ⊆ " << s.to << ": " << s.status << endl;
    cout << "  (ожидаем: 4 шага; строгость EXP ⊊ R — известна)" << endl;
    for (auto& im : mc.conp_implications())
        cout << "  " << im.premise << " ⇒ " << im.conclusion << ": "
             << (im.valid ? "доказано" : "НЕ доказано") << endl;
    cout << "  (ожидаем: 2 доказаны, 2 нет)\n  " << mc.diagonalization_limit() << endl;
    for (int n : {20, 30, 40}) {
        auto eb = mc.exp_budget(n);
        cout << "  2^" << n << " = 10^" << eb.log10_ops << " ops = " << eb.seconds << " с" << endl;
    }
    cout << "  (ожидаем: 2^40 = 10^12.04 ops ≈ 10995 с — больше трёх часов)" << endl;

    cout << "\n=== B. ПАРАМЕТРИЗОВАННАЯ СЛОЖНОСТЬ ===" << endl;
    auto show_kernel = [&](const string& name, vector<pair<int,int>> e, int n, int k,
                           const string& expect) {
        auto r = mc.vertex_cover_kernel(e, n, k);
        cout << "  B.1 " << name << ": " << (r.solvable ? "есть" : "нет") << ", V="
             << r.kernel_vertices << " E=" << r.kernel_edges << " k'=" << r.remaining_k
             << " (ожидаем: " << expect << ")" << endl;
    };
    vector<pair<int,int>> star;                  // звезда: центр + 20 листьев
    for (int i = 1; i <= 20; i++) star.push_back({0, i});
    show_kernel("звезда(20), k=1", star, 21, 1, "есть, V=20, E=0, k'=0");
    show_kernel("треугольник, k=1", {{0,1},{1,2},{0,2}}, 3, 1, "нет, V=2, E=1, k'=0");
    show_kernel("путь 5 вершин, k=2", {{0,1},{1,2},{2,3},{3,4}}, 5, 2, "есть, V=5, E=4, k'=2");
    show_kernel("цикл C5, k=2", {{0,1},{1,2},{2,3},{3,4},{4,0}}, 5, 2,
                "нет, V=5, E=5, k'=2 — E > k^2 = 4");
    for (int k : {5, 10, 20}) {
        auto fv = mc.fpt_vs_xp(k, 100000);
        cout << "  B.2 k=" << k << ": FPT=" << fv.fpt_ops << " ops, XP=10^"
             << log10(max(1.0, fv.xp_ops)) << " ops" << endl;
    }
    cout << "  (ожидаем: k=20 FPT=1.048e11 — выполнимо, XP=10^100 — нет)" << endl;
    cout << "  B.3 k=10: ядро ≤ " << mc.kernel_bound_edges(10) << " рёбер, ≤ "
         << mc.kernel_bound_vertices(10) << " вершин (ожидаем 100 и 200)" << endl;
    cout << "  B.4 k=40: 2^(k/2) в " << mc.eth_gap(40) << " раз лучше 2^k (ожидаем 1.048e6)"
         << endl;

    cout << "\n=== C. FINE-GRAINED СЛОЖНОСТЬ ===" << endl;
    for (long long n : {100LL, 1000LL}) {
        auto ts = mc.three_sum_ops(n);
        cout << "  C.1 n=" << n << ": наивно " << ts.naive << " троек, O(n^2) = " << ts.quadratic
             << " (отношение " << (double)ts.naive / ts.quadratic << "x)" << endl;
    }
    cout << "  (ожидаем: n=1000 — 166167000 против 1000000, 166.17x)" << endl;
    auto ap = mc.apsp_ops(1000);
    cout << "  C.2 n=1000, d=50: " << mc.ov_ops(1000, 50) << " операций (ожидаем 50000000)" << endl;
    cout << "  C.3 n=1000: Floyd " << ap.cubic << " против n^2 log n " << ap.quadratic_log
         << " (ожидаем 1e9 против 9.97e6)" << endl;
    cout << "  C.4 " << mc.conditional_lower_bound("3SUM", "O(n^{2-eps})", "гипотеза 3SUM") << endl;

    cout << "\n=== D. СЛОЖНОСТЬ ПРИБЛИЖЕНИЙ ===" << endl;
    auto gap = mc.max_3sat_all_clauses_3vars();
    cout << "  D.2 клозов=" << gap.clauses << ", максимум=" << gap.best << ", доля=" << gap.ratio
         << " (ожидаем 8, 7, 0.875)" << endl;
    for (double eps : {0.5, 0.1, 0.01, 0.001})
        cout << "  D.3 eps=" << eps << ": " << mc.fptas_ops(100, eps)
             << " ops (ожидаем: 2e6, 1e7, 1e8, 1e9)" << endl;
    cout << "  D.4 Christofides (alpha=1.5) при OPT=100: ≤ " << mc.apx_guarantee(1.5, 100)
         << " (ожидаем 150); Vertex Cover (alpha=2) при OPT=10: ≤ "
         << mc.apx_guarantee(2.0, 10) << " (ожидаем 20)" << endl;

    cout << "\n=== E. КОММУНИКАЦИОННАЯ СЛОЖНОСТЬ ===" << endl;
    long long det = mc.equality_deterministic_bits(64);
    long long rnd = mc.equality_randomized_bits(0.01);
    cout << "  E.1/E.2 EQUALITY n=64: детерминированно " << det << " бит (ожидаем 65), "
         << "рандомизированно " << rnd << " бит при delta=0.01 (ожидаем 7), выигрыш "
         << (double)det / rnd << "x (ожидаем ~9.29)" << endl;
    cout << "  E.3 INDEX n=1024: " << mc.index_lower_bound_bits(1024) << " бит (ожидаем 1024)"
         << endl;
    cout << "  E.4 " << mc.communication_statement("INDEX", 1024, "односторонней связи") << endl;

    cout << "\n=== F. НИЖНИЕ ГРАНИЦЫ ДЛЯ СТРУКТУР ДАННЫХ ===" << endl;
    for (long long n : {1024LL, 1048576LL})
        cout << "  F.1/F.2 n=" << n << ": >= " << mc.comparison_lower_bound(n) << " сравнений = "
             << mc.cell_probe_binary_search(n) << " обращений к ячейкам" << endl;
    cout << "  (ожидаем: 10 и 20)" << endl;
    cout << "  F.3 n=1e6: log n / log log n = " << mc.dynamic_connectivity_bound(1000000)
         << " (ожидаем ~4.62; это ФОРМА границы, не точная константа)" << endl;
    for (int n : {100, 1000})
        cout << "  F.4 n=" << n << ": " << mc.union_find_ops(n) << " операций на " << (2 * n - 1)
             << " вызовов (ожидаем " << (6 * n - 6) << " = 6n-6, O(1) на вызов)" << endl;
    for (auto& c : mc.lower_bound_claims())
        cout << "  F.5 [" << c.kind << "] " << c.problem << ": " << c.detail << endl;
    cout << "  (ожидаем: 5 утверждений; «открыто» — не доказательство)" << endl;
    return 0;
}
#endif

#endif // ALGO_ANALYSIS_K_CPP
