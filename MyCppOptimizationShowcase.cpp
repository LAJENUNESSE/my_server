/**
 * ██████╗  ██████╗ ██╗  ██╗    ██████╗ ██████╗ ██╗     ██╗     ███████╗███████╗
 * ██╔══██╗██╔═══██╗██║ ██╔╝    ██╔══██╗██╔══██╗██║     ██║     ██╔════╝██╔════╝
 * ██████╔╝██║   ██║█████╔╝     ██████╔╝██████╔╝██║     ██║     █████╗  ███████╗
 * ██╔══██╗██║   ██║██╔═██╗     ██╔═══╝ ██╔══██╗██║     ██║     ██╔══╝  ╚════██║
 * ██║  ██║╚██████╔╝██║  ██╗    ██║     ██║  ██║███████╗███████╗███████╗███████║
 * ╚═╝  ╚═╝ ╚═════╝ ╚═╝  ╚═╝    ╚═╝     ╚═╝  ╚═╝╚══════╝╚══════╝╚══════╝╚══════╝
 *
 */

#include <iostream>
#include <vector>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <immintrin.h> // SIMD
#include <coroutine>   // C++20 协程（如支持）
#include <thread>
#include <atomic>

// ========================
// 1. 位运算（Bit Manipulation）
// ========================
enum class Perm : uint8_t {
    None = 0,
    Read = 1 << 0,
    Write = 1 << 1,
    Exec = 1 << 2
};

constexpr Perm operator|(Perm a, Perm b) {
    return static_cast<Perm>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

constexpr bool operator&(Perm a, Perm b) {
    return (static_cast<uint8_t>(a) & static_cast<uint8_t>(b)) != 0;
}

void demo_bit_manipulation() {
    Perm flags = Perm::Read | Perm::Write;
    if (flags & Perm::Read) {
        std::cout << "[Bit Manipulation] Has Read Permission\n";
    }
}
// ✅ 优点：内存小、速度快； ❌ 缺点：可读性差，需封装

// ========================
// 2. 查表法（Lookup Table）
// ========================
constexpr int make_popcount_entry(uint8_t x) {
    int count = 0;
    for (int i = 0; i < 8; ++i) {
        if (x & (1 << i)) ++count;
    }
    return count;
}

constexpr int popcount_table[256] = [] {
    int table[256]{};
    for (int i = 0; i < 256; ++i) {
        table[i] = make_popcount_entry(static_cast<uint8_t>(i));
    }
    return table;
}();

int fast_popcount(uint32_t x) {
    return popcount_table[x & 0xFF] +
           popcount_table[(x >> 8) & 0xFF] +
           popcount_table[(x >> 16) & 0xFF] +
           popcount_table[(x >> 24) & 0xFF];
}

void demo_lookup_table() {
    uint32_t test = 0b10101010101010101010101010101010;
    std::cout << "[Lookup Table] Popcount: " << fast_popcount(test) << "\n";
}
// ✅ 优点：O(1) 极快； ❌ 缺点：占内存，缓存可能未命中

// ========================
// 3. SWAR（SIMD Within A Register）
// ========================
uint32_t swar_add_packed_bytes(uint32_t a, uint32_t b) {
    // 每8位一组，共4组，模拟并行加法
    uint32_t low = (a & 0x00FF00FF) + (b & 0x00FF00FF);
    uint32_t high = ((a >> 8) & 0x00FF00FF) + ((b >> 8) & 0x00FF00FF);
    return (low & 0x00FF00FF) | (high << 8);
}

void demo_swar() {
    uint32_t a = 0x01020304;
    uint32_t b = 0x05060708;
    uint32_t result = swar_add_packed_bytes(a, b);
    std::cout << "[SWAR] Result: 0x" << std::hex << result << std::dec << "\n";
}
// ✅ 优点：无SIMD时模拟并行； ❌ 缺点：可读性极差

// ========================
// 4. constexpr 编译期计算
// ========================
consteval int factorial(int n) {
    return n <= 1 ? 1 : n * factorial(n - 1);
}

void demo_constexpr() {
    constexpr int f5 = factorial(5);
    std::cout << "[constexpr] 5! = " << f5 << "\n";
}
// ✅ 优点：零运行时开销； ❌ 缺点：编译慢，调试难

// ========================
// 5. 模板递归展开（Unroll）
// ========================
template<int N>
struct Unroller {
    static void apply(int* arr) {
        arr[N-1] *= 2;
        Unroller<N-1>::apply(arr);
    }
};

template<>
struct Unroller<0> {
    static void apply(int*) {}
};

void demo_template_unroll() {
    int data[5] = {1, 2, 3, 4, 5};
    Unroller<5>::apply(data);
    std::cout << "[Template Unroll] ";
    for (int x : data) std::cout << x << " ";
    std::cout << "\n";
}
// ✅ 优点：循环展开零跳转； ❌ 缺点：代码膨胀，编译慢

// ========================
// 6. if constexpr（C++17）
// ========================
template<typename T>
void process_with_if_constexpr(T val) {
    if constexpr (std::is_integral_v<T>) {
        std::cout << "[if constexpr] Integer: " << val << "\n";
    } else if constexpr (std::is_floating_point_v<T>) {
        std::cout << "[if constexpr] Float: " << val << "\n";
    } else {
        std::cout << "[if constexpr] Other: " << val << "\n";
    }
}

void demo_if_constexpr() {
    process_with_if_constexpr(42);
    process_with_if_constexpr(3.14);
    process_with_if_constexpr("hello");
}
// ✅ 优点：零开销分支； ❌ 缺点：需C++17，不能用于运行时变量

// ========================
// 7. 内存对齐 + Padding（避免 false sharing）
// ========================
struct alignas(64) CacheLineAligned {
    std::atomic<int> data;
    char padding[64 - sizeof(std::atomic<int>)]; // 避免伪共享
};

void demo_cache_aligned() {
    CacheLineAligned obj;
    obj.data.store(42);
    std::cout << "[Cache Aligned] Data = " << obj.data.load() << "\n";
}
// ✅ 优点：提升多线程性能； ❌ 缺点：浪费内存

// ========================
// 8. placement new + 内存池
// ========================
class MyObject {
public:
    int value;
    MyObject(int v) : value(v) { std::cout << "MyObject(" << v << ") constructed\n"; }
    ~MyObject() { std::cout << "MyObject(" << value << ") destructed\n"; }
};

void demo_placement_new() {
    alignas(MyObject) char buffer[sizeof(MyObject)];
    MyObject* obj = new(buffer) MyObject(999);
    std::cout << "[Placement New] Value = " << obj->value << "\n";
    obj->~MyObject();
}
// ✅ 优点：零分配延迟； ❌ 缺点：手动析构，易出错

// ========================
// 9. 编译器内置函数（Builtin Intrinsics）
// ========================
void demo_builtin_intrinsics() {
#ifdef __GNUC__
    uint32_t x = 0b10101010101010101010101010101010;
    int count = __builtin_popcount(x);
    int lz = __builtin_clz(x);
    std::cout << "[Builtin] Popcount=" << count << ", LeadingZeros=" << lz << "\n";
#endif
}
// ✅ 优点：映射CPU指令； ❌ 缺点：平台相关

// ========================
// 10. SIMD 内部函数（SSE/AVX）
// ========================
void demo_simd() {
#ifdef __SSE2__
    alignas(16) int arr[8] = {1,2,3,4,5,6,7,8};
    __m128i a = _mm_load_si128((__m128i*)(arr + 0));
    __m128i b = _mm_load_si128((__m128i*)(arr + 4));
    __m128i sum = _mm_add_epi32(a, b);
    alignas(16) int result[4];
    _mm_store_si128((__m128i*)result, sum);
    std::cout << "[SIMD] Sum: ";
    for (int i = 0; i < 4; ++i) std::cout << result[i] << " ";
    std::cout << "\n";
#endif
}
// ✅ 优点：并行计算提速； ❌ 缺点：需对齐，跨平台差

// ========================
// 11. XOR 交换（纯炫技）
// ========================
void demo_xor_swap() {
    int a = 5, b = 10;
    std::cout << "[XOR Swap] Before: a=" << a << ", b=" << b << "\n";
    a ^= b;
    b ^= a;
    a ^= b;
    std::cout << "[XOR Swap] After: a=" << a << ", b=" << b << "\n";
}
// ✅ 优点：面试装X； ❌ 缺点：无性能优势，a=b时出错

// ========================
// 12. Duff's Device（魔鬼循环展开）
// ========================
void duff_device_copy(int* to, int* from, int count) {
    int n = (count + 7) / 8;
    switch (count % 8) {
        case 0: do { *to++ = *from++;
        case 7:      *to++ = *from++;
        case 6:      *to++ = *from++;
        case 5:      *to++ = *from++;
        case 4:      *to++ = *from++;
        case 3:      *to++ = *from++;
        case 2:      *to++ = *from++;
        case 1:      *to++ = *from++;
                } while (--n > 0);
    }
}

void demo_duff_device() {
    int src[] = {1,2,3,4,5};
    int dst[5];
    duff_device_copy(dst, src, 5);
    std::cout << "[Duff's Device] Copied: ";
    for (int x : dst) std::cout << x << " ";
    std::cout << "\n";
}
// ✅ 优点：极致展开； ❌ 缺点：反人类，现代编译器更优

// ========================
// 13. CRTP（静态多态）
// ========================
template<typename Derived>
struct BaseCRTP {
    void interface() {
        static_cast<Derived*>(this)->implementation();
    }
};

struct DerivedA : BaseCRTP<DerivedA> {
    void implementation() {
        std::cout << "[CRTP] DerivedA Implementation\n";
    }
};

void demo_crtp() {
    DerivedA a;
    a.interface();
}
// ✅ 优点：零成本多态； ❌ 缺点：模板膨胀

// ========================
// 14. C++20 协程（Coroutine） - 需要支持
// ========================
#if __cpp_lib_coroutine >= 201902L
struct Task {
    struct promise_type {
        int value_;
        Task get_return_object() { return {}; }
        std::suspend_never initial_suspend() { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_value(int value) { value_ = value; }
        void unhandled_exception() {}
    };
};

Task demo_coroutine() {
    std::cout << "[Coroutine] Started\n";
    co_return 42;
}
#endif

void demo_coroutines() {
#if __cpp_lib_coroutine >= 201902L
    auto coro = demo_coroutine();
    std::cout << "[Coroutine] Called (value handled in promise)\n";
#else
    std::cout << "[Coroutine] Not supported by compiler\n";
#endif
}
// ✅ 优点：异步同步写； ❌ 缺点：支持不全，调试难

// ========================
// 主函数：按需取消注释进行演示
// ========================
int main() {
    std::cout << "=== C++ Optimization & Show-off Techniques Demo ===\n\n";

    // 取消注释你想运行的演示 👇

    // demo_bit_manipulation();
    // demo_lookup_table();
    // demo_swar();
    // demo_constexpr();
    // demo_template_unroll();
    // demo_if_constexpr();
    // demo_cache_aligned();
    // demo_placement_new();
    // demo_builtin_intrinsics();
    // demo_simd();
    // demo_xor_swap();
    // demo_duff_device();
    // demo_crtp();
    // demo_coroutines();

    std::cout << "\n✅ 取消对应 demo_xxx() 的注释来运行特定技巧演示\n";
    std::cout << "🎯 编译命令建议：g++ -std=c++20 -O2 -march=native MyCppOptimizationShowcase.cpp -o demo\n";

    return 0;
}