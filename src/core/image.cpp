#include "core/image.h"
#include "core/fs.h"

// ============================================================ inflate (RFC 1951)
// Canonical Huffman decoding in the style of zlib's "puff": small and exact.
namespace {
struct Bits {
    const u8* p; const u8* end;
    u32 buf = 0; int cnt = 0; bool err = false;
    u32 get(int n) {
        while (cnt < n) {
            if (p >= end) { err = true; return 0; }
            buf |= (u32)(*p++) << cnt;
            cnt += 8;
        }
        u32 v = buf & ((1u << n) - 1);
        buf >>= n;
        cnt -= n;
        return v;
    }
};
struct Huff { u16 count[16]; u16 sym[320]; };

int build(Huff& h, const u8* len, int n) {
    for (int i = 0; i < 16; i++) h.count[i] = 0;
    for (int i = 0; i < n; i++) h.count[len[i]]++;
    if (h.count[0] == n) return 0;
    int left = 1;
    for (int i = 1; i < 16; i++) { left <<= 1; left -= h.count[i]; if (left < 0) return -1; }
    u16 offs[16];
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h.count[i];
    for (int i = 0; i < n; i++) if (len[i]) h.sym[offs[len[i]]++] = (u16)i;
    return left;
}

int decode(Bits& b, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)b.get(1);
        int count = h.count[len];
        if (code - count < first) return h.sym[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
        if (b.err) return -1;
    }
    return -1;
}

const u16 LBASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
const u8  LEXT[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
const u16 DBASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
const u8  DEXT[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

bool codes(Bits& b, u8* dst, int dstLen, int& pos, const Huff& lc, const Huff& dc) {
    for (;;) {
        int s = decode(b, lc);
        if (s < 0) return false;
        if (s < 256) {
            if (pos >= dstLen) return false;
            dst[pos++] = (u8)s;
        } else if (s == 256) {
            return true;
        } else {
            s -= 257;
            if (s >= 29) return false;
            int len = LBASE[s] + (int)b.get(LEXT[s]);
            int ds = decode(b, dc);
            if (ds < 0 || ds >= 30) return false;
            int dist = DBASE[ds] + (int)b.get(DEXT[ds]);
            if (b.err || dist > pos || pos + len > dstLen) return false;
            for (int i = 0; i < len; i++, pos++) dst[pos] = dst[pos - dist];
        }
    }
}
}  // namespace

static Huff fixedL, fixedD;
static bool fixedInit = false;
static u32 crcTable[256];
static bool crcInit = false;
static void zfast_init();

// Builds the shared fixed-Huffman and CRC tables. Called once on the main
// thread at startup, before the worker threads that decode art exist.
void zlib_init() {
    if (!fixedInit) {
        u8 l[288];
        int i = 0;
        for (; i < 144; i++) l[i] = 8;
        for (; i < 256; i++) l[i] = 9;
        for (; i < 280; i++) l[i] = 7;
        for (; i < 288; i++) l[i] = 8;
        build(fixedL, l, 288);
        for (i = 0; i < 30; i++) l[i] = 5;
        build(fixedD, l, 30);
        zfast_init();
        fixedInit = true;
    }
    if (!crcInit) {
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            crcTable[i] = c;
        }
        crcInit = true;
    }
}

bool inflate_raw(const u8* src, int srcLen, u8* dst, int dstLen, int* outLen) {
    Bits b;
    b.p = src;
    b.end = src + srcLen;
    int pos = 0;
    if (!fixedInit) zlib_init();
    int last;
    do {
        last = (int)b.get(1);
        int type = (int)b.get(2);
        if (b.err) return false;
        if (type == 0) {
            b.buf = 0; b.cnt = 0;   // byte align
            if (b.end - b.p < 4) return false;
            int len = b.p[0] | (b.p[1] << 8);
            int nlen = b.p[2] | (b.p[3] << 8);
            if (len != (~nlen & 0xFFFF)) return false;
            b.p += 4;
            if (b.end - b.p < len || pos + len > dstLen) return false;
            memcpy(dst + pos, b.p, len);
            b.p += len;
            pos += len;
        } else if (type == 1) {
            if (!codes(b, dst, dstLen, pos, fixedL, fixedD)) return false;
        } else if (type == 2) {
            static const u8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            int nlen = (int)b.get(5) + 257, ndist = (int)b.get(5) + 1, ncode = (int)b.get(4) + 4;
            if (b.err || nlen > 286 || ndist > 30) return false;
            u8 lengths[320];
            for (int i = 0; i < 19; i++) lengths[order[i]] = i < ncode ? (u8)b.get(3) : 0;
            Huff lc, dc;
            if (build(lc, lengths, 19) != 0) return false;
            int idx = 0;
            while (idx < nlen + ndist) {
                int sym = decode(b, lc);
                if (sym < 0) return false;
                if (sym < 16) { lengths[idx++] = (u8)sym; continue; }
                int len = 0, rep;
                if (sym == 16) {
                    if (idx == 0) return false;
                    len = lengths[idx - 1];
                    rep = 3 + (int)b.get(2);
                } else if (sym == 17) rep = 3 + (int)b.get(3);
                else rep = 11 + (int)b.get(7);
                if (idx + rep > nlen + ndist) return false;
                while (rep--) lengths[idx++] = (u8)len;
            }
            if (lengths[256] == 0) return false;
            int e1 = build(lc, lengths, nlen);
            if (e1 < 0 || (e1 > 0 && nlen - lc.count[0] != 1)) return false;
            int e2 = build(dc, lengths + nlen, ndist);
            if (e2 < 0 || (e2 > 0 && ndist - dc.count[0] != 1)) return false;
            if (!codes(b, dst, dstLen, pos, lc, dc)) return false;
        } else {
            return false;
        }
        if (b.err) return false;
    } while (!last);
    if (outLen) *outLen = pos;
    return true;
}

// ============================================================ crc32 / adler32
u32 crc32_update(u32 crc, const u8* p, int n) {
    if (!crcInit) zlib_init();
    crc = ~crc;
    for (int i = 0; i < n; i++) crc = crcTable[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

// ============================================================ fast inflate
// Same format as inflate_raw, decoded with lookup tables: the first 9 bits of
// a code index a table that gives the symbol and its length at once; longer
// codes take a short search. This is what makes decoding Real-ESRGAN's big
// PNG files and the game's paks quick enough for a whole-game remaster.
namespace {
const int ZFAST = 9;
struct ZTable {
    u16 fast[1 << ZFAST];   // (length << 9) | symbol, 0 when the code is longer
    u16 firstcode[16];
    int maxcode[17];
    u16 firstsym[16];
    u8 size[288];
    u16 value[288];
};

inline int bitrev16(int n) {
    n = ((n & 0xAAAA) >> 1) | ((n & 0x5555) << 1);
    n = ((n & 0xCCCC) >> 2) | ((n & 0x3333) << 2);
    n = ((n & 0xF0F0) >> 4) | ((n & 0x0F0F) << 4);
    return ((n & 0xFF00) >> 8) | ((n & 0x00FF) << 8);
}

bool zbuild(ZTable& z, const u8* sizes, int num) {
    int count[17] = {}, next[16];
    memset(z.fast, 0, sizeof(z.fast));
    for (int i = 0; i < num; i++) count[sizes[i]]++;
    count[0] = 0;
    for (int i = 1; i < 16; i++) if (count[i] > (1 << i)) return false;
    int code = 0, k = 0;
    for (int i = 1; i < 16; i++) {
        next[i] = code;
        z.firstcode[i] = (u16)code;
        z.firstsym[i] = (u16)k;
        code += count[i];
        if (count[i] && code - 1 >= (1 << i)) return false;
        z.maxcode[i] = code << (16 - i);   // pre-shifted for the 16-bit compare
        code <<= 1;
        k += count[i];
    }
    z.maxcode[16] = 0x10000;
    for (int i = 0; i < num; i++) {
        int s = sizes[i];
        if (!s) continue;
        int c = next[s] - z.firstcode[s] + z.firstsym[s];
        z.size[c] = (u8)s;
        z.value[c] = (u16)i;
        if (s <= ZFAST) {
            for (int j = bitrev16(next[s]) >> (16 - s); j < (1 << ZFAST); j += 1 << s)
                z.fast[j] = (u16)((s << 9) | i);
        }
        next[s]++;
    }
    return true;
}

struct ZState {
    const u8* p; const u8* end; const u8* start;
    u32 buf; int cnt; int pad;       // pad: zero bytes fed after the end of the input
    u8* out; int pos, cap;
};

inline void zfill(ZState& s) {
    while (s.cnt <= 24) {
        u32 c = 0;
        if (s.p < s.end) c = *s.p++; else s.pad++;
        s.buf |= c << s.cnt;
        s.cnt += 8;
    }
}
inline u32 zbits(ZState& s, int n) {
    if (s.cnt < n) zfill(s);
    u32 v = s.buf & ((1u << n) - 1);
    s.buf >>= n;
    s.cnt -= n;
    return v;
}
inline bool zoverrun(const ZState& s) { return s.pad * 8 > s.cnt; }   // used bits that weren't there

int zdecode_slow(ZState& s, const ZTable& z) {
    int k = bitrev16((int)(s.buf & 0xFFFF)), len = ZFAST + 1;
    while (k >= z.maxcode[len]) len++;
    if (len >= 16) return -1;
    int b = (k >> (16 - len)) - z.firstcode[len] + z.firstsym[len];
    if (b >= 288 || z.size[b] != len) return -1;
    s.buf >>= len;
    s.cnt -= len;
    return z.value[b];
}
inline int zdecode(ZState& s, const ZTable& z) {
    if (s.cnt < 16) zfill(s);
    int b = z.fast[s.buf & ((1 << ZFAST) - 1)];
    if (b) {
        int len = b >> 9;
        s.buf >>= len;
        s.cnt -= len;
        return b & 511;
    }
    return zdecode_slow(s, z);
}

// One Huffman-coded block: ZINF_DONE at its end, ZINF_FULL, ZINF_ERROR.
int zblock(ZState& s, const ZTable& lz, const ZTable& dz) {
    u8* out = s.out;
    int pos = s.pos, cap = s.cap;
    for (;;) {
        int z = zdecode(s, lz);
        if (z < 256) {
            if (z < 0) return ZINF_ERROR;
            if (pos >= cap) { s.pos = pos; return ZINF_FULL; }
            out[pos++] = (u8)z;
            continue;
        }
        if (z == 256) { s.pos = pos; return zoverrun(s) ? ZINF_ERROR : ZINF_DONE; }
        z -= 257;
        if (z >= 29) return ZINF_ERROR;
        int len = LBASE[z] + (LEXT[z] ? (int)zbits(s, LEXT[z]) : 0);
        int d = zdecode(s, dz);
        if (d < 0 || d >= 30) return ZINF_ERROR;
        int dist = DBASE[d] + (DEXT[d] ? (int)zbits(s, DEXT[d]) : 0);
        if (dist > pos || zoverrun(s)) return ZINF_ERROR;
        bool full = pos + len > cap;
        if (full) len = cap - pos;
        u8* q = out + pos;
        const u8* from = q - dist;
        if (dist == 1) memset(q, *from, len);
        else for (int i = 0; i < len; i++) q[i] = from[i];
        pos += len;
        if (full) { s.pos = pos; return ZINF_FULL; }
    }
}

ZTable zfixedL, zfixedD;
}  // namespace

static void zfast_init() {
    u8 l[288];
    int i = 0;
    for (; i < 144; i++) l[i] = 8;
    for (; i < 256; i++) l[i] = 9;
    for (; i < 280; i++) l[i] = 7;
    for (; i < 288; i++) l[i] = 8;
    zbuild(zfixedL, l, 288);
    for (i = 0; i < 30; i++) l[i] = 5;
    zbuild(zfixedD, l, 30);
}

int zinflate(const u8* src, int srcLen, u8* dst, int dstLen, int* outLen) {
    if (!fixedInit) zlib_init();
    ZState s;
    s.p = s.start = src;
    s.end = src + srcLen;
    s.buf = 0; s.cnt = 0; s.pad = 0;
    s.out = dst; s.pos = 0; s.cap = dstLen;
    if (outLen) *outLen = 0;
    int last, r = ZINF_DONE;
    do {
        last = (int)zbits(s, 1);
        int type = (int)zbits(s, 2);
        if (type == 0) {
            zbits(s, s.cnt & 7);   // to a byte boundary
            u8 hdr[4];
            for (int i = 0; i < 4; i++) {
                if (s.cnt >= 8) { hdr[i] = (u8)s.buf; s.buf >>= 8; s.cnt -= 8; }
                else if (s.p < s.end) hdr[i] = *s.p++;
                else return ZINF_ERROR;
            }
            int len = hdr[0] | (hdr[1] << 8), nlen = hdr[2] | (hdr[3] << 8);
            if (len != (~nlen & 0xFFFF) || zoverrun(s)) return ZINF_ERROR;
            int fit = rt_min(len, s.cap - s.pos);
            for (int i = 0; i < fit; i++) {
                if (s.cnt >= 8) { s.out[s.pos++] = (u8)s.buf; s.buf >>= 8; s.cnt -= 8; }
                else if (s.p < s.end) s.out[s.pos++] = *s.p++;
                else return ZINF_ERROR;
            }
            if (fit < len) { r = ZINF_FULL; break; }
        } else if (type == 1) {
            r = zblock(s, zfixedL, zfixedD);
        } else if (type == 2) {
            static const u8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            int hlit = (int)zbits(s, 5) + 257, hdist = (int)zbits(s, 5) + 1, hclen = (int)zbits(s, 4) + 4;
            if (hlit > 286 || hdist > 30) return ZINF_ERROR;
            u8 clen[19] = {};
            for (int i = 0; i < hclen; i++) clen[order[i]] = (u8)zbits(s, 3);
            ZTable cz;
            if (!zbuild(cz, clen, 19)) return ZINF_ERROR;
            u8 lens[286 + 30] = {};
            int n = 0;
            while (n < hlit + hdist) {
                int c = zdecode(s, cz);
                if (c < 0 || c >= 19) return ZINF_ERROR;
                if (c < 16) { lens[n++] = (u8)c; continue; }
                int rep, fill = 0;
                if (c == 16) {
                    if (!n) return ZINF_ERROR;
                    rep = 3 + (int)zbits(s, 2);
                    fill = lens[n - 1];
                } else if (c == 17) rep = 3 + (int)zbits(s, 3);
                else rep = 11 + (int)zbits(s, 7);
                if (n + rep > hlit + hdist) return ZINF_ERROR;
                for (int i = 0; i < rep; i++) lens[n++] = (u8)fill;
            }
            if (lens[256] == 0 || zoverrun(s)) return ZINF_ERROR;
            ZTable* lz = (ZTable*)mem_alloc(sizeof(ZTable) * 2);
            ZTable* dz = lz + 1;
            r = zbuild(*lz, lens, hlit) && zbuild(*dz, lens + hlit, hdist) ? zblock(s, *lz, *dz) : ZINF_ERROR;
            mem_free(lz);
        } else {
            return ZINF_ERROR;
        }
        if (r != ZINF_DONE) break;
    } while (!last);
    if (r == ZINF_ERROR || zoverrun(s)) return ZINF_ERROR;
    if (outLen) *outLen = s.pos;
    return r;
}

// ============================================================ PNG decoding
static u32 be32(const u8* p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }

static u8 paeth(int a, int b, int c) {
    int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
    return (u8)(pa <= pb && pa <= pc ? a : (pb <= pc ? b : c));
}

bool png_decode(const u8* d, int n, Image& out) {
    static const u8 sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if (n < 8 || memcmp(d, sig, 8) != 0) return false;
    int w = 0, h = 0, depth = 0, ctype = -1, interlace = 0, palN = 0;
    u32 pal[256];
    for (int i = 0; i < 256; i++) pal[i] = 0xFF000000u;
    Vec<u8> z;
    int p = 8;
    bool ended = false;
    while (p + 12 <= n && !ended) {
        u32 len = be32(d + p);
        const u8* type = d + p + 4;
        const u8* data = d + p + 8;
        if (len > (u32)(n - p - 12)) return false;
        if ((p == 8) != !memcmp(type, "IHDR", 4)) return false;   // the header is the first chunk and the only one of its kind
        if (p == 8 && len >= 13) {
            w = (int)be32(data);
            h = (int)be32(data + 4);
            depth = data[8];
            ctype = data[9];
            interlace = data[12];
        } else if (!memcmp(type, "PLTE", 4)) {
            palN = rt_min((int)len / 3, 256);
            for (int i = 0; i < palN; i++)
                pal[i] = 0xFF000000u | ((u32)data[i * 3] << 16) | ((u32)data[i * 3 + 1] << 8) | data[i * 3 + 2];
        } else if (!memcmp(type, "tRNS", 4) && ctype == 3) {
            for (int i = 0; i < (int)len && i < 256; i++) pal[i] = (pal[i] & 0xFFFFFF) | ((u32)data[i] << 24);
        } else if (!memcmp(type, "IDAT", 4)) {
            int at = z.n;
            z.resize(z.n + (int)len);
            memcpy(z.d + at, data, len);
        } else if (!memcmp(type, "IEND", 4)) {
            ended = true;
        }
        p += 12 + (int)len;
    }
    int ch = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : ctype == 6 ? 4 : 0;
    if (!ch || depth != 8 || interlace != 0 || w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
    if (ctype == 3 && !palN) return false;
    if (z.n < 2 || (z[0] & 0x0F) != 8 || ((z[0] << 8) | z[1]) % 31 != 0 || (z[1] & 0x20)) return false;
    int stride = w * ch;
    if ((stride + 1) * h / 1032 > z.n) return false;   // deflate can't expand more: don't reserve memory for nothing
    Vec<u8> raw;
    raw.resize((stride + 1) * h);
    int got = 0;
    int r = zinflate(z.d + 2, z.n - 2, raw.d, raw.n, &got);
    if (r == ZINF_ERROR || got != raw.n) return false;
    out.alloc(w, h);
    for (int y = 0; y < h; y++) {
        u8* row = raw.d + y * (stride + 1);
        int filter = row[0];
        u8* cur = row + 1;
        const u8* prev = y ? raw.d + (y - 1) * (stride + 1) + 1 : 0;
        switch (filter) {
        case 0: break;
        case 1: for (int i = ch; i < stride; i++) cur[i] = (u8)(cur[i] + cur[i - ch]); break;
        case 2: if (prev) for (int i = 0; i < stride; i++) cur[i] = (u8)(cur[i] + prev[i]); break;
        case 3:
            for (int i = 0; i < stride; i++) {
                int a = i >= ch ? cur[i - ch] : 0, b = prev ? prev[i] : 0;
                cur[i] = (u8)(cur[i] + ((a + b) >> 1));
            }
            break;
        case 4:
            for (int i = 0; i < stride; i++) {
                int a = i >= ch ? cur[i - ch] : 0, b = prev ? prev[i] : 0, c = (prev && i >= ch) ? prev[i - ch] : 0;
                cur[i] = (u8)(cur[i] + paeth(a, b, c));
            }
            break;
        default: out = Image(); return false;
        }
        u32* o = out.row(y);
        switch (ctype) {
        case 0: for (int x = 0; x < w; x++) { u32 g = cur[x]; o[x] = 0xFF000000u | (g << 16) | (g << 8) | g; } break;
        case 2: for (int x = 0; x < w; x++, cur += 3) o[x] = 0xFF000000u | ((u32)cur[0] << 16) | ((u32)cur[1] << 8) | cur[2]; break;
        case 3: for (int x = 0; x < w; x++) o[x] = pal[cur[x]]; break;
        case 4: for (int x = 0; x < w; x++, cur += 2) { u32 g = cur[0]; o[x] = ((u32)cur[1] << 24) | (g << 16) | (g << 8) | g; } break;
        case 6: for (int x = 0; x < w; x++, cur += 4) o[x] = ((u32)cur[3] << 24) | ((u32)cur[0] << 16) | ((u32)cur[1] << 8) | cur[2]; break;
        }
    }
    return true;
}

// ============================================================ TGA
bool tga_decode(const u8* d, int n, Image& out) {
    if (n < 18) return false;
    int idLen = d[0], cmapType = d[1], type = d[2];
    int cmapLen = d[5] | (d[6] << 8), cmapBits = d[7];
    int w = d[12] | (d[13] << 8), h = d[14] | (d[15] << 8);
    int bpp = d[16], desc = d[17];
    if (cmapType != 0 || w <= 0 || h <= 0 || w > 8192 || h > 8192) return false;
    bool rle = type == 10 || type == 11;
    bool gray = type == 3 || type == 11;
    if (!(type == 2 || type == 10 || gray)) return false;
    if (gray ? bpp != 8 : (bpp != 24 && bpp != 32)) return false;
    int bytes = bpp / 8, total = w * h, i = 0;
    int skip = 18 + idLen + cmapLen * ((cmapBits + 7) / 8);
    int least = rle ? (total + 127) / 128 * (1 + bytes) : total * bytes;   // the smallest file that can hold the picture
    if (skip > n || n - skip < least) return false;
    const u8* p = d + skip;
    const u8* end = d + n;
    Image im;
    im.alloc(w, h);
    auto pixel = [&](const u8* s) -> u32 {
        if (gray) return 0xFF000000u | (s[0] << 16) | (s[0] << 8) | s[0];
        u32 a = bytes == 4 ? s[3] : 255;
        return (a << 24) | (s[2] << 16) | (s[1] << 8) | s[0];
    };
    u32* px = im.px.d;
    while (i < total) {
        if (rle) {
            if (p >= end) return false;
            int hdr = *p++;
            int cnt = (hdr & 0x7F) + 1;
            if (i + cnt > total) cnt = total - i;
            if (hdr & 0x80) {
                if (end - p < bytes) return false;
                u32 v = pixel(p);
                p += bytes;
                for (int k = 0; k < cnt; k++) px[i++] = v;
            } else {
                if (end - p < cnt * bytes) return false;
                for (int k = 0; k < cnt; k++, p += bytes) px[i++] = pixel(p);
            }
        } else {
            for (; i < total; i++, p += bytes) px[i] = pixel(p);
        }
    }
    if (!(desc & 0x20)) {   // bottom-up: flip
        for (int y = 0; y < h / 2; y++) {
            u32* a = im.row(y);
            u32* b = im.row(h - 1 - y);
            for (int x = 0; x < w; x++) { u32 t = a[x]; a[x] = b[x]; b[x] = t; }
        }
    }
    out = mv(im);
    return true;
}

void tga_encode(const Image& im, bool alpha, Vec<u8>& out) {
    int bytes = alpha ? 4 : 3;
    out.resize(18 + im.w * im.h * bytes);
    u8* d = out.d;
    memset(d, 0, 18);
    d[2] = 2;   // uncompressed true colour
    d[12] = (u8)im.w;
    d[13] = (u8)(im.w >> 8);
    d[14] = (u8)im.h;
    d[15] = (u8)(im.h >> 8);
    d[16] = (u8)(bytes * 8);
    d[17] = alpha ? 8 : 0;   // alpha bits; rows bottom-up
    u8* p = d + 18;
    for (int y = im.h - 1; y >= 0; y--) {
        const u32* r = im.row(y);
        for (int x = 0; x < im.w; x++) {
            u32 v = r[x];
            *p++ = (u8)v;
            *p++ = (u8)(v >> 8);
            *p++ = (u8)(v >> 16);
            if (alpha) *p++ = (u8)(v >> 24);
        }
    }
}

// ============================================================ PNG (stored deflate)
static void put32be(Vec<u8>& v, u32 x) {
    v.push((u8)(x >> 24)); v.push((u8)(x >> 16)); v.push((u8)(x >> 8)); v.push((u8)x);
}

static void chunk(Vec<u8>& out, const char* type, const Vec<u8>& data) {
    put32be(out, (u32)data.n);
    int start = out.n;
    for (int i = 0; i < 4; i++) out.push((u8)type[i]);
    int at = out.n;
    out.resize(out.n + data.n);
    if (data.n) memcpy(out.d + at, data.d, data.n);
    put32be(out, crc32_update(0, out.d + start, out.n - start));
}

static bool png_write_ch(const char* path, const Image& img, int ch) {
    if (!img.ok()) return false;
    Vec<u8> raw;
    int stride = img.w * ch + 1;
    raw.resize(stride * img.h);
    for (int y = 0; y < img.h; y++) {
        u8* r = raw.d + y * stride;
        r[0] = 0;
        const u32* s = img.row(y);
        u8* o = r + 1;
        for (int x = 0; x < img.w; x++, o += ch) {
            o[0] = (u8)(s[x] >> 16);
            o[1] = (u8)(s[x] >> 8);
            o[2] = (u8)s[x];
            if (ch == 4) o[3] = (u8)(s[x] >> 24);
        }
    }
    Vec<u8> z;
    z.reserve(raw.n + raw.n / 65535 * 5 + 16);
    z.push(0x78); z.push(0x01);
    u32 a = 1, b = 0;
    for (int off = 0; off < raw.n || off == 0;) {
        int len = rt_min(65535, raw.n - off);
        bool last = off + len >= raw.n;
        z.push(last ? 1 : 0);
        z.push((u8)len); z.push((u8)(len >> 8));
        z.push((u8)~len); z.push((u8)(~len >> 8));
        int at = z.n;
        z.resize(z.n + len);
        const u8* src = raw.d + off;
        memcpy(z.d + at, src, len);
        for (int i = 0; i < len;) {   // adler-32, reduced every 5552 bytes as zlib does
            int run = rt_min(5552, len - i);
            for (int k = 0; k < run; k++) { a += src[i + k]; b += a; }
            a %= 65521;
            b %= 65521;
            i += run;
        }
        off += len;
        if (last) break;
    }
    put32be(z, (b << 16) | a);
    Vec<u8> png;
    static const u8 sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    for (int i = 0; i < 8; i++) png.push(sig[i]);
    Vec<u8> ihdr;
    put32be(ihdr, (u32)img.w);
    put32be(ihdr, (u32)img.h);
    ihdr.push(8); ihdr.push(ch == 4 ? 6 : 2); ihdr.push(0); ihdr.push(0); ihdr.push(0);
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", z);
    Vec<u8> none;
    chunk(png, "IEND", none);
    return fs_write(path, png.d, png.n);
}

bool png_write(const char* path, const Image& img) { return png_write_ch(path, img, 3); }
bool png_write_rgba(const char* path, const Image& img) { return png_write_ch(path, img, 4); }
