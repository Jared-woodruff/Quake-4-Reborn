// rt.cpp - CRT replacement: process entry, heap, compiler helpers, math,
// strings and formatting. See rt.h for why there is no CRT.
#include "rt.h"
#include <intrin.h>   // __stosb / __movsb intrinsics (header only)

extern "C" int _fltused = 0;

// ============================================================ compiler helpers
#pragma function(memset, memcpy, memcmp, memmove)

extern "C" _Use_decl_annotations_ void* __cdecl memset(void* d, int c, size_t n) {
    __stosb((unsigned char*)d, (unsigned char)c, n);
    return d;
}

extern "C" _Use_decl_annotations_ void* __cdecl memcpy(void* d, const void* s, size_t n) {
    __movsb((unsigned char*)d, (const unsigned char*)s, n);
    return d;
}

extern "C" _Use_decl_annotations_ void* __cdecl memmove(void* d, const void* s, size_t n) {
    unsigned char* dp = (unsigned char*)d;
    const unsigned char* sp = (const unsigned char*)s;
    if (dp == sp || n == 0) return d;
    if (dp < sp || dp >= sp + n) {
        __movsb(dp, sp, n);
    } else {
        volatile unsigned char* vd = dp;   // volatile: keep the compiler from emitting memmove
        for (size_t i = n; i-- > 0;) vd[i] = sp[i];
    }
    return d;
}

extern "C" _Use_decl_annotations_ int __cdecl memcmp(const void* a, const void* b, size_t n) {
    const unsigned char* x = (const unsigned char*)a;
    const unsigned char* y = (const unsigned char*)b;
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

extern "C" int __cdecl _purecall() {
    rt_fatal("Internal error: pure virtual function call.");
    return 0;
}

#if defined(_M_IX86)
// Float/double -> 64-bit integer with truncation. MSVC emits calls to these for
// every (int)x cast when compiling x87 code. Input in ST(0) (popped), result in
// EDX:EAX. Implemented by temporarily switching the x87 rounding mode.
extern "C" __declspec(naked) void _ftol2() {
    __asm {
        sub     esp, 12
        fnstcw  word ptr [esp + 8]
        mov     ax, word ptr [esp + 8]
        or      ax, 0C00h
        mov     word ptr [esp + 10], ax
        fldcw   word ptr [esp + 10]
        fistp   qword ptr [esp]
        fldcw   word ptr [esp + 8]
        mov     eax, dword ptr [esp]
        mov     edx, dword ptr [esp + 4]
        add     esp, 12
        ret
    }
}
extern "C" __declspec(naked) void _ftol2_sse() { __asm jmp _ftol2 }
extern "C" __declspec(naked) void _ftol() { __asm jmp _ftol2 }

// Stack probe for functions with more than a page of locals (MSVC chkstk.asm).
extern "C" __declspec(naked) void _chkstk() {
    __asm {
        push    ecx
        lea     ecx, [esp + 4]
        sub     ecx, eax
        sbb     eax, eax
        not     eax
        and     ecx, eax
        mov     eax, esp
        and     eax, 0FFFFF000h
    cs10:
        cmp     ecx, eax
        jb      cs20
        mov     eax, ecx
        pop     ecx
        xchg    esp, eax
        mov     eax, dword ptr [eax]
        mov     dword ptr [esp], eax
        ret
    cs20:
        sub     eax, 1000h
        test    dword ptr [eax], eax
        jmp     cs10
    }
}

// 64-bit multiply (A * B), arguments on the stack, callee pops 16 bytes.
extern "C" __declspec(naked) void _allmul() {
    __asm {
        mov     eax, dword ptr [esp + 8]
        mov     ecx, dword ptr [esp + 16]
        or      ecx, eax
        mov     ecx, dword ptr [esp + 12]
        jnz     hard
        mov     eax, dword ptr [esp + 4]
        mul     ecx
        ret     16
    hard:
        push    ebx
        mul     ecx
        mov     ebx, eax
        mov     eax, dword ptr [esp + 8]
        mul     dword ptr [esp + 20]
        add     ebx, eax
        mov     eax, dword ptr [esp + 8]
        mul     ecx
        add     edx, ebx
        pop     ebx
        ret     16
    }
}

// 64-bit shifts: value in EDX:EAX, count in CL.
extern "C" __declspec(naked) void _allshl() {
    __asm {
        cmp     cl, 64
        jae     retzero
        cmp     cl, 32
        jae     more32
        shld    edx, eax, cl
        shl     eax, cl
        ret
    more32:
        mov     edx, eax
        xor     eax, eax
        and     cl, 31
        shl     edx, cl
        ret
    retzero:
        xor     eax, eax
        xor     edx, edx
        ret
    }
}
extern "C" __declspec(naked) void _aullshr() {
    __asm {
        cmp     cl, 64
        jae     retzero
        cmp     cl, 32
        jae     more32
        shrd    eax, edx, cl
        shr     edx, cl
        ret
    more32:
        mov     eax, edx
        xor     edx, edx
        and     cl, 31
        shr     eax, cl
        ret
    retzero:
        xor     eax, eax
        xor     edx, edx
        ret
    }
}
extern "C" __declspec(naked) void _allshr() {
    __asm {
        cmp     cl, 64
        jae     retsign
        cmp     cl, 32
        jae     more32
        shrd    eax, edx, cl
        sar     edx, cl
        ret
    more32:
        mov     eax, edx
        sar     edx, 31
        and     cl, 31
        sar     eax, cl
        ret
    retsign:
        sar     edx, 31
        mov     eax, edx
        ret
    }
}
#endif

// ============================================================ heap / new
static HANDLE g_heap;

static HANDLE heap() {
    if (!g_heap) g_heap = GetProcessHeap();
    return g_heap;
}

[[noreturn]] void rt_fatal(const char* msg) {
    MessageBoxA(0, msg, "Quake 4 Reborn", MB_OK | MB_ICONERROR);
    ExitProcess(3);
}

_Use_decl_annotations_ void* mem_alloc(size_t n) {
    void* p = HeapAlloc(heap(), 0, n ? n : 1);
    if (!p) rt_fatal("Out of memory.");
    return p;
}

_Use_decl_annotations_ void* mem_allocz(size_t n) {
    void* p = HeapAlloc(heap(), HEAP_ZERO_MEMORY, n ? n : 1);
    if (!p) rt_fatal("Out of memory.");
    return p;
}

_Use_decl_annotations_ void* mem_realloc(void* p, size_t n) {
    if (!p) return mem_alloc(n);
    void* q = HeapReAlloc(heap(), 0, p, n ? n : 1);
    if (!q) rt_fatal("Out of memory.");
    return q;
}

void mem_free(void* p) {
    if (p) HeapFree(heap(), 0, p);
}

void* __cdecl operator new(size_t n) { return mem_alloc(n); }
void* __cdecl operator new[](size_t n) { return mem_alloc(n); }
void __cdecl operator delete(void* p) noexcept { mem_free(p); }
void __cdecl operator delete[](void* p) noexcept { mem_free(p); }
void __cdecl operator delete(void* p, size_t) noexcept { mem_free(p); }
void __cdecl operator delete[](void* p, size_t) noexcept { mem_free(p); }

// ============================================================ static init / entry
typedef void(__cdecl* PVFV)(void);
#pragma section(".CRT$XCA", long, read)
#pragma section(".CRT$XCZ", long, read)
extern "C" __declspec(allocate(".CRT$XCA")) PVFV __xc_a[] = { 0 };
extern "C" __declspec(allocate(".CRT$XCZ")) PVFV __xc_z[] = { 0 };
#pragma comment(linker, "/merge:.CRT=.rdata")

static PVFV g_atexit[128];
static int g_natexit;

extern "C" int __cdecl atexit(PVFV f) {
    if (g_natexit >= COUNTOF(g_atexit)) return -1;
    g_atexit[g_natexit++] = f;
    return 0;
}

extern "C" void __cdecl rt_entry() {
#if RT_SSE_MATH
    // Built with /arch:SSE: say so plainly instead of crashing on an older CPU.
    // Integer-only code up to here; no SSE instruction has run yet.
    if (!IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE)) {
        MessageBoxA(0, "Quake 4 Reborn needs a processor with SSE (Pentium III, Athlon XP or newer).",
                    "Quake 4 Reborn", MB_ICONERROR);
        ExitProcess(1);
    }
#endif
    heap();
    for (PVFV* p = __xc_a; p < __xc_z; ++p)
        if (*p) (*p)();
    int rc = app_main();
    // No destructors: a thread the shutdown didn't wait for may still use the globals.
    ExitProcess((UINT)rc);
}

// ============================================================ math
#if defined(_M_IX86)
#if !RT_SSE_MATH
float f_sqrt(float x) {
    if (x <= 0) return 0;
    __asm { fld x
            fsqrt
            fstp x }
    return x;
}
#endif
float f_sin(float x) { __asm { fld x
                               fsin
                               fstp x } return x; }
float f_cos(float x) { __asm { fld x
                               fcos
                               fstp x } return x; }
float f_atan2(float y, float x) {
    __asm { fld y
            fld x
            fpatan
            fstp y }
    return y;
}
static double d_round_mode(double x, unsigned short rc) {
    unsigned short cw, cw2;
    __asm {
        fnstcw  cw
        mov     ax, cw
        and     ax, 0F3FFh
        or      ax, rc
        mov     cw2, ax
        fldcw   cw2
        fld     x
        frndint
        fstp    x
        fldcw   cw
    }
    return x;
}
static double d_floor(double x) { return d_round_mode(x, 0x0400); }
#if !RT_SSE_MATH
float f_floor(float x) { return (float)d_round_mode(x, 0x0400); }
float f_ceil(float x) { return (float)d_round_mode(x, 0x0800); }
int f_iround(float x) {
    int i;
    __asm { fld x
            fistp i }
    return i;
}
#endif
static float f_exp2(float x) {
    __asm {
        fld     x
        fld     st(0)
        frndint
        fsub    st(1), st
        fxch
        f2xm1
        fld1
        faddp   st(1), st
        fscale
        fstp    st(1)
        fstp    x
    }
    return x;
}
float f_log2(float x) {
    if (x <= 0) return -1e30f;
    __asm { fld1
            fld x
            fyl2x
            fstp x }
    return x;
}
float f_fmod(float a, float b) {
    if (b == 0) return 0;
    __asm {
        fld     b
        fld     a
    again:
        fprem
        fnstsw  ax
        sahf
        jp      again
        fstp    st(1)
        fstp    a
    }
    return a;
}
#else
#error "Quake 4 Reborn targets x86 (32-bit) only."
#endif

#if !RT_SSE_MATH
int f_ifloor(float x) { return f_iround(f_floor(x)); }
#endif
float f_exp(float x) {
    if (x < -80) return 0;
    if (x > 80) x = 80;
    return f_exp2(x * 1.44269504f);
}
float f_pow(float b, float e) {
    if (b <= 0) return 0;
    if (e == 0) return 1;
    float l = e * f_log2(b);
    if (l < -120) return 0;
    if (l > 120) l = 120;
    return f_exp2(l);
}
float f_approach(float cur, float target, float speed, float dt) {
    float k = 1.0f - f_exp(-speed * dt);
    return cur + (target - cur) * k;
}

// ============================================================ C strings
int str_len(const char* s) { int n = 0; if (s) while (s[n]) n++; return n; }
int wstr_len(const wchar_t* s) { int n = 0; if (s) while (s[n]) n++; return n; }
char to_lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
char to_upper(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

int str_cmp(const char* a, const char* b) {
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
int str_icmp(const char* a, const char* b) {
    if (!a) a = "";
    if (!b) b = "";
    for (;;) {
        char x = to_lower(*a), y = to_lower(*b);
        if (x != y || !x) return (unsigned char)x - (unsigned char)y;
        a++; b++;
    }
}
int str_nicmp(const char* a, const char* b, int n) {
    if (!a) a = "";
    if (!b) b = "";
    for (int i = 0; i < n; i++) {
        char x = to_lower(a[i]), y = to_lower(b[i]);
        if (x != y || !x) return (unsigned char)x - (unsigned char)y;
    }
    return 0;
}
bool str_eq(const char* a, const char* b) { return str_cmp(a, b) == 0; }
bool str_ieq(const char* a, const char* b) { return str_icmp(a, b) == 0; }
bool str_istarts(const char* s, const char* prefix) { return str_nicmp(s, prefix, str_len(prefix)) == 0; }
const char* str_ifind(const char* hay, const char* needle) {
    if (!hay || !needle) return 0;
    int n = str_len(needle);
    if (!n) return hay;
    for (; *hay; hay++)
        if (str_nicmp(hay, needle, n) == 0) return hay;
    return 0;
}
void str_copy(char* dst, int cap, const char* src) {
    if (cap <= 0) return;
    int i = 0;
    if (src) for (; src[i] && i < cap - 1; i++) dst[i] = src[i];
    dst[i] = 0;
}

int parse_int(const char* s, int def, bool* ok) {
    if (ok) *ok = false;
    if (!s) return def;
    while (is_space(*s)) s++;
    bool neg = false;
    if (*s == '-' || *s == '+') { neg = (*s == '-'); s++; }
    if (!is_digit(*s)) return def;
    int v = 0;
    while (is_digit(*s)) { v = v * 10 + (*s - '0'); s++; }
    if (ok) *ok = true;
    return neg ? -v : v;
}

float parse_float(const char* s, float def, bool* ok) {
    if (ok) *ok = false;
    if (!s) return def;
    while (is_space(*s)) s++;
    bool neg = false;
    if (*s == '-' || *s == '+') { neg = (*s == '-'); s++; }
    double v = 0;
    bool any = false;
    while (is_digit(*s)) { v = v * 10 + (*s - '0'); s++; any = true; }
    if (*s == '.') {
        s++;
        double scale = 0.1;
        while (is_digit(*s)) { v += (*s - '0') * scale; scale *= 0.1; s++; any = true; }
    }
    if (!any) return def;
    if (*s == 'e' || *s == 'E') {
        s++;
        bool eneg = false;
        if (*s == '-' || *s == '+') { eneg = (*s == '-'); s++; }
        int e = 0;
        while (is_digit(*s)) { if (e < 1000) e = e * 10 + (*s - '0'); s++; }   // 1000 is far past any double
        while (e-- > 0) v = eneg ? v / 10 : v * 10;
    }
    if (ok) *ok = true;
    return (float)(neg ? -v : v);
}

// ============================================================ formatting
namespace {
struct Sink {
    char* buf; int cap; int n;    // fixed buffer mode when buf != 0
    Str* str;                     // growable mode
    void put(char c) {
        if (str) { str->append_char(c); return; }
        if (n < cap - 1) buf[n] = c;
        n++;
    }
    void puts(const char* s, int len) { for (int i = 0; i < len; i++) put(s[i]); }
};

void pad(Sink& s, int count, char c) { while (count-- > 0) s.put(c); }

void emit_field(Sink& s, const char* txt, int len, int width, bool left, char padc) {
    if (!left) pad(s, width - len, padc);
    s.puts(txt, len);
    if (left) pad(s, width - len, ' ');
}

// Formats a non-negative double into digits; exact for values < 2^53.
int format_fixed(char* out, double v, int prec, bool trimZeros) {
    if (prec < 0) prec = 0;
    if (prec > 9) prec = 9;
    double p10 = 1;
    for (int i = 0; i < prec; i++) p10 *= 10;
    if (v > 4.0e15 / p10) v = 4.0e15 / p10;   // clamp absurd values
    double t = d_floor(v * p10 + 0.5);
    double ip = d_floor(t / p10);
    double fp = t - ip * p10;
    char tmp[32];
    int tn = 0;
    if (ip < 1) tmp[tn++] = '0';
    while (ip >= 1 && tn < 30) {
        double q = d_floor(ip / 10);
        int dg = (int)(ip - q * 10);
        tmp[tn++] = (char)('0' + (dg < 0 ? 0 : dg > 9 ? 9 : dg));
        ip = q;
    }
    int n = 0;
    while (tn > 0) out[n++] = tmp[--tn];
    if (prec > 0) {
        char fr[16];
        for (int i = prec - 1; i >= 0; i--) {
            double q = d_floor(fp / 10);
            int dg = (int)(fp - q * 10);
            fr[i] = (char)('0' + (dg < 0 ? 0 : dg > 9 ? 9 : dg));
            fp = q;
        }
        int fl = prec;
        if (trimZeros) while (fl > 0 && fr[fl - 1] == '0') fl--;
        if (fl > 0) {
            out[n++] = '.';
            for (int i = 0; i < fl; i++) out[n++] = fr[i];
        }
    }
    out[n] = 0;
    return n;
}

void fmt_core(Sink& s, const char* f, va_list ap) {
    for (; *f; f++) {
        if (*f != '%') { s.put(*f); continue; }
        f++;
        bool left = false;
        char padc = ' ';
        for (;; f++) {
            if (*f == '-') left = true;
            else if (*f == '0') padc = '0';
            else break;
        }
        int width = 0;
        while (is_digit(*f)) { width = width * 10 + (*f - '0'); f++; }
        int prec = -1;
        if (*f == '.') {
            f++;
            prec = 0;
            while (is_digit(*f)) { prec = prec * 10 + (*f - '0'); f++; }
        }
        char tmp[48];
        switch (*f) {
        case 'd': case 'i': {
            int v = va_arg(ap, int);
            unsigned int u = v < 0 ? 0u - (unsigned int)v : (unsigned int)v;
            int n = 0;
            char rev[16];
            do { rev[n++] = (char)('0' + u % 10); u /= 10; } while (u);
            int k = 0;
            if (v < 0) tmp[k++] = '-';
            while (n) tmp[k++] = rev[--n];
            emit_field(s, tmp, k, width, left, padc);
            break;
        }
        case 'u': case 'x': case 'X': {
            unsigned int u = va_arg(ap, unsigned int);
            unsigned int base = (*f == 'u') ? 10 : 16;
            const char* digs = (*f == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            int n = 0;
            char rev[16];
            do { rev[n++] = digs[u % base]; u /= base; } while (u);
            int k = 0;
            while (n) tmp[k++] = rev[--n];
            emit_field(s, tmp, k, width, left, padc);
            break;
        }
        case 'c': {
            tmp[0] = (char)va_arg(ap, int);
            emit_field(s, tmp, 1, width, left, ' ');
            break;
        }
        case 's': {
            const char* str = va_arg(ap, const char*);
            if (!str) str = "(null)";
            int len = str_len(str);
            if (prec >= 0 && len > prec) len = prec;
            emit_field(s, str, len, width, left, ' ');
            break;
        }
        case 'f': case 'g': {
            double v = va_arg(ap, double);
            int k = 0;
            if (v != v) { tmp[0] = 'n'; tmp[1] = 'a'; tmp[2] = 'n'; k = 3; }
            else {
                if (v < 0) { tmp[k++] = '-'; v = -v; }
                k += format_fixed(tmp + k, v, prec < 0 ? (*f == 'g' ? 5 : 6) : prec, *f == 'g');
            }
            emit_field(s, tmp, k, width, left, padc);
            break;
        }
        case '%': s.put('%'); break;
        case 0: return;
        default: s.put('%'); s.put(*f); break;
        }
    }
}
}  // namespace

int fmt_v(char* buf, int cap, const char* f, va_list ap) {
    Sink s = { buf, cap, 0, 0 };
    fmt_core(s, f, ap);
    if (cap > 0) buf[s.n < cap ? s.n : cap - 1] = 0;
    return s.n < cap ? s.n : cap - 1;
}

int fmt_buf(char* buf, int cap, const char* f, ...) {
    va_list ap;
    va_start(ap, f);
    int n = fmt_v(buf, cap, f, ap);
    va_end(ap);
    return n;
}

Str Str::fmt(const char* f, ...) {
    Str out;
    Sink s = { 0, 0, 0, &out };
    va_list ap;
    va_start(ap, f);
    fmt_core(s, f, ap);
    va_end(ap);
    return out;
}

Str str_from_float(float v, int maxDecimals) {
    char tmp[48];
    int k = 0;
    double d = v;
    if (d < 0) { tmp[k++] = '-'; d = -d; }
    k += format_fixed(tmp + k, d, maxDecimals, true);
    if (k == 2 && tmp[0] == '-' && tmp[1] == '0') return Str("0");
    return Str(tmp, k);
}

Str str_from_int(int v) { return Str::fmt("%d", v); }

// ============================================================ Str
_Use_decl_annotations_ void Str::reserve(int c) {
    if (c < 0 || c > 0x7FFFFFFE) rt_fatal("The requested text is too large.");
    if (c < cap) return;
    int nc = cap > 0x3FFFFFFF ? c + 1 : cap ? cap * 2 : 16;
    if (nc < c + 1) nc = c + 1;
    p = (char*)mem_realloc(p, nc);
    cap = nc;
}

Str& Str::append(const char* s, int len) {
    if (!s) s = "";
    if (len < 0) len = str_len(s);
    if (len > 0x7FFFFFFE - n) rt_fatal("The requested text is too large.");
    if (p && s >= p && s < p + cap) {   // appending from self
        Str tmp(s, len);
        return append(tmp.p, tmp.n);
    }
    reserve(n + len);
    if (len) memcpy(p + n, s, len);
    n += len;
    p[n] = 0;
    return *this;
}

Str Str::sub(int start, int len) const {
    if (start < 0) start = 0;
    if (start > n) start = n;
    if (len < 0 || len > n - start) len = n - start;
    return Str(c() + start, len);
}

int Str::find(const char* s, int from) const {
    int m = str_len(s);
    for (int i = from < 0 ? 0 : from; i + m <= n; i++)
        if (memcmp(p + i, s, m) == 0) return i;
    return -1;
}

int Str::find_char(char ch, int from) const {
    for (int i = from < 0 ? 0 : from; i < n; i++) if (p[i] == ch) return i;
    return -1;
}

int Str::rfind_char(char ch) const {
    for (int i = n - 1; i >= 0; i--) if (p[i] == ch) return i;
    return -1;
}

bool Str::starts_with(const char* s) const {
    int m = str_len(s);
    return m <= n && memcmp(c(), s, m) == 0;
}

bool Str::ends_with(const char* s) const {
    int m = str_len(s);
    return m <= n && memcmp(c() + n - m, s, m) == 0;
}

Str Str::lower() const { Str r(*this); for (int i = 0; i < r.n; i++) r.p[i] = to_lower(r.p[i]); return r; }
Str Str::upper() const { Str r(*this); for (int i = 0; i < r.n; i++) r.p[i] = to_upper(r.p[i]); return r; }

Str Str::trim() const {
    int a = 0, b = n;
    while (a < b && is_space(p[a])) a++;
    while (b > a && is_space(p[b - 1])) b--;
    return sub(a, b - a);
}

Str operator+(const Str& a, const char* b) { Str r(a); r += b; return r; }
Str operator+(const Str& a, const Str& b) { Str r(a); r += b; return r; }
Str operator+(const char* a, const Str& b) { Str r(a); r += b; return r; }

// ============================================================ encodings
WBuf::WBuf(const char* s) {
    if (!s) s = "";
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, 0, 0);
    if (n <= 0) n = 1;
    w = (wchar_t*)mem_alloc(n * sizeof(wchar_t));
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) <= 0) w[0] = 0;
}

Str str_from_wide(const wchar_t* w, int len) {
    Str r;
    if (!w) return r;
    if (len < 0) len = wstr_len(w);
    if (!len) return r;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, len, 0, 0, 0, 0);
    if (n <= 0) return r;
    r.reserve(n);
    WideCharToMultiByte(CP_UTF8, 0, w, len, r.p, n, 0, 0);
    r.n = n;
    r.p[n] = 0;
    return r;
}

Str str_from_acp(const char* s, int len) {
    if (!s) return Str();
    if (len < 0) len = str_len(s);
    if (!len) return Str();
    int wn = MultiByteToWideChar(CP_ACP, 0, s, len, 0, 0);
    if (wn <= 0) return Str(s, len);
    wchar_t* w = (wchar_t*)mem_alloc((wn + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_ACP, 0, s, len, w, wn);
    Str r = str_from_wide(w, wn);
    mem_free(w);
    return r;
}

Str str_to_acp(const char* utf8) {
    WBuf w(utf8);
    int wl = wstr_len(w.c());
    if (!wl) return Str();
    int n = WideCharToMultiByte(CP_ACP, 0, w.c(), wl, 0, 0, 0, 0);
    if (n <= 0) return Str(utf8);
    Str r;
    r.reserve(n);
    WideCharToMultiByte(CP_ACP, 0, w.c(), wl, r.p, n, 0, 0);
    r.n = n;
    r.p[n] = 0;
    return r;
}

u32 utf8_decode(const char*& s) {
    const unsigned char* u = (const unsigned char*)s;
    u32 c = u[0];
    if (c < 0x80) { s += 1; return c; }
    if ((c & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) { s += 2; return ((c & 0x1F) << 6) | (u[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
        s += 3;
        return ((c & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80 && (u[3] & 0xC0) == 0x80) {
        s += 4;
        return ((c & 0x07) << 18) | ((u[1] & 0x3F) << 12) | ((u[2] & 0x3F) << 6) | (u[3] & 0x3F);
    }
    s += 1;   // invalid byte: treat as Latin-1
    return c;
}

u32 hash_str(const char* s, u32 h) {
    if (s) for (; *s; s++) { h ^= (u8)*s; h *= 16777619u; }
    return h;
}

u32 hash_istr(const char* s, u32 h) {
    if (s) for (; *s; s++) { h ^= (u8)to_lower(*s); h *= 16777619u; }
    return h;
}

void StrMap::rehash(int cap) {
    slot.resize(cap);
    for (int i = 0; i < cap; i++) slot[i] = -1;
    mask = (u32)cap - 1;
    for (int k = 0; k < keys.n; k++) {
        u32 h = hash_str(keys[k].c()) & mask;
        while (slot[h] >= 0) h = (h + 1) & mask;
        slot[h] = k;
    }
}

int StrMap::find(const char* k) const {
    if (!slot.n) return -1;
    u32 h = hash_str(k) & mask;
    for (;;) {
        int s = slot[h];
        if (s < 0) return -1;
        if (str_eq(keys[s].c(), k)) return s;
        h = (h + 1) & mask;
    }
}

void StrMap::put(const char* k, int v, bool replace) {
    if ((keys.n + 1) * 2 > slot.n) rehash(slot.n ? slot.n * 2 : 1024);
    u32 h = hash_str(k) & mask;
    for (;;) {
        int s = slot[h];
        if (s < 0) { slot[h] = keys.n; keys.push(Str(k)); vals.push(v); return; }
        if (str_eq(keys[s].c(), k)) { if (replace) vals[s] = v; return; }
        h = (h + 1) & mask;
    }
}
