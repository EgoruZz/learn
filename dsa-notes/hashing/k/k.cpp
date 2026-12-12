#ifndef HASHING_K_CPP
#define HASHING_K_CPP

#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <functional>
#include <cstring>
#include <cstdint>
#include <numeric>
#include <chrono>
#include <unordered_map>
#include <unordered_set>
#include <utility>
using namespace std;

// =============================================================
// K. ПРАКТИКА ХЕШИРОВАНИЯ
// =============================================================
// Структура md: A. Хеширование в C++ на практике → B. Практические
// паттерны → C. Инженерные аспекты → D. Задачи-шаблоны.
// HashPractice — наследует HashFuture (j.cpp): std::hash и unordered_map
// (бакеты, reserve, load_factor), splitmix64 и функторы для pair/vector,
// мемоизация, дедупликация, двойной rolling hash, anti-hash, canonical form.

#ifndef INSIDE_HASHING_K
#define INSIDE_HASHING_K
#include "../j/j.cpp"
#endif

struct HashPractice : HashFuture {

// =============================================================
// A. ХЕШИРОВАНИЕ В C++ НА ПРАКТИКЕ
// =============================================================

// --- A.1. Перемешивающий хеш (splitmix64) ---
// std::hash<long long> в libc++ тождественен (h(x) = x), а бакет = h(x) % bucket_count,
// поэтому ключи, кратные размеру таблицы, падают в ОДИН бакет. splitmix64 —
// биекция на 64 битах: лавинно перемешивает все биты, включая младшие.
static uint64_t safe_hash_int(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

// --- A.2. Функтор с seed: смена seed обнуляет заранее собранный anti-hash тест ---
struct SafeHash {
    uint64_t seed;
    explicit SafeHash(uint64_t s = 0) : seed(s) {}
    size_t operator()(long long x) const { return (size_t)safe_hash_int((uint64_t)x + seed); }
};

// --- A.3. Хеш для pair: наивное (h1 << 32) | h2 плохо — младшие биты полей
// уезжают в старшие разряды, а в бакет идут младшие. Нужен второй проход mix. ---
struct HashPair {
    size_t operator()(const pair<long long, long long>& p) const {
        uint64_t h = safe_hash_int((uint64_t)p.first);
        h ^= (uint64_t)p.second + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return (size_t)safe_hash_int(h);
    }
};

// --- A.4. Хеш для vector<int>: порядко-зависимый fold, длина в конце ---
struct HashVector {
    size_t operator()(const vector<int>& v) const {
        uint64_t h = 0x9e3779b97f4a7c15ULL;
        for (int x : v) h = safe_hash_int(h ^ (uint64_t)(uint32_t)x);
        return (size_t)safe_hash_int(h ^ (uint64_t)v.size());
    }
};

// --- A.5. Настройка таблицы заранее: buckets ≈ n / max_load_factor ---
unordered_map<long long, int> configure_table(size_t n, float max_lf = 1.0f) {
    unordered_map<long long, int> t;
    t.max_load_factor(max_lf);
    t.reserve(n);
    return t;
}

// --- A.6. Статистика бакетов — инструмент отладки коллизий ---
struct BucketStats { size_t buckets = 0, nonempty = 0, max_chain = 0; double load = 0.0; };

template <typename Map>
BucketStats bucket_stats(const Map& m) {
    BucketStats s;
    s.buckets = m.bucket_count();
    s.load = m.load_factor();
    for (size_t i = 0; i < s.buckets; i++) {
        size_t c = 0;
        for (auto it = m.begin(i); it != m.end(i); ++it) c++;
        if (c) s.nonempty++;
        if (c > s.max_chain) s.max_chain = c;
    }
    return s;
}

// --- A.7. Гистограмма бакетов без таблицы: O(n) вместо O(n²) на уже
// деградировавшей цепочке. Гистограмма по hash % B — модель бакетов;
// стандарт не требует, чтобы unordered_map клал ключ именно в
// hash % bucket_count (libc++/libstdc++ могут совпадать или нет) — для
// диагностики распределения хеша, не контейнера ---
template <typename H>
BucketStats bucket_histogram(const vector<long long>& keys, size_t B, H h) {
    vector<int> cnt(B, 0);
    for (long long k : keys) cnt[h(k) % B]++;
    BucketStats s;
    s.buckets = B;
    s.load = (double)keys.size() / B;
    for (int c : cnt) {
        if (c) s.nonempty++;
        if ((size_t)c > s.max_chain) s.max_chain = c;
    }
    return s;
}

// =============================================================
// B. ПРАКТИЧЕСКИЕ ПАТТЕРНЫ
// =============================================================

// --- B.1. Мемоизация: кэш хранит длину уже пройденного хвоста Коллатца ---
long long collatz_steps(long long n, unordered_map<long long, long long>& memo,
                        long long& computed) {
    if (memo.empty()) memo[1] = 0;
    vector<long long> path;
    long long x = n;
    while (!memo.count(x)) {
        path.push_back(x);
        x = (x % 2 == 0) ? x / 2 : 3 * x + 1;
    }
    long long acc = memo[x];
    for (auto it = path.rbegin(); it != path.rend(); ++it) { memo[*it] = ++acc; computed++; }
    return memo[n];
}

// --- B.2. Дедупликация с подсчётом: (значение, частота) по возрастанию;
// O(n + k log k) вместо O(n log n) полной сортировки ---
vector<pair<int, int>> dedup_count(const vector<int>& v) {
    unordered_map<int, int> cnt;
    for (int x : v) cnt[x]++;
    vector<pair<int, int>> out(cnt.begin(), cnt.end());
    sort(out.begin(), out.end());
    return out;
}

// --- B.3. Группировка по значению хеша: остаются группы с |группа| > 1,
// т.е. ровно коллизии — отладочный инструмент ---
template <typename H>
vector<vector<long long>> group_by_hash(const vector<long long>& keys, H h) {
    unordered_map<size_t, vector<long long>> groups;
    for (long long k : keys) groups[h(k)].push_back(k);
    vector<vector<long long>> out;
    for (auto& [hv, v] : groups)
        if (v.size() > 1) { sort(v.begin(), v.end()); out.push_back(v); }
    sort(out.begin(), out.end());
    return out;
}

// --- B.4. Частотная подпись. ВАЖНО: одни частоты НЕ различают {1,1,2} и
// {1,2,2} (набор {1,2} у обоих) — в подпись входит само значение ---
vector<pair<int, int>> freq_signature(const vector<int>& v) {
    unordered_map<int, int> cnt;
    for (int x : v) cnt[x]++;
    vector<pair<int, int>> sig(cnt.begin(), cnt.end());
    sort(sig.begin(), sig.end());
    return sig;
}

// --- B.5. Двойной полиномиальный хеш: h(s) = Σ s[i]·b^(n-1-i) mod m;
// одна пара (m,b) даёт коллизии с ~n/m, две независимые — ~(n/m)² ---
struct DoubleHash {
    static constexpr long long M1 = 1000000007LL, M2 = 1000000009LL;
    static constexpr long long B1 = 131LL, B2 = 137LL;
    vector<long long> p1, p2, h1, h2;

    explicit DoubleHash(const string& s) {
        int n = s.size();
        p1.assign(n + 1, 1); p2.assign(n + 1, 1);
        h1.assign(n + 1, 0); h2.assign(n + 1, 0);
        for (int i = 0; i < n; i++) {
            p1[i + 1] = p1[i] * B1 % M1; p2[i + 1] = p2[i] * B2 % M2;
            h1[i + 1] = (h1[i] * B1 + (unsigned char)s[i]) % M1;
            h2[i + 1] = (h2[i] * B2 + (unsigned char)s[i]) % M2;
        }
    }

    // Хеш подстроки [l, l+len) — O(1) после O(n) подготовки
    pair<long long, long long> get(int l, int len) const {
        long long a = (h1[l + len] - h1[l] * p1[len] % M1 + M1) % M1;
        long long b = (h2[l + len] - h2[l] * p2[len] % M2 + M2) % M2;
        return {a, b};
    }
};

// Хеш всей строки двойным полиномом
pair<long long, long long> roll_hash2(const string& s) {
    return DoubleHash(s).get(0, (int)s.size());
}

// --- B.6. Равенство с точностью до циклического сдвига: k, если
// s[i] == t[(i+k) mod n] для всех i; -1, если сдвига нет ---
int rotation_shift(const string& s, const string& t) {
    int n = s.size();
    if ((int)t.size() != n) return -1;
    if (n == 0) return 0;
    DoubleHash ds(s), dt(t + t);
    auto target = ds.get(0, n);
    for (int k = 0; k < n; k++) {
        if (dt.get(k, n) != target) continue;
        bool ok = true;   // хеш — фильтр, решение даёт посимвольное сравнение
        for (int i = 0; i < n && ok; i++)
            if (s[i] != t[(i + k) % n]) ok = false;
        if (ok) return k;
    }
    return -1;
}

// =============================================================
// C. ИНЖЕНЕРНЫЕ АСПЕКТЫ
// =============================================================

// --- C.1. Ожидаемая длина цепочки при загрузке α: 1 + α/2 сравнений на
// успешный поиск; max_chain растёт как Θ(log n / log log n) ---
double expected_chain(double alpha) { return 1.0 + alpha / 2.0; }

// --- C.2. FNV-1a 64: классическая не перемешиваемая; для таблиц лучше
// SafeHash (см. A.2) ---
uint64_t fnv1a64(const string& s, uint64_t seed = 0xcbf29ce484222325ULL) {
    uint64_t h = seed;
    for (unsigned char c : s) { h ^= c; h *= 0x100000001b3ULL; }
    return h;
}

// --- C.3. Выбор хеш-функции под задачу ---
const char* choose_hash(bool adversarial_input, bool strings, bool cryptographic) {
    if (cryptographic) return "SHA-256 / BLAKE3 (криптостойкость)";
    if (adversarial_input) return "seed-перемешанный (splitmix64 / xxhash)";
    if (strings) return "FNV-1a / xxhash (быстро, не крипто)";
    return "std::hash достаточно для доверенных входов";
}

// --- C.4. Замер заполнения таблицы, мс ---
template <typename Map>
long long fill_ms(Map& m, const vector<long long>& keys) {
    auto t0 = chrono::steady_clock::now();
    for (long long k : keys) m[k] = 1;
    auto t1 = chrono::steady_clock::now();
    return chrono::duration_cast<chrono::milliseconds>(t1 - t0).count();
}

// =============================================================
// D. ЗАДАЧИ-ШАБЛОНЫ
// =============================================================

// --- D.1. Каноническая форма сдвига (алгоритм Бута) за O(n): массивы,
// равные с точностью до сдвига, дают один и тот же минимум ---
int min_rotation(const vector<int>& a) {
    int n = a.size();
    if (n <= 1) return 0;
    vector<int> s(a);
    s.insert(s.end(), a.begin(), a.end());
    int i = 0, ans = 0;
    while (i < n) {
        ans = i;
        int j = i + 1, k = i;
        while (j < 2 * n && s[k] <= s[j]) {
            if (s[k] < s[j]) k = i; else k++;
            j++;
        }
        while (i <= k) i += j - k;
    }
    return ans;
}

// --- D.2. Классы анаграмм: canonical form = отсортированная строка,
// ключ таблицы — vector<int> с хешем HashVector ---
vector<vector<string>> anagram_classes(const vector<string>& words) {
    unordered_map<vector<int>, vector<string>, HashVector> groups;
    for (const string& w : words) {
        vector<int> key(w.begin(), w.end());
        sort(key.begin(), key.end());
        groups[key].push_back(w);
    }
    vector<vector<string>> out;
    for (auto& [key, g] : groups) { sort(g.begin(), g.end()); out.push_back(g); }
    sort(out.begin(), out.end());
    return out;
}

}; // struct HashPractice

// =============================================================
// MAIN — демонстрация
// =============================================================
#ifdef HASHING_K_MAIN

string join_nums(const vector<long long>& v) {   // [5 15 25]
    string s = "[";
    for (size_t i = 0; i < v.size(); i++) s += (i ? " " : "") + to_string(v[i]);
    return s + "]";
}

string join_words(const vector<string>& v) {     // {abc, cba}
    string s = "{";
    for (size_t i = 0; i < v.size(); i++) s += (i ? ", " : "") + v[i];
    return s + "}";
}

int main() {
    HashPractice hp;
    const int N = 100000;

    cout << "=== A. ХЕШИРОВАНИЕ В C++ НА ПРАКТИКЕ ===\n";
    auto t1 = hp.configure_table(N, 1.0f), t2 = hp.configure_table(N, 0.7f),
         t3 = hp.configure_table(N, 2.0f);
    cout << "  reserve(100000): lf=1.0 → " << t1.bucket_count() << " (ожидаем 100003)"
         << ", lf=0.7 → " << t2.bucket_count() << " (ожидаем 142867)"
         << ", lf=2.0 → " << t3.bucket_count() << " (ожидаем 50021)"
         << "; load_factor до вставок = " << t1.load_factor() << " (ожидаем 0)\n";

    unordered_map<pair<long long, long long>, int, HashPractice::HashPair> mp;
    unordered_map<vector<int>, int, HashPractice::HashVector> mv;
    mp[{1, 2}] = 12; mp[{2, 1}] = 21; mv[{1, 2, 3}] = 123; mv[{3, 2, 1}] = 321;
    cout << "  pair(1,2)=" << mp[{1, 2}] << " (ожидаем 12), pair(2,1)=" << mp[{2, 1}]
         << " (ожидаем 21), vector{1,2,3}=" << mv[{1, 2, 3}] << " (ожидаем 123)"
         << ", vector{3,2,1}=" << mv[{3, 2, 1}] << " (ожидаем 321)"
         << "; hash(vector) различает порядок: "
         << (HashPractice::HashVector{}({1, 2, 3}) !=
             HashPractice::HashVector{}({3, 2, 1}) ? "да" : "нет")
         << " (ожидаем да)\n";

    cout << "\n=== B. ПРАКТИЧЕСКИЕ ПАТТЕРНЫ ===\n";
    long long naive = 0;
    for (int n = 1; n <= 20000; n++) {
        long long x = n, c = 0;
        while (x != 1) { x = (x % 2 == 0) ? x / 2 : 3 * x + 1; c++; }
        naive += c;
    }
    unordered_map<long long, long long> memo;
    long long computed = 0, total = 0;
    for (int n = 1; n <= 20000; n++) total += hp.collatz_steps(n, memo, computed);
    cout << "  Коллатц n=1..20000: наивно шагов=" << naive << " (ожидаем 1834634)"
         << ", с кэшем=" << total << " (ожидаем 1834634), реально вычислено="
         << computed << " (ожидаем 43347), экономия " << (double)naive / computed
         << "x (ожидаем 42.32)\n";

    auto dc = hp.dedup_count({1, 2, 2, 3, 3, 3, 4, 4, 4, 4});
    cout << "  дедупликация {1,2,2,3,3,3,4,4,4,4} → ";
    for (size_t i = 0; i < dc.size(); i++)
        cout << (i ? ", " : "") << dc[i].first << "×" << dc[i].second;
    cout << " (ожидаем 1×1, 2×2, 3×3, 4×4)\n";

    auto sa = hp.freq_signature({1, 1, 2}), sb = hp.freq_signature({1, 2, 2});
    cout << "  sig{1,1,2}=" << join_nums({sa[0].second, sa[1].second})
         << ", sig{1,2,2}=" << join_nums({sb[0].second, sb[1].second})
         << " → различаются: " << (sa != sb ? "да" : "нет") << " (ожидаем да)"
         << "; наборы частот {1,2} совпадают — поэтому значения входят в подпись\n";

    string s = "abcab";
    auto hs = hp.roll_hash2(s);
    cout << "  roll_hash2(\"abcab\") = (" << hs.first << ", " << hs.second << ")"
         << "; \"abcab\"→\"cabab\": k=" << hp.rotation_shift(s, "cabab")
         << " (ожидаем 3), →\"abcba\": k=" << hp.rotation_shift(s, "abcba")
         << " (ожидаем -1), →\"abcab\": k=" << hp.rotation_shift(s, "abcab")
         << " (ожидаем 0)\n";

    cout << "\n=== C. ИНЖЕНЕРНЫЕ АСПЕКТЫ ===\n";
    size_t B = hp.configure_table(N).bucket_count();
    vector<long long> seq, crafted;
    for (int i = 1; i <= N; i++) {
        seq.push_back(i);
        crafted.push_back((long long)i * (long long)B);
    }
    cout << "  anti-hash: N=" << N << ", bucket_count=" << B << "\n";

    unordered_map<long long, int> good;
    good.reserve(N);
    long long tg = hp.fill_ms(good, seq);
    auto sg = hp.bucket_stats(good);
    cout << "  1..N, std::hash: nonempty=" << sg.nonempty << " max_chain="
         << sg.max_chain << " (ожидаем 100000 и 1), " << tg << " мс\n";

    // Саму деградировавшую таблицу на N=100000 не строим (Θ(N²) ≈ 30 с):
    // гистограмма по hash % B считается за O(n) и даёт те же числа.
    auto hi_bad = hp.bucket_histogram(crafted, B, std::hash<long long>{});
    cout << "  i*B, std::hash: nonempty=" << hi_bad.nonempty << " max_chain="
         << hi_bad.max_chain << " (ожидаем 1 и " << N
         << ") — все ключи в одном бакете\n";

    auto hi_safe = hp.bucket_histogram(crafted, B, HashPractice::SafeHash{});
    unordered_map<long long, int, HashPractice::SafeHash> fixed;
    fixed.reserve(N);
    long long tf = hp.fill_ms(fixed, crafted);
    auto sf = hp.bucket_stats(fixed);
    cout << "  i*B, SafeHash: nonempty=" << sf.nonempty << " max_chain=" << sf.max_chain
         << " (ожидаем " << hi_safe.nonempty << " и " << hi_safe.max_chain << "), "
         << tf << " мс\n";

    // Деградация квадратична: каждая вставка просматривает всю цепочку,
    // поэтому время на удвоение N растёт ~4x — это и есть Θ(N²).
    long long t_prev = 0;
    for (int n : {10000, 20000}) {
        unordered_map<long long, int> bad;
        bad.reserve(n);
        size_t b2 = bad.bucket_count();
        vector<long long> c2;
        for (int i = 1; i <= n; i++) c2.push_back((long long)i * (long long)b2);
        long long t = hp.fill_ms(bad, c2);
        cout << "  i*B, std::hash, N=" << n << ": max_chain="
             << hp.bucket_stats(bad).max_chain << " (ожидаем " << n << "), " << t
             << " мс";
        if (t_prev) cout << ", рост " << (double)t / t_prev << "x (ожидаем ~4x)";
        cout << "\n";
        t_prev = t;
    }
    cout << "  ожидаемая цепочка при α=" << sg.load << ": "
         << hp.expected_chain(sg.load) << " (ожидаем 1.5); выбор функции: "
         << hp.choose_hash(true, false, false) << "\n";
    cout << "  FNV-1a(\"hello\") = " << hp.fnv1a64("hello")
         << " (ожидаем 11831194018420276491)\n";

    auto groups = hp.group_by_hash({5, 15, 25, 105, 205, 7, 17},
                                   [](long long x) { return (size_t)(x % 10); });
    cout << "  хеш = x % 10, коллизийных групп: " << groups.size() << " (ожидаем 2):";
    for (auto& g : groups) cout << " " << join_nums(g);
    cout << "\n";

    cout << "\n=== D. ЗАДАЧИ-ШАБЛОНЫ ===\n";
    vector<int> a = {1, 2, 3, 4, 5}, b = {4, 5, 1, 2, 3};
    int ra = hp.min_rotation(a), rb = hp.min_rotation(b);
    cout << "  min_rotation({1,2,3,4,5})=" << ra << " (ожидаем 0), "
         << "min_rotation({4,5,1,2,3})=" << rb << " (ожидаем 2), "
         << "min_rotation({3,1,2})=" << hp.min_rotation({3, 1, 2}) << " (ожидаем 1)\n";
    vector<int> ca(a.begin() + ra, a.end()), cb(b.begin() + rb, b.end());
    ca.insert(ca.end(), a.begin(), a.begin() + ra);
    cb.insert(cb.end(), b.begin(), b.begin() + rb);
    cout << "  канонические формы совпадают: " << (ca == cb ? "да" : "нет")
         << " (ожидаем да)\n";

    auto cls = hp.anagram_classes({"listen", "silent", "enlist", "google",
                                   "gooegl", "abc", "cba", "xyz"});
    cout << "  слов=8, классов=" << cls.size() << " (ожидаем 4)\n";
    for (auto& g : cls) cout << "    " << join_words(g) << "\n";
    return 0;
}
#endif

#endif // HASHING_K_CPP
