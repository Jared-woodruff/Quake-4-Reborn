// rt.h - Minimal runtime for Quake 4 Reborn.
//
// The launcher is built WITHOUT the Microsoft C runtime so that a single x86
// binary built with a modern MSVC toolset still runs on Windows XP SP3 and
// every later Windows. Only Win32 APIs that exist on XP may be imported
// statically; anything newer must be loaded with GetProcAddress (see sys.h).
//
// This header provides: fixed-size integer types, heap helpers, a small
// growable array (Vec), a UTF-8 string (Str), x87 math helpers and string
// utilities. Nothing here may call into the CRT.
#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501   // Windows XP: hides newer APIs at compile time
#endif
#ifndef WINVER
#define WINVER 0x0501
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vcruntime_string.h>   // declarations only, implementations in rt.cpp
#include <stdarg.h>   // header-only (va_list macros); no CRT code is linked

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned __int64   u64;
typedef signed char        i8;
typedef short              i16;
typedef int                i32;
typedef __int64            i64;

#ifndef __PLACEMENT_NEW_INLINE
#define __PLACEMENT_NEW_INLINE
inline void* operator new(size_t, void* p) noexcept { return p; }
inline void operator delete(void*, void*) noexcept {}
#endif

// ---------------------------------------------------------------- memory
_Ret_notnull_ void* mem_alloc(size_t n);            // never returns null (aborts on OOM)
_Ret_notnull_ void* mem_allocz(size_t n);           // zero-filled
_Ret_notnull_ void* mem_realloc(void* p, size_t n);
void  mem_free(void* p);
[[noreturn]] void rt_fatal(const char* msg);      // message box + ExitProcess

template <class T> inline T&& mv(T& x) { return static_cast<T&&>(x); }
template <class T> inline T rt_min(T a, T b) { return a < b ? a : b; }
template <class T> inline T rt_max(T a, T b) { return a > b ? a : b; }
template <class T> inline T rt_clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
template <class T> inline void rt_swap(T& a, T& b) { T t(mv(a)); a = mv(b); b = mv(t); }
#define COUNTOF(a) ((int)(sizeof(a) / sizeof((a)[0])))

// ---------------------------------------------------------------- math
// The release build uses /arch:SSE: scalar float maths in SSE registers, which
// every CPU that can run Quake 4 has (Pentium III / Athlon XP and later; the
// game itself needs a Pentium 4 or Athlon XP). SSE2 is NOT assumed, so XP-era
// Athlon XPs work. Float -> int conversions are then single instructions
// (cvtss2si); on x87 they switch the FPU rounding mode, which is very slow in
// per-pixel loops. SSE1 converts only to 32-bit signed int, so a cast to u32 or
// to a 64-bit type still calls the x87 helper _ftol2 (u64 doesn't link at all):
// convert with these and cast the int, for values below 2^31 that aren't NaN.
// The #else versions are left from an /arch:IA32 build, which no longer
// compiles: f_itrunc and dds.cpp's compressor need SSE.
// The CRT math library is not linked; transcendental functions use x87.
static const float PI_F = 3.14159265358979f;
inline float f_abs(float x) { return x < 0 ? -x : x; }
float f_sin(float x);
float f_cos(float x);
float f_atan2(float y, float x);
float f_pow(float b, float e);
float f_exp(float x);
float f_log2(float x);
float f_fmod(float a, float b);
#if defined(_M_IX86_FP) && _M_IX86_FP >= 1
#include <xmmintrin.h>   // SSE1 intrinsics only (header-only)
#define RT_SSE_MATH 1
inline int f_iround(float x) { return _mm_cvt_ss2si(_mm_set_ss(x)); }   // nearest, ties to even (like fistp)
inline int f_itrunc(float x) { return _mm_cvtt_ss2si(_mm_set_ss(x)); }
inline int f_ifloor(float x) { int i = f_itrunc(x); return i - (x < (float)i ? 1 : 0); }
inline int f_iceil(float x) { int i = f_itrunc(x); return i + (x > (float)i ? 1 : 0); }
// |x| >= 2^23 is already integral (and would overflow an int beyond 2^31)
inline float f_floor(float x) { return f_abs(x) < 8388608.0f ? (float)f_ifloor(x) : x; }
inline float f_ceil(float x) { return f_abs(x) < 8388608.0f ? (float)f_iceil(x) : x; }
inline float f_sqrt(float x) { return x > 0 ? _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))) : 0; }
#else
float f_sqrt(float x);
float f_floor(float x);
float f_ceil(float x);
int   f_iround(float x);            // round to nearest
int   f_ifloor(float x);
#endif
inline float f_lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float f_clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline float f_smooth(float t) { t = f_clamp01(t); return t * t * (3 - 2 * t); }
// Frame-rate independent exponential approach: move cur toward target.
float f_approach(float cur, float target, float speed, float dt);

// ---------------------------------------------------------------- C strings
int  str_len(const char* s);
int  wstr_len(const wchar_t* s);
int  str_cmp(const char* a, const char* b);
int  str_icmp(const char* a, const char* b);           // ASCII case-insensitive
int  str_nicmp(const char* a, const char* b, int n);
bool str_eq(const char* a, const char* b);
bool str_ieq(const char* a, const char* b);
bool str_istarts(const char* s, const char* prefix);
const char* str_ifind(const char* hay, const char* needle);
char to_lower(char c);
char to_upper(char c);
bool is_space(char c);
bool is_digit(char c);
int  parse_int(const char* s, int def = 0, bool* ok = 0);
float parse_float(const char* s, float def = 0, bool* ok = 0);
void str_copy(char* dst, int cap, const char* src);

// ---------------------------------------------------------------- Vec
template <class T>
struct Vec {
    T*  d = 0;
    int n = 0;
    int cap = 0;

    Vec() {}
    Vec(const Vec& o) { *this = o; }
    Vec(Vec&& o) noexcept : d(o.d), n(o.n), cap(o.cap) { o.d = 0; o.n = o.cap = 0; }
    ~Vec() { clear(); mem_free(d); }
    Vec& operator=(const Vec& o) {
        if (this != &o) {
            clear();
            reserve(o.n);
            for (int i = 0; i < o.n; i++) new (&d[i]) T(o.d[i]);
            n = o.n;
        }
        return *this;
    }
    Vec& operator=(Vec&& o) noexcept {
        if (this != &o) {
            clear(); mem_free(d);
            d = o.d; n = o.n; cap = o.cap;
            o.d = 0; o.n = o.cap = 0;
        }
        return *this;
    }
    void reserve(int c) {
        if (c <= cap) return;
        const int limit = (int)(0x7FFFFFFFu / sizeof(T));
        if (c > limit) rt_fatal("The requested array is too large.");
        int nc = cap > limit / 2 ? c : cap ? cap * 2 : 8;
        if (nc < c) nc = c;
        T* nd = (T*)mem_alloc(sizeof(T) * nc);
        for (int i = 0; i < n; i++) { new (&nd[i]) T(mv(d[i])); d[i].~T(); }
        mem_free(d);
        d = nd; cap = nc;
    }
    T& push(const T& v) {
        if (n == cap) { T tmp(v); reserve(n + 1); new (&d[n]) T(mv(tmp)); }
        else new (&d[n]) T(v);
        return d[n++];
    }
    T& push(T&& v) {
        if (n == cap) { T tmp(mv(v)); reserve(n + 1); new (&d[n]) T(mv(tmp)); }
        else new (&d[n]) T(mv(v));
        return d[n++];
    }
    T& push() { reserve(n + 1); new (&d[n]) T(); return d[n++]; }
    void insert(int at, const T& v) {
        T tmp(v);
        reserve(n + 1);
        new (&d[n]) T();
        for (int i = n; i > at; i--) d[i] = mv(d[i - 1]);
        d[at] = mv(tmp);
        n++;
    }
    void remove(int at) {
        for (int i = at; i < n - 1; i++) d[i] = mv(d[i + 1]);
        d[--n].~T();
    }
    void pop() { d[--n].~T(); }
    void clear() { for (int i = 0; i < n; i++) d[i].~T(); n = 0; }
    void resize(int c) { reserve(c); while (n < c) new (&d[n++]) T(); while (n > c) d[--n].~T(); }
    T& operator[](int i) { return d[i]; }
    const T& operator[](int i) const { return d[i]; }
    T& back() { return d[n - 1]; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
    T* begin() { return d; }
    T* end() { return d + n; }
    const T* begin() const { return d; }
    const T* end() const { return d + n; }
};

// Simple insertion/merge sort helper (stable). less(a,b) -> bool.
template <class T, class F>
void vec_sort(Vec<T>& v, F less) {
    for (int i = 1; i < v.n; i++) {
        T x(mv(v.d[i]));
        int j = i - 1;
        while (j >= 0 && less(x, v.d[j])) { v.d[j + 1] = mv(v.d[j]); j--; }
        v.d[j + 1] = mv(x);
    }
}

// ---------------------------------------------------------------- Str (UTF-8)
struct Str {
    char* p = 0;
    int n = 0;
    int cap = 0;

    Str() {}
    Str(const char* s) { append(s); }
    Str(const char* s, int len) { append(s, len); }
    Str(const Str& o) { append(o.p, o.n); }
    Str(Str&& o) noexcept : p(o.p), n(o.n), cap(o.cap) { o.p = 0; o.n = o.cap = 0; }
    ~Str() { mem_free(p); }
    Str& operator=(const Str& o) { if (this != &o) { n = 0; append(o.p, o.n); } return *this; }
    Str& operator=(Str&& o) noexcept {
        if (this != &o) { mem_free(p); p = o.p; n = o.n; cap = o.cap; o.p = 0; o.n = o.cap = 0; }
        return *this;
    }
    Str& operator=(const char* s) { if (s != p) { n = 0; append(s); } return *this; }

    const char* c() const { return p ? p : ""; }
    int len() const { return n; }
    bool empty() const { return n == 0; }
    void clear() { n = 0; if (p) p[0] = 0; }
    _Post_satisfies_(p != nullptr) void reserve(int c);
    Str& append(const char* s, int len = -1);
    Str& append_char(char ch) { char b[2] = { ch, 0 }; return append(b, 1); }
    Str& operator+=(const char* s) { return append(s); }
    Str& operator+=(const Str& s) { return append(s.p, s.n); }
    Str& operator+=(char ch) { return append_char(ch); }
    char operator[](int i) const { return p ? p[i] : 0; }
    bool eq(const char* s) const { return str_eq(c(), s); }
    bool ieq(const char* s) const { return str_ieq(c(), s); }
    bool operator==(const char* s) const { return eq(s); }
    bool operator==(const Str& s) const { return n == s.n && str_eq(c(), s.c()); }
    bool operator!=(const char* s) const { return !eq(s); }
    bool operator!=(const Str& s) const { return !(*this == s); }
    Str sub(int start, int len = -1) const;
    int find(const char* s, int from = 0) const;
    int find_char(char ch, int from = 0) const;
    int rfind_char(char ch) const;
    bool starts_with(const char* s) const;
    bool istarts_with(const char* s) const { return str_istarts(c(), s); }
    bool ends_with(const char* s) const;
    Str lower() const;
    Str upper() const;
    Str trim() const;
    int to_int(int def = 0) const { return parse_int(c(), def); }
    float to_float(float def = 0) const { return parse_float(c(), def); }
    void truncate(int len) { if (len < n) { n = len; p[n] = 0; } }
    static Str fmt(const char* f, ...);
};
Str operator+(const Str& a, const char* b);
Str operator+(const Str& a, const Str& b);
Str operator+(const char* a, const Str& b);

// printf-style formatting: %d %i %u %x %X %c %s %f %g %% with width,
// '-' (left align), '0' (zero pad) and .precision for %f/%g/%s.
int  fmt_v(char* buf, int cap, const char* f, va_list ap);
int  fmt_buf(char* buf, int cap, const char* f, ...);
Str  str_from_float(float v, int maxDecimals = 5);   // compact cvar-style ("0.66667", "2", "1.2")
Str  str_from_int(int v);

// UTF-8 <-> UTF-16 conversion helpers (MultiByteToWideChar, XP-safe).
struct WBuf {
    wchar_t* w = 0;
    explicit WBuf(const char* utf8);
    explicit WBuf(const Str& utf8) : WBuf(utf8.c()) {}
    WBuf(const WBuf&) = delete;
    WBuf& operator=(const WBuf&) = delete;
    ~WBuf() { mem_free(w); }
    const wchar_t* c() const { return w ? w : L""; }
    operator const wchar_t*() const { return c(); }
};
Str str_from_wide(const wchar_t* w, int len = -1);
Str str_from_acp(const char* s, int len = -1);    // system ANSI code page -> UTF-8
Str str_to_acp(const char* utf8);                 // UTF-8 -> system ANSI code page bytes
u32 utf8_decode(const char*& s);                  // returns codepoint, advances s

// FNV-1a hash.
u32 hash_str(const char* s, u32 seed = 2166136261u);
u32 hash_istr(const char* s, u32 seed = 2166136261u);

// String -> int map: open addressing, keys compared exactly.
struct StrMap {
    Vec<int> slot;
    Vec<Str> keys;        // in the order they were added
    Vec<int> vals;
    u32 mask = 0;

    void rehash(int cap);                 // cap: a power of two, more than twice the keys
    int find(const char* k) const;        // index into keys, or -1
    int get(const char* k) const { int s = find(k); return s < 0 ? -1 : vals[s]; }
    // Inserts; an existing key keeps its value unless replace.
    void put(const char* k, int v, bool replace);
};

// Process entry point implemented by the application.
int app_main();
