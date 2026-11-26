/* btprobe: read-only identification of the iPod's Bluetooth controller
 * (BCM2076B1) for the native Wi-Fi feasibility study (wifi-feasibility/).
 *
 * After the kernel's bring-up (PMU power, patchram, HCI Reset; ABI v29) it
 * sends only READ commands:
 *   HCI Reset, Read_Local_Version, Read_Local_Supported_Features (+ page 1
 *   via Read_Local_Extended_Features), Read_Local_Supported_Commands,
 *   Read_Buffer_Size, Read_BD_ADDR, Broadcom Read_Verbose_Config_Version
 *   (0xFC79), and vendor Read_RAM (0xFC4D: addr32, len8) for
 *   - a memory-map scan: 4 bytes every 64 KB over 0x000000..0x3FFFFF
 *     (the status per address marks readable regions),
 *   - the first 4 KB at 0 (vector table: is the CPU a Cortex-M?),
 *   - the patch area 0x226000: compared with the patchram blob the kernel
 *     loaded (RetailOS's copy in iPod DRAM), proving that our host-written
 *     code really sits in controller RAM.
 * No scan enable, inquiry, page or test mode: the radio does not transmit.
 * Nothing is written to NAND. Results go to the RAM report (USB collected). */
#include "nano_app.h"
#include "report.h"
#include <string.h>
#include <stdio.h>
#ifndef BTPROBE_DUMP_START
#define BTPROBE_DUMP_START 0x000000u
#endif
#ifndef BTPROBE_DUMP_LEN
#define BTPROBE_DUMP_LEN 0xd0000u
#endif

static const struct nanoos_api *A;
static char report[16000];
static unsigned rused;
static void rp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void rp(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(report + rused, sizeof report - rused, fmt, a);
    va_end(a);
    if (n > 0) rused = rused + (unsigned)n < sizeof report ? rused + (unsigned)n : sizeof report - 1;
}
static void hex(const uint8_t *p, unsigned n) {
    for (unsigned i = 0; i < n; ++i) rp("%02x", p[i]);
}

/* ---- minimal synchronous HCI over the raw H4 stream ---- */
static uint8_t ev[260];
static unsigned evn;
static int write_all(const uint8_t *p, unsigned n, uint32_t us) {
    uint32_t t0 = A->usec();
    while (n) {
        unsigned k = A->bt_hci_write(p, n);
        p += k; n -= k;
        if (A->usec() - t0 > us) return -1;
    }
    return 0;
}
/* reads one H4 packet; events into ev (code, len, params); ACL ignored */
static int read_packet(uint32_t us) {
    uint8_t b;
    uint32_t t0 = A->usec();
    unsigned need = 0, pos = 0, type = 0;
    static uint8_t acl[1100];
    while (A->usec() - t0 < us) {
        if (!A->bt_hci_read(&b, 1)) continue;
        if (!type) {
            if (b != 4 && b != 2) continue;
            type = b; need = b == 4 ? 2 : 4; pos = 0;
            continue;
        }
        if (type == 4) {
            if (pos < sizeof ev) ev[pos] = b;
            ++pos;
            if (pos == 2) need = 2u + ev[1];
            if (pos >= need) { evn = pos; return 4; }
        } else {
            if (pos < sizeof acl) acl[pos] = b;
            ++pos;
            if (pos == 4) need = 4u + (acl[2] | acl[3] << 8);
            if (pos >= need) { type = 0; need = 0; }   /* drop ACL */
        }
    }
    return 0;
}
/* send a command, wait for its Command Complete; returns the return
 * parameters (status first) in *ret, their length, or -1 timeout / -2 a
 * Command Status error (status in ret[0]) */
static int cmd(uint16_t op, const uint8_t *par, unsigned n, const uint8_t **ret) {
    uint8_t h[4] = {1, (uint8_t)op, (uint8_t)(op >> 8), (uint8_t)n};
    if (write_all(h, 4, 100000) || (n && write_all(par, n, 100000))) return -1;
    for (int i = 0; i < 20; ++i) {
        if (!read_packet(500000)) return -1;
        if (ev[0] == 0x0e && evn >= 5 && (ev[3] | ev[4] << 8) == op) { *ret = ev + 5; return (int)evn - 5; }
        if (ev[0] == 0x0f && evn >= 6 && (ev[4] | ev[5] << 8) == op && ev[2]) { *ret = ev + 2; return -2; }
    }
    return -1;
}
static int read_ram(uint32_t addr, uint8_t len, const uint8_t **data) {
    uint8_t p[5] = {(uint8_t)addr, (uint8_t)(addr >> 8), (uint8_t)(addr >> 16), (uint8_t)(addr >> 24), len};
    const uint8_t *r;
    int n = cmd(0xfc4d, p, 5, &r);
    if (n < 1) return n < 0 ? n : -3;
    if (r[0]) return -(0x100 | r[0]);   /* HCI status */
    *data = r + 1;
    return n - 1;
}

int nano_example_main(const struct nanoos_api *api) {
    nano_app_init(api);
    A = api;
    rp("NANOOS GL2 GAME build " __DATE__ " " __TIME__ "\nBTPROBE api %u\n", (unsigned)NGAME_API_TABLE(api));
    api->lcd_clear(0xff000000u);
    api->lcd_center(110, "BT controller probe (read-only)", 0xffffffffu);
    api->lcd_present();
    if (NGAME_API_TABLE(api) < 29 || !api->bt_hci_open) { rp("needs v29 kernel\nBTPROBE FAIL\n"); goto out; }
    int r;
    uint32_t t0 = api->usec();
    while (!(r = api->bt_hci_open()) && api->usec() - t0 < 15000000u) { }
    rp("open %d in %u ms\n", r, (unsigned)((api->usec() - t0) / 1000u));
    if (r != 1) { rp("BTPROBE FAIL\n"); goto out; }
    const uint8_t *d;
    int n;
#define SHOW(name, op, par, plen) do { n = cmd(op, par, plen, &d); rp("%s %04x n %d: ", name, op, n); \
        if (n > 0) hex(d, (unsigned)n); else if (n == -2) rp("status %02x", d[0]); rp("\n"); } while (0)
    SHOW("reset", 0x0c03, 0, 0);
    SHOW("local_version", 0x1001, 0, 0);
    SHOW("features", 0x1003, 0, 0);
    { uint8_t pg = 1; SHOW("ext_features_p1", 0x1004, &pg, 1); }
    SHOW("commands", 0x1002, 0, 0);
    SHOW("buffer_size", 0x1005, 0, 0);
    SHOW("bd_addr", 0x1009, 0, 0);
    SHOW("bcm_verbose_cfg", 0xfc79, 0, 0);

#ifdef BTPROBE_DUMP
    /* full readable ROM (0x000000..0x0cffff, the map scan's readable span) into
     * the report window RetailOS leaves alone, 4 KB blocks with FNV-1a each;
     * hwbridge/dump_ram.py fetches 0x0ae20000 after the run */
    {
        volatile uint32_t *hdr = (volatile uint32_t *)0x0ae20000u;
        uint8_t *out = (uint8_t *)0x0ae21000u;
        const uint32_t start = BTPROBE_DUMP_START, len = BTPROBE_DUMP_LEN, blk = 4096;
        unsigned bad = 0;
        uint32_t t1 = api->usec();
        for (uint32_t i = 0; i < 0x100 / 4 + len / blk; ++i) hdr[i] = 0;
        for (uint32_t a = 0; a < len; ) {
            uint32_t m = blk - a % blk;
            if (m > 248) m = 248;
            if (m > len - a) m = len - a;
            n = read_ram(start + a, (uint8_t)m, &d);
            if (n < (int)m) {                     /* unreadable: mark, fill 0xEE */
                if (++bad <= 8) rp("DUMP err %d @%06x\n", n, (unsigned)(start + a));
                memset(out + a, 0xee, m);
                if (n == -1 && bad > 3) { rp("DUMP stopped: controller not answering\n"); break; }
            } else memcpy(out + a, d, m);
            a += m;
            if (a % blk == 0) hdr[0x40 + a / blk - 1] = rpt_sum(out + a - blk, blk);
        }
        hdr[1] = start; hdr[2] = len; hdr[3] = blk; hdr[4] = bad;
        hdr[0] = 0x4d554442u;                     /* "BDUM" last: the dump is complete */
        rp("DUMP %06x+%x bytes, %u read errors, %u ms\n", (unsigned)start, (unsigned)len, bad,
           (unsigned)((api->usec() - t1) / 1000u));
        goto done;
    }
#endif
    /* the safe reads first; the map scan (unknown regions) last */
    /* vector table and the first 4 KB */
    rp("ROM0 4096 bytes:\n");
    for (uint32_t a = 0; a < 4096; a += 128) {
        n = read_ram(a, 128, &d);
        rp("%06x ", (unsigned)a);
        if (n >= 128) hex(d, 128); else rp("E%x", (unsigned)-n);
        rp("\n");
    }
    /* patch area vs the blob the kernel loaded (Write_RAM records in iPod DRAM) */
    {
        const uint8_t *blob = (const uint8_t *)0x0890c884u, *end = (const uint8_t *)0x08914203u;
        unsigned recs = 0, same = 0, diff = 0, err = 0;
        for (const uint8_t *p = blob; p + 3 <= end && recs < 400; p += 3u + p[2]) {
            unsigned op = p[0] | p[1] << 8, len = p[2];
            if (op != 0xfc4c || len < 5) continue;
            uint32_t addr = p[3] | p[4] << 8 | (uint32_t)p[5] << 16 | (uint32_t)p[6] << 24;
            unsigned m = len - 4 > 64 ? 64 : len - 4;   /* first bytes of each record */
            ++recs;
            n = read_ram(addr, (uint8_t)m, &d);
            if (n < (int)m) { ++err; continue; }
            if (memcmp(d, p + 7, m)) { ++diff; if (diff <= 4) { rp("PATCH diff @%06x\n", (unsigned)addr); } }
            else ++same;
        }
        rp("PATCH records %u match %u differ %u readerr %u\n", recs, same, diff, err);
    }
    /* memory map scan */
    rp("MAP 4 bytes every 64 KB, 0x000000..0x3fffff: addr=status/bytes\n");
    unsigned ok = 0;
    unsigned dead = 0;
    for (uint32_t a = 0; a < 0x400000u && dead < 3; a += 0x10000u) {
        n = read_ram(a, 4, &d);
        dead = n == -1 ? dead + 1 : 0;          /* timeouts: the controller may have faulted */
        rp("%06x=", (unsigned)a);
        if (n >= 4) { hex(d, 4); ++ok; } else rp("E%x", (unsigned)-n);
        rp((a >> 16) % 8 == 7 ? "\n" : " ");
    }
    rp("\nMAP readable %u/64%s\n", ok, dead >= 3 ? " (stopped: controller stopped answering)" : "");
done:
    rp("BTPROBE DONE\n");
out:
    report[rused] = 0;
    rpt_mirror_write(report, rused, rpt_sum(report, rused));
    nano_app_dcache_clean();
    if (api->bt_hci_close) api->bt_hci_close();
    return 0;
}
