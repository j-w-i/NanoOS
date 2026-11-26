/* btpan: Bluetooth tethering (PAN/BNEP) end-to-end test on the iPod.
 *
 * netbt (HCI/L2CAP/SDP/BNEP host stack) + lwIP on the kernel's raw HCI
 * service (ABI v29). Steps, each logged on screen and in the RAM report:
 *   1 controller bring-up (kernel: PMU power, patchram; netbt: HCI init)
 *   2 inquiry: phones nearby (class of device major = phone), or the
 *     build-time address BTPAN_PHONE="11:22:33:44:55:66"
 *   3 page + pair (SSP Just Works: accept "Pair" on the phone)
 *   4 L2CAP PSM 0x000F + BNEP setup to the phone's NAP service
 *   5 DHCP, 6 ping the gateway, 7 DNS, 8 TCP + HTTP GET
 * Home quits at any time. Nothing is written to NAND. The phone must have
 * Bluetooth tethering (Android) / Personal Hotspot (iOS) switched on. */
#include "nano_app.h"
#include "report.h"
#include "netbt.h"
#include "nbt_lwip.h"
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/tcp.h"
#include "lwip/raw.h"
#include "lwip/icmp.h"
#include "lwip/inet_chksum.h"
#include "lwip/prot/ip4.h"
#include "netif/ethernet.h"
#include <string.h>
#include <stdio.h>

#ifndef BTPAN_HOST
#define BTPAN_HOST "example.com"
#endif
#ifndef BTPAN_PATH
#define BTPAN_PATH "/"
#endif
#ifndef BTPAN_END_WAIT_MS
#define BTPAN_END_WAIT_MS 120000u   /* results stay on screen until Home or this */
#endif
#define WHITE 0xffffffffu
#define GREY  0xff9098a0u
#define GREEN 0xff40e070u
#define RED   0xffff5050u
#define BLACK 0xff000000u

static const struct nanoos_api *A;
static struct nbt bt;
static struct netif nif;

/* ---------------- report + screen log ---------------- */
static char report[8192];
static unsigned rused;
#define LOG_LINES 14
static char lines[LOG_LINES][56];
static uint32_t line_color[LOG_LINES];
static unsigned nlines, dirty;
static uint32_t t0_ms;

/* monotonic ms from the 1 MHz counter (wraps every 71.6 min; accumulated) */
static uint32_t ms_now(void) {
    static uint32_t last;
    static uint64_t acc;
    uint32_t u = A->usec();
    acc += (uint32_t)(u - last);
    last = u;
    return (uint32_t)(acc / 1000u);
}
uint32_t sys_now(void) { return ms_now(); }
uint32_t nbt_lwip_rand(void) {
    static uint32_t x;
    if (!x) x = A->usec() | 1u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x;
}

static void logc(uint32_t color, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void logc(uint32_t color, const char *fmt, ...) {
    char b[128];
    va_list a;
#ifdef BTPAN_LOGTIME
    uint32_t log_t0 = A->usec();
#endif
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    int n = snprintf(report + rused, sizeof report - rused, "%7u %s\n", (unsigned)(ms_now() - t0_ms), b);
    if (n > 0 && rused + (unsigned)n < sizeof report) rused += (unsigned)n;
    if (nlines == LOG_LINES) {
        memmove(lines, lines + 1, sizeof lines[0] * (LOG_LINES - 1));
        memmove(line_color, line_color + 1, sizeof line_color[0] * (LOG_LINES - 1));
        --nlines;
    }
    snprintf(lines[nlines], sizeof lines[0], "%s", b);
    line_color[nlines++] = color;
    dirty = 1;
#ifdef BTPAN_LOGTIME
    {
        static uint32_t prev;
        uint32_t u = A->usec();
        int k = snprintf(report + rused, sizeof report - rused, "        (log took %u us, since last %u us)\n",
                         (unsigned)(u - log_t0), (unsigned)(u - prev));
        if (k > 0 && rused + (unsigned)k < sizeof report) rused += (unsigned)k;
        prev = u;
    }
#endif
}
#define LOG(...) logc(WHITE, __VA_ARGS__)
static void report_flush(void) {
    report[rused < sizeof report ? rused : sizeof report - 1] = 0;
    rpt_mirror_write(report, rused, rpt_sum(report, rused));
    nano_app_dcache_clean();
}
void nbt_lwip_assert(const char *m, const char *f, int l) {
    logc(RED, "lwIP assert %s %s:%d", m, f, l);
    report_flush();
    for (;;) { }
}

static const char *status_line = "starting";
static void draw(void) {
    static uint32_t last;
    uint32_t now = ms_now();
    if (!dirty || now - last < 200u) return;
    if (!A->lcd_ready()) return;
    last = now;
    dirty = 0;
    A->lcd_clear(BLACK);
    A->lcd_text(8, 6, "Bluetooth tethering test (netbt + lwIP)", GREEN);
    A->lcd_text(8, 20, status_line, GREY);
    for (unsigned i = 0; i < nlines; ++i) A->lcd_text(8, 40 + 13 * (int)i, lines[i], line_color[i]);
    A->lcd_text(8, 228, "Home: quit", GREY);
    A->lcd_present();
}

/* ---------------- netbt port ---------------- */
static unsigned port_write(void *c, const uint8_t *p, unsigned n) { (void)c; return A->bt_hci_write(p, n); }
static uint32_t port_ms(void *c) { (void)c; return ms_now(); }
static enum nbt_state state;
static unsigned last_reason;
static void port_state(void *c, enum nbt_state st, unsigned d) {
    (void)c;
    state = st;
    status_line = nbt_state_name(st);
    if (d) last_reason = d;
    logc(st == NBT_S_UP ? GREEN : st == NBT_S_ERROR ? RED : WHITE, "bt %s%s%s", nbt_state_name(st),
         d ? " - " : "", d ? nbt_reason_name(d) : "");
    nbt_lwip_state(&nif, st);
}
static void port_eth(void *c, const uint8_t *f, unsigned n) { (void)c; nbt_lwip_input(&nif, f, n); }
/* inquiry: keep the strongest phone */
static uint8_t phone[6], have_phone;
static int8_t phone_rssi = -128;
static char phone_name[32];
static void port_device(void *c, const uint8_t a[6], uint32_t cod, int8_t rssi, const char *name) {
    (void)c;
    unsigned major = cod >> 8 & 0x1f;
    logc(major == 2 ? WHITE : GREY, "found %02X:%02X:%02X:%02X:%02X:%02X %s cod %06x rssi %d",
         a[5], a[4], a[3], a[2], a[1], a[0], name, (unsigned)cod, rssi);
    int same = have_phone && !memcmp(a, phone, 6);
    if (major == 2 && (!have_phone || same || rssi > phone_rssi)) {
        if (!same) phone_name[0] = 0;
        memcpy(phone, a, 6);
        phone_rssi = rssi;
        if (name[0]) snprintf(phone_name, sizeof phone_name, "%s", name);
        have_phone = 1;
    }
}
static uint8_t key_addr[6], key[16], have_key;
static int key_load(void *c, const uint8_t a[6], uint8_t k[16]) {
    (void)c;
    if (!have_key || memcmp(a, key_addr, 6)) return 0;
    memcpy(k, key, 16);
    return 1;
}
static void key_store(void *c, const uint8_t a[6], const uint8_t k[16], uint8_t type) {
    (void)c;
    memcpy(key_addr, a, 6); memcpy(key, k, 16); have_key = 1;
    LOG("paired: link key type %u (kept in RAM)", type);
}
static void key_drop(void *c, const uint8_t a[6]) { (void)c; (void)a; have_key = 0; }

/* ---------------- ping / DNS / HTTP ---------------- */
static int phase;
static uint32_t phase_t;
static struct raw_pcb *ping_pcb;
static uint32_t ping_t0;
static unsigned ping_seq, ping_ok;
static u8_t ping_recv(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *addr) {
    (void)arg; (void)pcb; (void)addr;
    struct icmp_echo_hdr eh;
    if (p->tot_len >= IP_HLEN + sizeof eh && pbuf_copy_partial(p, &eh, sizeof eh, IP_HLEN) == sizeof eh &&
        eh.type == ICMP_ER && eh.id == 0x4e42) {
        ++ping_ok;
        logc(GREEN, "ping reply seq %u: %u ms", lwip_ntohs(eh.seqno), (unsigned)(ms_now() - ping_t0));
        pbuf_free(p);
        return 1;
    }
    return 0;
}
static void ping_send(const ip4_addr_t *to) {
    if (!ping_pcb) {
        ping_pcb = raw_new(IP_PROTO_ICMP);
        raw_recv(ping_pcb, ping_recv, 0);
        raw_bind(ping_pcb, IP_ADDR_ANY);
    }
    struct pbuf *p = pbuf_alloc(PBUF_IP, sizeof(struct icmp_echo_hdr) + 32, PBUF_RAM);
    if (!p) return;
    struct icmp_echo_hdr *h = p->payload;
    h->type = ICMP_ECHO; h->code = 0; h->id = 0x4e42; h->seqno = lwip_htons((u16_t)++ping_seq); h->chksum = 0;
    memset(h + 1, 0xa5, 32);
    h->chksum = inet_chksum(h, p->len);
    ip_addr_t a;
    ip_addr_copy_from_ip4(a, *to);
    ping_t0 = ms_now();
    raw_sendto(ping_pcb, p, &a);
    pbuf_free(p);
}
static struct tcp_pcb *tpcb;
static unsigned rx_total;
static char status[80];
static unsigned st_len, st_done;
static uint32_t http_t0;
static int result;               /* 1 pass, -1 fail */
static err_t t_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
    (void)arg; (void)err;
    if (!p) {
        uint32_t ms = ms_now() - http_t0;
        logc(GREEN, "HTTP done: \"%s\" %u bytes in %u ms", status, rx_total, (unsigned)ms);
        LOG("throughput %u B/s", (unsigned)(rx_total * 1000u / (ms ? ms : 1)));
        tcp_close(pcb);
        tpcb = 0;
        result = st_len >= 12 && !memcmp(status, "HTTP/1.", 7) ? 1 : -1;
        return ERR_OK;
    }
    for (struct pbuf *q = p; q && !st_done; q = q->next)
        for (unsigned i = 0; i < q->len; ++i) {
            char c = ((char *)q->payload)[i];
            if (c == '\r' || c == '\n' || st_len == sizeof status - 1) { st_done = 1; break; }
            status[st_len++] = c;
        }
    rx_total += p->tot_len;
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}
static void t_err(void *arg, err_t err) { (void)arg; tpcb = 0; logc(RED, "TCP error %d", err); result = -1; }
static err_t t_connected(void *arg, struct tcp_pcb *pcb, err_t err) {
    (void)arg;
    if (err) { result = -1; return err; }
    static const char req[] = "GET " BTPAN_PATH " HTTP/1.0\r\nHost: " BTPAN_HOST "\r\nUser-Agent: iPod-nano7-netbt\r\n\r\n";
    LOG("TCP connected in %u ms; GET http://%s%s", (unsigned)(ms_now() - http_t0), BTPAN_HOST, BTPAN_PATH);
    tcp_write(pcb, req, sizeof req - 1, 0);
    tcp_output(pcb);
    return ERR_OK;
}
static void dns_cb(const char *name, const ip_addr_t *a, void *arg) {
    (void)arg;
    if (!a) { logc(RED, "DNS %s failed", name); result = -1; return; }
    LOG("DNS %s = %s (%u ms)", name, ipaddr_ntoa(a), (unsigned)(ms_now() - phase_t));
    http_t0 = ms_now();
    tpcb = tcp_new();
    tcp_recv(tpcb, t_recv);
    tcp_err(tpcb, t_err);
    tcp_connect(tpcb, a, 80, t_connected);
    phase = 6;
}

static int parse_addr(const char *s, uint8_t a[6]) {   /* "11:22:33:44:55:66" -> wire order */
    for (unsigned i = 0; i < 6; ++i) {
        unsigned v = 0;
        for (unsigned k = 0; k < 2; ++k, ++s) {
            char c = *s;
            unsigned d = c >= '0' && c <= '9' ? (unsigned)(c - '0') : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                       : c >= 'A' && c <= 'F' ? (unsigned)(c - 'A' + 10) : 99u;
            if (d > 15) return 0;
            v = v << 4 | d;
        }
        a[5 - i] = (uint8_t)v;
        if (i < 5 && *s++ != ':') return 0;
    }
    return 1;
}

/* ---------------- main ---------------- */
int nano_example_main(const struct nanoos_api *api) {
    nano_app_init(api);
    A = api;
    t0_ms = ms_now();
    rused = (unsigned)snprintf(report, sizeof report, "NANOOS GL2 GAME build " __DATE__ " " __TIME__ "\nBTPAN api %u\n",
                               (unsigned)NGAME_API_TABLE(api));
    if (NGAME_API_TABLE(api) < 29 || !api->bt_hci_open) {
        logc(RED, "needs a v29 kernel (raw HCI)");
        LOG("BTPAN FAIL");
        report_flush();
        return 0;
    }
    status_line = "controller bring-up (kernel)";
    LOG("bring-up: PMU power, patchram, HCI reset");
    draw();
    int r;
    uint32_t t = ms_now();
    while (!(r = api->bt_hci_open()) && ms_now() - t < 15000u) {
        api->input_service();
        if (api->input_poll() & NGAME_HOME) goto quit;
    }
    if (r != 1) { logc(RED, "controller bring-up failed (%d)", r); goto quit; }
    LOG("controller up in %u ms (kernel handed HCI over)", (unsigned)(ms_now() - t));

    lwip_init();
    static const struct nbt_port port = {
        .write = port_write, .ms = port_ms, .on_state = port_state, .on_eth = port_eth,
        .on_device = port_device, .key_load = key_load, .key_store = key_store, .key_drop = key_drop};
    struct nbt_config cfg = {.name = "iPod nano", .connectable = 1, .auto_reconnect = 1};
    nbt_init(&bt, &port, &cfg);
    netif_add(&nif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4, &bt, nbt_lwip_netif_init, ethernet_input);
    netif_set_default(&nif);
    netif_set_hostname(&nif, "ipod-nano");
    nbt_start(&bt);
#ifdef BTPAN_PHONE
    have_phone = parse_addr(BTPAN_PHONE, phone);
    if (have_phone) LOG("phone from build: %s", BTPAN_PHONE);
#else
    (void)parse_addr;
#endif
    uint32_t deadline = ms_now() + 240000u, last_ping = 0;
    int inquired = 0, connected_once = 0;
    while (!result) {
        uint8_t buf[512];
        unsigned n;
        /* drain the UART FIFO often: RTS/CTS stops the controller when it is full */
        for (int k = 0; k < 8 && (n = api->bt_hci_read(buf, sizeof buf)); ++k) nbt_input(&bt, buf, n);
        nbt_poll(&bt);
        sys_check_timeouts();
        api->input_service();
        if (api->input_poll() & NGAME_HOME) { LOG("quit by Home"); break; }
        if (state == NBT_S_ERROR) { result = -1; break; }
        if (state == NBT_S_READY && !connected_once) {
            if (have_phone) {
                LOG("connecting to %02X:%02X:%02X:%02X:%02X:%02X %s - accept the pairing on the phone",
                    phone[5], phone[4], phone[3], phone[2], phone[1], phone[0], phone_name);
                connected_once = 1;
                nbt_connect(&bt, phone);
            } else if (inquired < 3) {
                ++inquired;
                LOG("searching for phones (10 s), try %d", inquired);
                nbt_inquiry(&bt, 10);
            } else { logc(RED, "no phone found: make it discoverable (Bluetooth settings open)"); result = -1; }
        }
        if (state == NBT_S_READY && connected_once && last_reason == NBT_R_NO_NAP) {
            logc(RED, "phone refused PAN: turn on Bluetooth tethering / Personal Hotspot");
            result = -1;
        }
        if (phase == 0 && state == NBT_S_UP) { phase = 1; phase_t = ms_now(); LOG("PAN up: DHCP..."); }
        if (phase == 1 && dhcp_supplied_address(&nif)) {
            LOG("DHCP %u ms: ip %s", (unsigned)(ms_now() - phase_t), ip4addr_ntoa(netif_ip4_addr(&nif)));
            LOG("gateway %s dns %s", ip4addr_ntoa(netif_ip4_gw(&nif)), ipaddr_ntoa(dns_getserver(0)));
            phase = 2; phase_t = ms_now();
        }
        if (phase == 2) {
            if (ping_ok >= 3 || (ping_seq >= 4 && ms_now() - last_ping > 2000u)) {
                if (!ping_ok) logc(RED, "no ping reply from the gateway (continuing)");
                phase = 3;
            } else if (ms_now() - last_ping > 1000u) { last_ping = ms_now(); ping_send(netif_ip4_gw(&nif)); }
        }
        if (phase == 3) {
            ip_addr_t a;
            phase = 4; phase_t = ms_now();
            err_t e = dns_gethostbyname(BTPAN_HOST, &a, dns_cb, 0);
            if (e == ERR_OK) dns_cb(BTPAN_HOST, &a, 0);
            else if (e != ERR_INPROGRESS) { logc(RED, "DNS start failed %d", e); result = -1; }
        }
        if ((int32_t)(ms_now() - deadline) > 0) { logc(RED, "timeout in state %s", nbt_state_name(state)); result = -1; }
        draw();
    }
quit:
    if (!bt.port.ms) {                          /* the stack never started */
        logc(RED, "BTPAN FAIL");
        report_flush();
        api->bt_hci_close();
        return 0;
    }
    LOG("stats rx %u tx %u frames, drops %u/%u, h4 err %u, acl %ux%u",
        (unsigned)bt.rx_frames, (unsigned)bt.tx_frames, (unsigned)bt.rx_drop, (unsigned)bt.tx_drop,
        (unsigned)bt.h4_err, bt.acl_len, bt.acl_total);
    logc(result > 0 ? GREEN : RED, result > 0 ? "BTPAN PASS" : "BTPAN FAIL");
    report_flush();
    status_line = result > 0 ? "done: PASS (Home to exit)" : "done (Home to exit)";
    dirty = 1;
    /* keep the link serviced so the phone sees a clean close, then wait for Home */
    nbt_disconnect(&bt);
    uint32_t t_end = ms_now();
    while (ms_now() - t_end < BTPAN_END_WAIT_MS) {
        uint8_t buf[256];
        unsigned n = api->bt_hci_read(buf, sizeof buf);
        if (n) nbt_input(&bt, buf, n);
        nbt_poll(&bt);
        draw();
        api->input_service();
        if (api->input_poll() & NGAME_HOME) break;
    }
    api->bt_hci_close();
    return 0;
}
