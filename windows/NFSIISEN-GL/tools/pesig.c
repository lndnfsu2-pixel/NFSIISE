// pesig: tiny PE inspection / signature matching tool used to re-find addresses of the
// original nfs2sen.exe in the relinked NFSIISEN NFS2SEN.EXE.
//   pesig info  <exe>
//   pesig dump  <exe> <va> <len> <out.bin>          raw image bytes
//   pesig match <orig> <target> <va> <len> [top]    best positions of orig[va,len) in target
//                                                   (relocated dwords masked) + the dword map
//   pesig rd    <exe> <va> [count]                  read dwords
//   pesig refs  <exe> <value>                       relocated dwords equal to value (xrefs)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef struct { char name[9]; uint32_t va, vsize, raw, rawsize, flags; } Sec;
typedef struct {
    uint8_t *img; uint8_t *rel; uint32_t base, size; int nsec; Sec sec[32];
} Pe;

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int load(const char *path, Pe *pe)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *file = malloc(n); fread(file, 1, n, f); fclose(f);
    uint32_t pe0 = rd32(file + 0x3c);
    int nsec = file[pe0 + 6] | file[pe0 + 7] << 8;
    int opt = file[pe0 + 20] | file[pe0 + 21] << 8;
    uint8_t *oh = file + pe0 + 24;
    pe->base = rd32(oh + 28);
    pe->size = rd32(oh + 56);
    pe->img = calloc(1, pe->size);
    pe->rel = calloc(1, pe->size);
    memcpy(pe->img, file, 0x1000 < n ? 0x1000 : n);
    pe->nsec = nsec;
    uint8_t *sh = oh + opt;
    for (int i = 0; i < nsec; ++i, sh += 40) {
        Sec *s = &pe->sec[i];
        memcpy(s->name, sh, 8); s->name[8] = 0;
        s->vsize = rd32(sh + 8); s->va = rd32(sh + 12); s->rawsize = rd32(sh + 16); s->raw = rd32(sh + 20); s->flags = rd32(sh + 36);
        uint32_t c = s->rawsize < s->vsize || !s->vsize ? s->rawsize : s->vsize;
        if (s->raw + c > (uint32_t)n) c = n - s->raw;
        if (s->va + c <= pe->size) memcpy(pe->img + s->va, file + s->raw, c);
    }
    // base relocations (data directory 5)
    uint32_t relRva = rd32(oh + 96 + 5 * 8), relSize = rd32(oh + 96 + 5 * 8 + 4);
    uint32_t p = relRva, end = relRva + relSize;
    while (p + 8 <= end && p < pe->size) {
        uint32_t page = rd32(pe->img + p), bs = rd32(pe->img + p + 4);
        if (bs < 8) break;
        for (uint32_t k = 8; k + 2 <= bs; k += 2) {
            uint16_t e = pe->img[p + k] | pe->img[p + k + 1] << 8;
            if ((e >> 12) == 3) { uint32_t a = page + (e & 0xfff); if (a + 4 <= pe->size) memset(pe->rel + a, 1, 4); }
        }
        p += bs;
    }
    free(file);
    return 1;
}

static int isCode(const Pe *pe, uint32_t rva)
{
    for (int i = 0; i < pe->nsec; ++i)
        if ((pe->sec[i].flags & 0x20000020) && rva >= pe->sec[i].va && rva < pe->sec[i].va + (pe->sec[i].vsize ? pe->sec[i].vsize : pe->sec[i].rawsize)) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: see source\n"); return 1; }
    Pe a, b;
    if (!load(argv[2], &a)) return 1;
    if (!strcmp(argv[1], "info")) {
        printf("base %08x size %08x\n", a.base, a.size);
        for (int i = 0; i < a.nsec; ++i)
            printf("%-8s va %08x vsize %08x raw %08x rawsize %08x flags %08x\n", a.sec[i].name, a.base + a.sec[i].va, a.sec[i].vsize, a.sec[i].raw, a.sec[i].rawsize, a.sec[i].flags);
        int relCount = 0; for (uint32_t i = 0; i < a.size; ++i) relCount += a.rel[i]; printf("reloc bytes %d\n", relCount);
        return 0;
    }
    if (!strcmp(argv[1], "dump") && argc >= 6) {
        uint32_t va = strtoul(argv[3], 0, 16) - a.base, len = strtoul(argv[4], 0, 0);
        FILE *f = fopen(argv[5], "wb"); fwrite(a.img + va, 1, len, f); fclose(f); return 0;
    }
    if (!strcmp(argv[1], "rd") && argc >= 4) {
        uint32_t va = strtoul(argv[3], 0, 16) - a.base; int n = argc > 4 ? atoi(argv[4]) : 1;
        for (int i = 0; i < n; ++i) printf("%08x: %08x%s\n", a.base + va + 4 * i, rd32(a.img + va + 4 * i), a.rel[va + 4 * i] ? " R" : "");
        return 0;
    }
    if (!strcmp(argv[1], "refs") && argc >= 4) {
        uint32_t v = strtoul(argv[3], 0, 16);
        for (uint32_t i = 0; i + 4 <= a.size; ++i)
            if (a.rel[i] && (i == 0 || !a.rel[i - 1] || rd32(a.img + i) == v) && rd32(a.img + i) == v) printf("%08x\n", a.base + i);
        return 0;
    }
    if (!strcmp(argv[1], "match") && argc >= 6) {
        if (!load(argv[3], &b)) return 1;
        uint32_t va = strtoul(argv[4], 0, 16) - a.base, len = strtoul(argv[5], 0, 0);
        int top = argc > 6 ? atoi(argv[6]) : 3;
        const uint8_t *pat = a.img + va, *mask = a.rel + va;
        int cmp = 0; for (uint32_t k = 0; k < len; ++k) cmp += !mask[k];
        uint32_t bestPos[16] = {0}; int bestScore[16]; for (int i = 0; i < 16; ++i) bestScore[i] = -1;
        for (uint32_t p = 0x1000; p + len <= b.size; ++p) {
            if (!isCode(&b, p)) continue;
            int s = 0;
            for (uint32_t k = 0; k < len; ++k) if (!mask[k] && b.img[p + k] == pat[k]) ++s;
            for (int i = 0; i < top; ++i) if (s > bestScore[i]) {
                memmove(&bestScore[i + 1], &bestScore[i], (top - i - 1) * sizeof(int));
                memmove(&bestPos[i + 1], &bestPos[i], (top - i - 1) * sizeof(uint32_t));
                bestScore[i] = s; bestPos[i] = p; break;
            }
        }
        for (int i = 0; i < top; ++i) printf("match %08x score %d/%d\n", b.base + bestPos[i], bestScore[i], cmp);
        uint32_t p = bestPos[0];
        for (uint32_t k = 0; k + 4 <= len; ++k)
            if (mask[k] && (k == 0 || !mask[k - 1]))
                printf("  +%04x: %08x -> %08x%s\n", k, rd32(pat + k), rd32(b.img + p + k), b.rel[p + k] ? "" : " (target not relocated!)");
        // rel32 call/jmp targets (E8/E9), compared at the same offsets
        for (uint32_t k = 0; k + 5 <= len; ++k)
            if ((pat[k] == 0xe8 || pat[k] == 0xe9) && b.img[p + k] == pat[k] && !mask[k + 1]) {
                uint32_t ta = a.base + va + k + 5 + rd32(pat + k + 1), tb = b.base + p + k + 5 + rd32(b.img + p + k + 1);
                if (ta >= a.base && ta < a.base + a.size) printf("  +%04x %s %08x -> %08x\n", k, pat[k] == 0xe8 ? "call" : "jmp ", ta, tb);
            }
        return 0;
    }
    fprintf(stderr, "bad command\n");
    return 1;
}

