/* Integrated NFC WSC hook (originally A7C NFC WiFi Direct.mod v1.0.0).
 * Included inside a7c_mishare.c so it reuses its PIC helpers, BSS and log_write.
 * Hooks libInfraNfc.so create_ndef_data GOT slot (0xE340) and rewrites Type 3
 * NDEF into standard WFA WSC (application/vnd.wfa.wsc) so Android NFC connects
 * directly to camera DIRECT-... without launching Sony app. */
#ifndef NFC_PART_H
#define NFC_PART_H

#define NFC_CREATE_NDEF_GOT      0xE340u
#define NFC_CREATE_NDEF_CODE_OFF 0x5194u
#define NFC_GOT_M_SSID           0xE488u
#define NFC_GOT_M_PASS           0xE418u
#define NFC_GOT_M_NDEF_DATA      0xE4A8u
#define NFC_GOT_M_NDEF_ATTR      0xE4A4u
#define NFC_GOT_M_NDEF_BLOCKS    0xE460u
#define NFC_GOT_M_NDEF_READ      0xE454u
#define NFC_GOT_M_NDEF_CREATED   0xE410u

/* Pure builders (host-testable). */
static int nfc_build_wsc_ndef(u8 *out, int outcap, const u8 *ssid, int slen,
                              const u8 *pass, int plen)
{
    static const char mime[24] = "application/vnd.wfa.wsc";
    int k, inner_start, cred_len;
    if (!out || outcap < 192) return -2;
    if (slen < 1 || slen > 32 || plen < 8 || plen > 63) return -1;
    out[0] = 0xD2;
    out[1] = 23;
    memcpy(out + 3, mime, 23);
    k = 26;
    out[k] = 0x10; out[k + 1] = 0x0E;
    inner_start = k + 4;
    k = inner_start;

    out[k] = 0x10; out[k + 1] = 0x45;
    out[k + 2] = (u8)((slen >> 8) & 0xff); out[k + 3] = (u8)(slen & 0xff);
    k += 4;
    memcpy(out + k, ssid, (size_t)slen); k += slen;

    out[k] = 0x10; out[k + 1] = 0x03;
    out[k + 2] = 0; out[k + 3] = 2; out[k + 4] = 0; out[k + 5] = 0x20;
    k += 6;

    out[k] = 0x10; out[k + 1] = 0x0F;
    out[k + 2] = 0; out[k + 3] = 2; out[k + 4] = 0; out[k + 5] = 0x08;
    k += 6;

    out[k] = 0x10; out[k + 1] = 0x27;
    out[k + 2] = (u8)((plen >> 8) & 0xff); out[k + 3] = (u8)(plen & 0xff);
    k += 4;
    memcpy(out + k, pass, (size_t)plen); k += plen;

    cred_len = k - inner_start;
    out[28] = (u8)((cred_len >> 8) & 0xff);
    out[29] = (u8)(cred_len & 0xff);
    out[2] = (u8)((k - 26) & 0xff);
    if (k > 192) return -3;
    return k;
}

static int nfc_apply_wsc_to_tag(u8 *nd, u8 *attr, u16 *blocks, u8 *readmap,
                                u8 *created, const u8 *ssid, int slen,
                                const u8 *pass, int plen)
{
    u8 tmp[256];
    int total, nb, nb12, i;
    u32 sum = 0;
    if (!nd || !attr || !blocks || !readmap || !created) return -10;
    total = nfc_build_wsc_ndef(tmp, 256, ssid, slen, pass, plen);
    if (total < 0) return total;
    nb = (total >> 4) + ((total & 15) ? 1 : 0);
    nb12 = nb < 12 ? nb : 12;

    memset(nd, 0, 256);
    memcpy(nd, tmp, (size_t)total);

    memset(attr, 0, 16);
    attr[0] = 0x10;
    attr[1] = (u8)nb12;
    attr[2] = (u8)nb12;
    attr[4] = (u8)nb;
    attr[13] = (u8)(total & 0xff);
    for (i = 0; i <= 13; i++) sum += attr[i];
    attr[14] = (u8)((sum >> 8) & 0xff);
    attr[15] = (u8)(sum & 0xff);

    *blocks = (u16)nb;
    for (i = 0; i < 17; i++) readmap[i] = 0;
    *created = 1;
    return total;
}

#ifndef NFC_HOST_TEST

static int nfc_open_rw(const char *p)
{
    return (int)sys3(5, (long)p, 0x441, 0666);
}
static void nfc_fd_write(int fd, const char *b, int n)
{
    int off = 0;
    if (fd <= 0) return;
    while (off < n) {
        long r = sys3(4, fd, (long)(b + off), n - off);
        if (r <= 0) break;
        off += (int)r;
    }
}
static void nfc_flush_logs(void)
{
    if (ST->nfc_logfd_sd > 0) sys3(118, ST->nfc_logfd_sd, 0, 0);
    if (ST->nfc_logfd_tmp > 0) sys3(118, ST->nfc_logfd_tmp, 0, 0);
}
static void nfc_log_raw(const char *b, int n)
{
    nfc_fd_write(ST->nfc_logfd_sd, b, n);
    nfc_fd_write(ST->nfc_logfd_tmp, b, n);
}
/* Write to MiShare log_write (lyra.log + UDP 192.168.1.211:55555) AND nfc_direct.log */
static void nfc_log_str(const char *s)
{
    int n = (int)strlen(s);
    log_write(s, n);
    nfc_log_raw(s, n);
}
static void nfc_log_num(const char *label, u32 v)
{
    char b[96]; int i = 0;
    while (label[i] && i < 60) { b[i] = label[i]; i++; }
    b[i++] = '=';
    if (!v) b[i++] = '0';
    else {
        char t[16]; int n = 0;
        while (v) { t[n++] = (char)('0' + (int)(v % 10)); v /= 10; }
        while (n) b[i++] = t[--n];
    }
    b[i++] = '\n';
    log_write(b, i);
    nfc_log_raw(b, i);
}
static void nfc_log_hex(const char *label, const u8 *d, int n)
{
    static const char hxs[] = "0123456789abcdef";
    char b[460]; int i = 0, j;
    while (*label && i < 30) { b[i] = *label; i++; label++; }
    b[i++] = ':';
    for (j = 0; j < n && i < 450; j++) {
        b[i++] = hxs[(d[j] >> 4) & 15];
        b[i++] = hxs[d[j] & 15];
    }
    b[i++] = '\n';
    log_write(b, i);
    nfc_log_raw(b, i);
}
static void nfc_open_logs(void)
{
    int fd = nfc_open_rw("/mnt/mmca1/nfc_direct.log");
    if (fd < 0) fd = nfc_open_rw("/media/mmca1/nfc_direct.log");
    if (fd < 0) fd = nfc_open_rw("/mnt/sd/nfc_direct.log");
    if (fd < 0) fd = nfc_open_rw("/mnt/sdcard1/nfc_direct.log");
    if (fd < 0) fd = nfc_open_rw("/mnt/mmc/nfc_direct.log");
    if (fd < 0) fd = nfc_open_rw("/media/sd/nfc_direct.log");
    ST->nfc_logfd_sd = fd > 0 ? fd : 0;
    fd = nfc_open_rw("/tmp/nfc_direct.log");
    ST->nfc_logfd_tmp = fd > 0 ? fd : 0;
}

__attribute__((visibility("hidden"), used, noinline))
void a7c_nfc_wsc_hook(void *self)
{
    u32 base = ST->nfc_base;
    u8 *nd, *attr, *readmap, *created;
    u16 *blocks;
    const u8 *ssid, *pass;
    int slen, plen, total;
    typedef void (*orig_create_fn)(void *);

    if (!base || !ST->nfc_installed) return;
    ((orig_create_fn)(uintptr_t)(base + NFC_CREATE_NDEF_CODE_OFF + 1u))(self);

    ST->nfc_hook_calls++;
    nd      = *(u8 **)(base + NFC_GOT_M_NDEF_DATA);
    attr    = *(u8 **)(base + NFC_GOT_M_NDEF_ATTR);
    blocks  = *(u16 **)(base + NFC_GOT_M_NDEF_BLOCKS);
    readmap = *(u8 **)(base + NFC_GOT_M_NDEF_READ);
    created = *(u8 **)(base + NFC_GOT_M_NDEF_CREATED);
    ssid    = *(const u8 **)(base + NFC_GOT_M_SSID);
    pass    = *(const u8 **)(base + NFC_GOT_M_PASS);
    if (!nd || !attr || !blocks || !readmap || !created || !ssid || !pass) {
        ST->nfc_last_fail = 100;
        return;
    }
    slen = 0; while (slen < 33 && ssid[slen]) slen++;
    plen = 0; while (plen < 65 && pass[plen]) plen++;

    total = nfc_apply_wsc_to_tag(nd, attr, blocks, readmap, created,
                                 ssid, slen, pass, plen);
    if (total < 0) {
        ST->nfc_last_fail = (u32)(-total);
        nfc_log_num("NFC rewrite FAIL code", ST->nfc_last_fail);
        nfc_flush_logs();
        return;
    }
    ST->nfc_last_fail = 0;
    ST->nfc_rewrite_ok++;
    nfc_log_num("NFC hook_calls", ST->nfc_hook_calls);
    nfc_log_num("NFC ndef_total", (u32)total);
    nfc_log_num("NFC pass_len", (u32)plen);
    nfc_log_hex("NFC_NDEF_HEX", nd, total);
    nfc_flush_logs();
}

static u32 nfc_hook_ptr_thumb(void)
{
    u32 v;
    __asm__ volatile("adr %0, a7c_nfc_wsc_hook" : "=r"(v));
    return v | 1u;
}

static void nfc_wsc_install(void)
{
    u32 base, got_orig, hp;
    if (ST->nfc_installed) return;
    nfc_open_logs();
    nfc_log_str("NFC WSC install begin (combined mod)\n");
    base = find_lib_base_named("libInfraNfc.so");
    if (!base) {
        nfc_log_str("NFC ERR: libInfraNfc.so not found\n");
        nfc_flush_logs();
        return;
    }
    ST->nfc_base = base;
    nfc_log_num("NFC base", base);
    if (*(volatile u16 *)(base + NFC_CREATE_NDEF_CODE_OFF) != 0xb5f0u) {
        nfc_log_num("NFC ERR prologue", *(volatile u16 *)(base + NFC_CREATE_NDEF_CODE_OFF));
        nfc_flush_logs();
        return;
    }
    got_orig = *(volatile u32 *)(base + NFC_CREATE_NDEF_GOT);
    ST->nfc_saved_got = got_orig;
    hp = nfc_hook_ptr_thumb();
    *(volatile u32 *)(base + NFC_CREATE_NDEF_GOT) = hp;
    if (*(volatile u32 *)(base + NFC_CREATE_NDEF_GOT) != hp) {
        nfc_log_str("NFC ERR: GOT write failed\n");
        nfc_flush_logs();
        return;
    }
    ST->nfc_installed = 1;
    nfc_log_num("NFC got_orig", got_orig);
    nfc_log_num("NFC got_hook", hp);
    nfc_log_str("NFC WSC installed ok\n");
    nfc_flush_logs();
}

static void nfc_wsc_uninstall(void)
{
    if (!ST->nfc_installed) return;
    *(volatile u32 *)(ST->nfc_base + NFC_CREATE_NDEF_GOT) = ST->nfc_saved_got;
    nfc_log_num("NFC got restored", *(volatile u32 *)(ST->nfc_base + NFC_CREATE_NDEF_GOT));
    nfc_log_str("NFC WSC unhooked\n");
    nfc_flush_logs();
    if (ST->nfc_logfd_sd > 0) sys3(6, ST->nfc_logfd_sd, 0, 0);
    if (ST->nfc_logfd_tmp > 0) sys3(6, ST->nfc_logfd_tmp, 0, 0);
    ST->nfc_logfd_sd = 0;
    ST->nfc_logfd_tmp = 0;
    ST->nfc_installed = 0;
}

#endif /* NFC_HOST_TEST */
#endif /* NFC_PART_H */
