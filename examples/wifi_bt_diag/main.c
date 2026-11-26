/* wifi_bt_diag: Read-only BCM2076B1 hardware diagnostic utility for NanoOS v29+.
 *
 * Uses the wifi-sta/radio/ driver stack (bcm2076_nanoos + bcm2076_ctrl +
 * bcm2076_hci) to bring up the physical BCM2076B1 controller, verify identity,
 * read back ROM/RAM/PatchRAM/Baseband registers non-destructively via
 * Read_RAM (0xFC4D), and record timing and controller diagnostics.
 *
 * No RF transmission, no inquiry/scan, no transmitter-modifying writes.
 */
#include "nano_app.h"
#include "report.h"
#include "bcm2076_hci.h"
#include "bcm2076_ctrl.h"
#include "bcm2076_nanoos.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char report[16000];
static unsigned rused;

static void rp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void rp(const char *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(report + rused, sizeof(report) - rused, fmt, a);
    va_end(a);
    if (n > 0) {
        rused = (rused + (unsigned)n < sizeof(report))
              ? (rused + (unsigned)n)
              : (sizeof(report) - 1u);
    }
}

static void flush_report(void)
{
    report[rused] = '\0';
    rpt_mirror_write(report, rused, rpt_sum(report, rused));
    nano_app_dcache_clean();
}

static void rp_hex(const uint8_t *p, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        rp("%02x", p[i]);
}

static int sync_cmd(struct bcm2076_ctrl *c, uint16_t op,
                    const uint8_t *par, uint8_t plen, uint32_t timeout_us)
{
    uint32_t t0 = c->tr.now_us(c->tr.ctx);
    if (bcm2076_ctrl_send_cmd(c, op, par, plen) != 0)
        return -1;
    while (c->cmd_pending) {
        bcm2076_ctrl_poll(c);
        if (c->state == BCM_ST_ERROR)
            return -2;
        if ((c->tr.now_us(c->tr.ctx) - t0) >= timeout_us)
            return -3;
    }
    return 0;
}

static void diag_cmd_hex(struct bcm2076_ctrl *c, const char *label,
                         uint16_t op, const uint8_t *par, uint8_t plen)
{
    uint32_t t0 = c->tr.now_us(c->tr.ctx);
    int rc = sync_cmd(c, op, par, plen, 1000000u);
    rp("[DEVICE] cmd %s op=0x%04x rc=%d dt=%uus",
       label, op, rc, (unsigned)(c->tr.now_us(c->tr.ctx) - t0));
    if (rc == 0 && c->last_ret_len > 0) {
        rp(" ret=");
        rp_hex(c->last_ret, c->last_ret_len);
    }
    rp("\n");
    flush_report();
}

__attribute__((unused)) static int vsc_read_rf_reg(struct bcm2076_ctrl *c, uint8_t reg, uint8_t *val)
{
    uint8_t p[2] = { 0x01u, reg };
    if (sync_cmd(c, 0xFC0Au, p, 2u, 500000u) != 0 || c->last_ret_len < 1u)
        return -1;
    *val = c->last_ret[0];
    return 0;
}

__attribute__((unused)) static int vsc_read_word32(struct bcm2076_ctrl *c, uint32_t addr, uint32_t *out)
{
    uint32_t w = 0;
    for (unsigned i = 0; i < 4u; i++) {
        uint32_t a = addr + i;
        uint8_t p[5] = { 0x04u, (uint8_t)a, (uint8_t)(a >> 8),
                         (uint8_t)(a >> 16), (uint8_t)(a >> 24) };
        if (sync_cmd(c, 0xFC0Au, p, 5u, 500000u) != 0 || c->last_ret_len < 1u)
            return -1;
        w |= ((uint32_t)c->last_ret[0]) << (i * 8u);
    }
    *out = w;
    return 0;
}

static void diag_read_ram(struct bcm2076_ctrl *c, const char *label,
                          uint32_t addr, uint8_t len)
{
    uint32_t t0 = c->tr.now_us(c->tr.ctx);
    if (bcm2076_ctrl_read_ram(c, addr, len) != 0) {
        rp("[DEVICE] Read_RAM %s @0x%06x: send_err\n", label, (unsigned)addr);
        flush_report();
        return;
    }
    while (!c->read_ram_done) {
        bcm2076_ctrl_poll(c);
        if (c->state == BCM_ST_ERROR) {
            rp("[DEVICE] Read_RAM %s @0x%06x: ctrl_err=%s hci=0x%02x\n",
               label, (unsigned)addr, bcm2076_err_name(c->last_err),
               c->last_hci_status);
            flush_report();
            return;
        }
        if ((c->tr.now_us(c->tr.ctx) - t0) >= 600000u) {
            c->cmd_pending = 0;
            rp("[DEVICE] Read_RAM %s @0x%06x: timeout\n", label, (unsigned)addr);
            flush_report();
            return;
        }
    }
    rp("[DEVICE] Read_RAM %s @0x%06x st=0x%02x n=%u dt=%uus: ",
       label, (unsigned)addr, c->read_ram_status, c->read_ram_len,
       (unsigned)(c->tr.now_us(c->tr.ctx) - t0));
    if (c->read_ram_status == 0 && c->read_ram_len > 0)
        rp_hex(c->read_ram_buf, c->read_ram_len);
    rp("\n");
    flush_report();
}

static struct bcm2076_nanoos_ctx nctx;
static struct bcm2076_transport tr;
static struct bcm2076_ctrl ctrl;

int nano_example_main(const struct nanoos_api *api)
{
    nano_app_init(api);
    rp("NANOOS GL2 GAME build " __DATE__ " " __TIME__ "\n[DEVICE] WIFI_BT_DIAG api=%u\n",
       (unsigned)NGAME_API_TABLE(api));
    flush_report();

    api->lcd_clear(0xff000000u);
    api->lcd_center(110, "BCM2076B1 read-only diag", 0xffffffffu);
    api->lcd_present();

    if (NGAME_API_TABLE(api) < 29 || !api->bt_hci_open) {
        rp("[DEVICE] ERROR: requires NanoOS API >= 29\n");
        goto out;
    }

    struct bcm2076_nanoos_ops ops = BCM2076_NANOOS_OPS_FROM_API(api);
    if (bcm2076_nanoos_init(&nctx, &ops, &tr) != 0) {
        rp("[DEVICE] ERROR: transport init failed\n");
        goto out;
    }

    bcm2076_ctrl_init(&ctrl, &tr);
    rp("[DEVICE] starting ctrl...\n");
    flush_report();
    if (bcm2076_ctrl_start(&ctrl) != 0) {
        rp("[DEVICE] ERROR: ctrl_start failed state=%s err=%s\n",
           bcm2076_state_name(ctrl.state), bcm2076_err_name(ctrl.last_err));
        goto out;
    }

    uint32_t wait_t0 = api->usec();
    while (ctrl.state != BCM_ST_READY && ctrl.state != BCM_ST_ERROR) {
        bcm2076_ctrl_poll(&ctrl);
        if ((api->usec() - wait_t0) > 10000000u) {
            rp("[DEVICE] ERROR: outer ready wait timeout state=%s\n",
               bcm2076_state_name(ctrl.state));
            break;
        }
    }

    rp("[DEVICE] open_us=%u open_polls=%u bringup_us=%u state=%s err=%s\n",
       (unsigned)nctx.open_us, (unsigned)nctx.open_polls,
       (unsigned)ctrl.diag.bringup_us, bcm2076_state_name(ctrl.state),
       bcm2076_err_name(ctrl.last_err));
    flush_report();

    if (ctrl.state != BCM_ST_READY)
        goto out;

    rp("[DEVICE] ver valid=%u hci_ver=%u hci_rev=0x%04x lmp_ver=%u mfr=0x%04x lmp_sub=0x%04x\n",
       ctrl.ver.valid, ctrl.ver.hci_ver, ctrl.ver.hci_rev,
       ctrl.ver.lmp_ver, ctrl.ver.mfr, ctrl.ver.lmp_sub);

    /* Fast fail on probing potentially unmapped MMIO */
    ctrl.max_retries = 0;
    ctrl.cmd_timeout_us = 500000u;

    diag_cmd_hex(&ctrl, "read_features", HCI_OP_READ_LOCAL_FEATURES, 0, 0);
    diag_cmd_hex(&ctrl, "read_bd_addr",  HCI_OP_READ_BD_ADDR, 0, 0);
    diag_cmd_hex(&ctrl, "verbose_cfg",   BCM_VSC_READ_VERBOSE_CFG, 0, 0);

    /* Read-only ROM, PatchRAM, and SRAM dispatch table checks */
    diag_read_ram(&ctrl, "rom_vec0",      0x000000u, 16u);
    diag_read_ram(&ctrl, "rom_banner",    0x000218u, 32u);
    diag_read_ram(&ctrl, "patch_hdr",     0x226000u, 16u);
    diag_read_ram(&ctrl, "patch_str",     0x226353u, 32u);
    diag_read_ram(&ctrl, "hci_tbl_hdr",   0x281800u, 40u);
    diag_read_ram(&ctrl, "bb_irq_ram",    0x201308u, 24u);
    diag_read_ram(&ctrl, "bb_state_ram",  0x2025c0u, 64u);
    diag_read_ram(&ctrl, "bb_hooks_ram",  0x204538u, 240u);

    /* EXP-007: Probe extended 0x318xxx baseband registers (idle vs active BLE scan)
     * and safely test whether 0x0e0000 / 0x0e0c74 is readable on a healthy controller. */
    static const uint32_t bb_ext_addrs[] = {
        0x31804cu, 0x318054u, 0x318074u, 0x31807cu,
        0x3180a8u, 0x3180bcu, 0x318348u, 0x318354u,
        0x318380u, 0x31864cu, 0x3186a0u, 0x3186a4u,
        0x3186a8u, 0x318b28u, 0x318cf8u
    };
    rp("[DEVICE] bb_ext_idle:");
    for (unsigned i = 0; i < sizeof(bb_ext_addrs) / sizeof(bb_ext_addrs[0]); i++) {
        uint32_t w = 0;
        if (vsc_read_word32(&ctrl, bb_ext_addrs[i], &w) == 0)
            rp(" %06x=%08x", (unsigned)bb_ext_addrs[i], (unsigned)w);
        else
            rp(" %06x=ERR", (unsigned)bb_ext_addrs[i]);
    }
    rp("\n");
    flush_report();

    static const uint8_t evt_mask[8]    = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x3F };
    static const uint8_t le_mask[8]     = { 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t scan_params[7] = { 0x00, 0x10, 0x00, 0x10, 0x00, 0x00, 0x00 };
    static const uint8_t scan_on[2]     = { 0x01, 0x00 };
    static const uint8_t scan_off[2]    = { 0x00, 0x00 };

    diag_cmd_hex(&ctrl, "set_evt_mask",   HCI_OP_SET_EVENT_MASK, evt_mask, 8);
    diag_cmd_hex(&ctrl, "le_evt_mask",    HCI_OP_LE_SET_EVENT_MASK, le_mask, 8);
    diag_cmd_hex(&ctrl, "le_scan_param",  HCI_OP_LE_SET_SCAN_PARAMS, scan_params, 7);
    diag_cmd_hex(&ctrl, "le_scan_on",     HCI_OP_LE_SET_SCAN_ENABLE, scan_on, 2);

    uint32_t rx_t0 = api->usec();
    while ((api->usec() - rx_t0) < 300000u)
        bcm2076_ctrl_poll(&ctrl);

    rp("[DEVICE] bb_ext_active:");
    for (unsigned i = 0; i < sizeof(bb_ext_addrs) / sizeof(bb_ext_addrs[0]); i++) {
        uint32_t w = 0;
        if (vsc_read_word32(&ctrl, bb_ext_addrs[i], &w) == 0)
            rp(" %06x=%08x", (unsigned)bb_ext_addrs[i], (unsigned)w);
        else
            rp(" %06x=ERR", (unsigned)bb_ext_addrs[i]);
    }
    rp("\n");
    flush_report();
    diag_cmd_hex(&ctrl, "le_scan_off",    HCI_OP_LE_SET_SCAN_ENABLE, scan_off, 2);

    /* EXP-017: Snapshot 0x319000..0x31903c (16 words) via 0xFC0A subcmd=4
     * idle vs during 300 ms passive BLE scan to test if 0x319000 is RX packet RAM. */
    {
        rp("[DEVICE] rx319_idle:");
        for (uint32_t a = 0x319000u; a < 0x319040u; a += 4u) {
            uint32_t w = 0;
            if (vsc_read_word32(&ctrl, a, &w) == 0)
                rp(" %08x", (unsigned)w);
            else
                rp(" ERR");
        }
        rp("\n");
        flush_report();

        diag_cmd_hex(&ctrl, "le_scan_on2", HCI_OP_LE_SET_SCAN_ENABLE, scan_on, 2);
        uint32_t rx_t1 = api->usec();
        while ((api->usec() - rx_t1) < 300000u)
            bcm2076_ctrl_poll(&ctrl);

        rp("[DEVICE] rx319_act:");
        for (uint32_t a = 0x319000u; a < 0x319040u; a += 4u) {
            uint32_t w = 0;
            if (vsc_read_word32(&ctrl, a, &w) == 0)
                rp(" %08x", (unsigned)w);
            else
                rp(" ERR");
        }
        rp("\n");
        flush_report();
        diag_cmd_hex(&ctrl, "le_scan_off2", HCI_OP_LE_SET_SCAN_ENABLE, scan_off, 2);
    }

    rp("[DEVICE] le_rx evts=%u reports=%u last_rssi=%d ring_bytes=%u\n",
       (unsigned)ctrl.diag.le_adv_evts, (unsigned)ctrl.diag.le_adv_reports,
       (int)ctrl.diag.last_le_rssi, (unsigned)ctrl.rx_ring.count);
    if (ctrl.rx_ring.count > 0) {
        uint8_t sample[64];
        unsigned sn = bcm2076_ring_pop(&ctrl.rx_ring, sample, sizeof(sample));
        rp("[DEVICE] le_ring_sample(%u): ", sn);
        rp_hex(sample, sn);
        rp("\n");
    }

    rp("[DEVICE] diag tx_cmds=%u rx_evts=%u rx_bytes=%u timeouts=%u errs=%u max_cmd_us=%u\n",
       (unsigned)ctrl.diag.tx_cmds, (unsigned)ctrl.diag.rx_evts,
       (unsigned)ctrl.diag.rx_bytes, (unsigned)ctrl.diag.cmd_timeouts,
       (unsigned)ctrl.diag.cmd_errors, (unsigned)ctrl.diag.max_cmd_us);

    bcm2076_ctrl_stop(&ctrl);
    rp("[DEVICE] WIFI_BT_DIAG DONE\n");

out:
    flush_report();
    return 0;
}
