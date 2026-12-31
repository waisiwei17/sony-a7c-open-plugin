/* Host unit tests for the pure WSC NDEF / Type 3 attribute builders in nfc_part.h. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define NFC_HOST_TEST 1
#include "nfc_part.h"

static int expect(int cond, const char *what)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", what);
        return 1;
    }
    return 0;
}

static int check_case(const u8 *ssid, int slen, const u8 *pass, int plen,
                      int expected_total, const char *label)
{
    u8 nd[256], attr[16], readmap[32];
    u16 blocks = 0;
    u8 created = 0;
    u8 direct[256];
    int total, nb, i, fails = 0;
    u32 sum = 0;

    for (i = 0; i < 256; i++) nd[i] = 0xAA;
    for (i = 0; i < 32; i++) readmap[i] = 0x55;
    memset(attr, 0x5A, sizeof(attr));

    total = nfc_apply_wsc_to_tag(nd, attr, &blocks, readmap, &created,
                                 ssid, slen, pass, plen);
    fails += expect(total == expected_total, label);
    if (total < 0) return fails;
    nb = (total + 15) / 16;
    fails += expect(blocks == nb, "blocks matches ceil(total/16)");
    fails += expect(created == 1, "created flag set to 1");

    /* Bare NDEF record header + 23-byte WSC MIME type */
    fails += expect(nd[0] == 0xD2 && nd[1] == 23 && nd[2] == total - 26, "NDEF header D2 17 plen");
    fails += expect(memcmp(nd + 3, "application/vnd.wfa.wsc", 23) == 0, "WSC MIME string");
    fails += expect(nd[26] == 0x10 && nd[27] == 0x0E, "CREDENTIAL TLV tag 0x100E");
    {
        int cred_len = (nd[28] << 8) | nd[29];
        fails += expect(cred_len == total - 30, "CREDENTIAL inner length matches total - 30");
    }

    /* Inner TLVs: 0x1045 SSID, 0x1003 auth 0x0020, 0x100F enc 0x0008, 0x1027 KEY */
    {
        int p = 30;
        fails += expect(nd[p] == 0x10 && nd[p+1] == 0x45 &&
                        ((nd[p+2] << 8) | nd[p+3]) == slen &&
                        memcmp(nd + p + 4, ssid, (size_t)slen) == 0, "SSID TLV exact");
        p += 4 + slen;
        {
            static const u8 auth_enc[] = { 0x10, 0x03, 0x00, 0x02, 0x00, 0x20,
                                           0x10, 0x0F, 0x00, 0x02, 0x00, 0x08 };
            fails += expect(memcmp(nd + p, auth_enc, sizeof(auth_enc)) == 0, "WPA2-PSK + AES TLVs");
        }
        p += 12;
        fails += expect(nd[p] == 0x10 && nd[p+1] == 0x27 &&
                        ((nd[p+2] << 8) | nd[p+3]) == plen &&
                        memcmp(nd + p + 4, pass, (size_t)plen) == 0, "KEY TLV exact");
        fails += expect(p + 4 + plen == total, "no trailing bytes after KEY TLV");
    }

    /* Tail of NDEF buffer cleared, Type 3 attribute block fields & checksum */
    for (i = total; i < 256; i++) {
        if (nd[i] != 0) { fails += expect(0, "NDEF tail zeroed"); break; }
    }
    fails += expect(attr[0] == 0x10 && attr[1] == (nb < 12 ? nb : 12) &&
                    attr[2] == (nb < 12 ? nb : 12) && attr[4] == nb, "attribute nb fields");
    fails += expect(attr[12] == 0 && attr[13] == (total & 0xFF), "attribute length low byte at [13]");
    for (i = 0; i <= 13; i++) sum += attr[i];
    fails += expect(attr[14] == ((sum >> 8) & 0xFF) && attr[15] == (sum & 0xFF), "attribute BE16 checksum");
    for (i = 0; i < 17; i++) {
        if (readmap[i] != 0) { fails += expect(0, "readmap[0..16] cleared"); break; }
    }
    fails += expect(readmap[17] == 0x55, "readmap bytes beyond 16 untouched");

    /* Pure builder agrees with apply result */
    memset(direct, 0, sizeof(direct));
    fails += expect(nfc_build_wsc_ndef(direct, sizeof(direct), ssid, slen, pass, plen) == total &&
                    memcmp(direct, nd, (size_t)total) == 0, "direct builder matches apply buffer");
    return fails;
}

int main(void)
{
    int fails = 0;
    u8 nd[256], attr[16], readmap[16];
    u16 blocks = 1;
    u8 created = 0;
    const u8 ssid_typ[] = "DIRECT-zzZ9:ZZZ-ZZ99"; /* 20 bytes */
    const u8 pass_typ[] = "abcdefgh";
    u8 ssid_max[32], pass_max[63];
    size_t i;

    fails += check_case(ssid_typ, (int)strlen((const char *)ssid_typ),
                        pass_typ, (int)strlen((const char *)pass_typ), 78, "typical 20+8 -> 78B");
    for (i = 0; i < sizeof(ssid_max); i++) ssid_max[i] = (u8)('A' + (i % 26));
    for (i = 0; i < sizeof(pass_max); i++) pass_max[i] = (u8)('0' + (i % 10));
    fails += check_case(ssid_max, 32, pass_max, 63, 145, "max 32+63 -> 145B (10 blocks)");

    /* Invalid bounds must be rejected cleanly */
    fails += expect(nfc_build_wsc_ndef(nd, 256, ssid_typ, 0, pass_typ, 8) < 0, "reject empty SSID");
    fails += expect(nfc_build_wsc_ndef(nd, 256, ssid_typ, 33, pass_typ, 8) < 0, "reject SSID > 32");
    fails += expect(nfc_build_wsc_ndef(nd, 256, ssid_typ, 20, pass_typ, 7) < 0, "reject pass < 8");
    fails += expect(nfc_build_wsc_ndef(nd, 256, ssid_typ, 20, pass_max, 64) < 0, "reject pass > 63");
    fails += expect(nfc_build_wsc_ndef(nd, 100, ssid_typ, 20, pass_typ, 8) == -2, "reject outcap < 192");
    fails += expect(nfc_apply_wsc_to_tag(NULL, attr, &blocks, readmap, &created,
                                         ssid_typ, 20, pass_typ, 8) == -10, "reject NULL tag pointers");

    if (fails) {
        fprintf(stderr, "NFC WSC unit tests FAILED (%d)\n", fails);
        return 1;
    }
    printf("PASS NFC WSC NDEF and Type 3 attribute unit tests\n");
    return 0;
}
