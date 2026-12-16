#include <vantage/drivers/wpa2.h>
#include <vantage/platform/pi4/io.h>

#define EAPOL_HDR 4U
#define KEY_BODY 95U
#define K_INFO 1U
#define K_REPLAY 5U
#define K_NONCE 13U
#define K_MIC 77U
#define K_DLEN 93U
#define M1_TIMEOUT_US 8000000U

static void wipe(void* m, size_t n) { volatile unsigned char* p = m; while (n--) *p++ = 0; }
static unsigned int rd16(const uint8_t* p) { return ((unsigned int)p[0] << 8) | p[1]; }
static int ct_equal(const uint8_t* a, const uint8_t* b, unsigned int n) {
    uint8_t d = 0; for (unsigned int i = 0; i < n; i++) d |= a[i] ^ b[i]; return d == 0;
}
static int is_zero(const uint8_t* p, unsigned int n) {
    uint8_t d = 0; for (unsigned int i = 0; i < n; i++) d |= p[i]; return d == 0;
}

typedef struct { uint32_t h[5]; uint64_t bytes; uint8_t buf[64]; unsigned int n; } Sha1;
static uint32_t rol(uint32_t x, unsigned int n) { return (x << n) | (x >> (32 - n)); }

static uint8_t sb[256], isb[256]; static int aes_ready;
static uint8_t rotl8(uint8_t x, int s) { return (uint8_t)((x << s) | (x >> (8 - s))); }
static uint8_t xt(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1B : 0)); }
static uint8_t gm(uint8_t x, uint8_t y) { uint8_t r = 0; while (y) { if (y & 1) r ^= x; x = xt(x); y >>= 1; } return r; }

static void aes_tables(void) {
    if (aes_ready) return;
    uint8_t p = 1, q = 1;
    do {
        p = (uint8_t)(p ^ (uint8_t)(p << 1) ^ ((p & 0x80) ? 0x1B : 0));
        q ^= (uint8_t)(q << 1); q ^= (uint8_t)(q << 2); q ^= (uint8_t)(q << 4);
        if (q & 0x80) q ^= 0x09;
        sb[p] = (uint8_t)(q ^ rotl8(q,1) ^ rotl8(q,2) ^ rotl8(q,3) ^ rotl8(q,4) ^ 0x63);
    } while (p != 1);
    sb[0] = 0x63;
    for (unsigned int i = 0; i < 256; i++) isb[sb[i]] = (uint8_t)i;
    aes_ready = 1;
}

static void aes_expand(const uint8_t key[16], uint8_t rk[176]) {
    memcpy(rk, key, 16);
    uint8_t rc = 1, t[4];
    for (unsigned int i = 16; i < 176; i += 4) {
        memcpy(t, rk + i - 4, 4);
        if (i % 16 == 0) {
            uint8_t x = t[0];
            t[0] = (uint8_t)(sb[t[1]] ^ rc); t[1] = sb[t[2]]; t[2] = sb[t[3]]; t[3] = sb[x];
            rc = xt(rc);
        }
        for (unsigned int j = 0; j < 4; j++) rk[i + j] = (uint8_t)(rk[i - 16 + j] ^ t[j]);
    }
}

static void aes_dec(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16], t[16];
    for (unsigned int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ rk[160 + i]);
    for (int r = 9; r >= 0; r--) {
        for (unsigned int c = 0; c < 4; c++)
            for (unsigned int row = 0; row < 4; row++)
                t[((c + row) & 3) * 4 + row] = isb[s[c * 4 + row]];   /* InvShiftRows + InvSubBytes */
        for (unsigned int i = 0; i < 16; i++) s[i] = (uint8_t)(t[i] ^ rk[r * 16 + i]);
        if (r) for (unsigned int c = 0; c < 4; c++) {                  /* InvMixColumns */
            uint8_t a0 = s[c*4], a1 = s[c*4+1], a2 = s[c*4+2], a3 = s[c*4+3];
            s[c*4]   = (uint8_t)(gm(a0,14) ^ gm(a1,11) ^ gm(a2,13) ^ gm(a3,9));
            s[c*4+1] = (uint8_t)(gm(a0,9)  ^ gm(a1,14) ^ gm(a2,11) ^ gm(a3,13));
            s[c*4+2] = (uint8_t)(gm(a0,13) ^ gm(a1,9)  ^ gm(a2,14) ^ gm(a3,11));
            s[c*4+3] = (uint8_t)(gm(a0,11) ^ gm(a1,13) ^ gm(a2,9)  ^ gm(a3,14));
        }
    }
    memcpy(out, s, 16);
}

static int aes_unwrap(const uint8_t kek[16], const uint8_t* in, unsigned int len, uint8_t* out) {
    if (len < 24 || len % 8) return -1;
    aes_tables();
    uint8_t rk[176], a[8], b[16];
    unsigned int n = len / 8 - 1;
    aes_expand(kek, rk);
    memcpy(a, in, 8); memcpy(out, in + 8, 8 * n);
    for (int j = 5; j >= 0; j--) {
        for (unsigned int i = n; i >= 1; i--) {
            unsigned int t = n * (unsigned int)j + i;
            memcpy(b, a, 8); b[7] ^= (uint8_t)t; b[6] ^= (uint8_t)(t >> 8);
            memcpy(b + 8, out + 8 * (i - 1), 8);
            aes_dec(rk, b, b);
            memcpy(a, b, 8); memcpy(out + 8 * (i - 1), b + 8, 8);
        }
    }
    uint8_t d = 0; for (unsigned int i = 0; i < 8; i++) d |= (uint8_t)(a[i] ^ 0xA6);
    wipe(rk, sizeof(rk)); wipe(b, sizeof(b));
    return d ? -1 : 0;
}

static void sha1_init(Sha1* s) {
    s->h[0] = 0x67452301U; s->h[1] = 0xEFCDAB89U; s->h[2] = 0x98BADCFEU;
    s->h[3] = 0x10325476U; s->h[4] = 0xC3D2E1F0U; s->bytes = 0; s->n = 0;
}
static void sha1_block(uint32_t h[5], const uint8_t* p) {
    uint32_t w[80], a, b, c, d, e, f, k, t;
    for (unsigned int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[4*i] << 24) | ((uint32_t)p[4*i+1] << 16) | ((uint32_t)p[4*i+2] << 8) | p[4*i+3];
    for (unsigned int i = 16; i < 80; i++) w[i] = rol(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
    for (unsigned int i = 0; i < 80; i++) {
        if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999U; }
        else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1U; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCU; }
        else             { f = b ^ c ^ d;                   k = 0xCA62C1D6U; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}
static void sha1_update(Sha1* s, const void* data, unsigned int len) {
    const uint8_t* p = data;
    while (len--) {
        s->buf[s->n++] = *p++; s->bytes++;
        if (s->n == 64) { sha1_block(s->h, s->buf); s->n = 0; }
    }
}
static void sha1_final(Sha1* s, uint8_t out[20]) {
    uint64_t bits = s->bytes * 8U;
    uint8_t pad = 0x80, zero = 0, len[8];
    sha1_update(s, &pad, 1);
    while (s->n != 56) sha1_update(s, &zero, 1);
    for (unsigned int i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_update(s, len, 8);
    for (unsigned int i = 0; i < 5; i++) {
        out[4*i] = (uint8_t)(s->h[i] >> 24); out[4*i+1] = (uint8_t)(s->h[i] >> 16);
        out[4*i+2] = (uint8_t)(s->h[i] >> 8); out[4*i+3] = (uint8_t)s->h[i];
    }
    wipe(s, sizeof(*s));
}

typedef struct { Sha1 in, out; } Hmac;
static void hmac_key(Hmac* h, const uint8_t* key, unsigned int klen) {
    uint8_t pad[64];
    memset(pad, 0x36, 64); for (unsigned int i = 0; i < klen; i++) pad[i] ^= key[i];
    sha1_init(&h->in); sha1_update(&h->in, pad, 64);
    memset(pad, 0x5c, 64); for (unsigned int i = 0; i < klen; i++) pad[i] ^= key[i];
    sha1_init(&h->out); sha1_update(&h->out, pad, 64);
    wipe(pad, sizeof(pad));
}
static void hmac_data(Hmac* h, const void* d, unsigned int n) { sha1_update(&h->in, d, n); }
static void hmac_done(Hmac* h, uint8_t out[20]) {
    uint8_t d[20];
    sha1_final(&h->in, d);
    sha1_update(&h->out, d, 20);
    sha1_final(&h->out, out);
    wipe(d, sizeof(d));
}

static void pbkdf2_sha1(const uint8_t* pw, unsigned int pwl, const uint8_t* salt, unsigned int sl, unsigned int iterations, uint8_t* out, unsigned int outl) {
    Hmac base; hmac_key(&base, pw, pwl);
    for (unsigned int block = 1; outl; block++) {
        uint8_t counter[4] = {(uint8_t)(block >> 24), (uint8_t)(block >> 16), (uint8_t)(block >> 8), (uint8_t)block};
        uint8_t u[20], t[20];
        Hmac h = base; hmac_data(&h, salt, sl); hmac_data(&h, counter, 4); hmac_done(&h, u);
        memcpy(t, u, 20);
        for (unsigned int i = 1; i < iterations; i++) {
            h = base; hmac_data(&h, u, 20); hmac_done(&h, u);
            for (unsigned int j = 0; j < 20; j++) t[j] ^= u[j];
        }
        unsigned int n = outl < 20 ? outl : 20;
        memcpy(out, t, n); out += n; outl -= n;
        wipe(u, 20); wipe(t, 20);
    }
    wipe(&base, sizeof(base));
}

static void derive_ptk(const uint8_t pmk[32], const uint8_t* aa, const uint8_t* spa,
                       const uint8_t* anonce, const uint8_t* snonce, uint8_t ptk[48]) {
    uint8_t data[100], out[60];
    memcpy(data, "Pairwise key expansion", 23);
    int a_low = memcmp(aa, spa, 6) < 0, n_low = memcmp(anonce, snonce, 32) < 0;
    memcpy(data + 23, a_low ? aa : spa, 6);  memcpy(data + 29, a_low ? spa : aa, 6);
    memcpy(data + 35, n_low ? anonce : snonce, 32); memcpy(data + 67, n_low ? snonce : anonce, 32);
    Hmac base; hmac_key(&base, pmk, 32);
    for (unsigned int i = 0; i < 3; i++) {
        data[99] = (uint8_t)i;
        Hmac h = base; hmac_data(&h, data, 100); hmac_done(&h, out + 20 * i);
    }
    memcpy(ptk, out, 48);
    wipe(out, sizeof(out)); wipe(&base, sizeof(base));
}

static void eapol_mic(const uint8_t kck[16], const uint8_t* pdu, unsigned int pdu_bytes, uint8_t mic[16]) {
    static const uint8_t zeros[16] = {0};
    uint8_t d[20];
    Hmac h; hmac_key(&h, kck, 16);
    hmac_data(&h, pdu, EAPOL_HDR + K_MIC);
    hmac_data(&h, zeros, 16);
    hmac_data(&h, pdu + EAPOL_HDR + K_MIC + 16, pdu_bytes - (EAPOL_HDR + K_MIC + 16));
    hmac_done(&h, d);
    memcpy(mic, d, 16); wipe(d, 20);
}

static void fail(Wpa2* s, int why, const char* text) {
    uart_writeText("[WPA2] failed: "); uart_writeText(text); uart_writeText("\n");
    s->state = WPA2_FAILED; s->failure = why;
    wipe(s->pmk, sizeof(s->pmk)); wipe(s->ptk, sizeof(s->ptk));
}

void wpa2_end(Wpa2* s) {
    wipe(s->pmk, sizeof(s->pmk)); wipe(s->ptk, sizeof(s->ptk)); wipe(s->frame, sizeof(s->frame));
    if (s->state != WPA2_FAILED) s->state = WPA2_IDLE;
}

int wpa2_begin(Wpa2* s, const unsigned char* ssid, unsigned int ssid_bytes, const unsigned char* pass, unsigned int pass_bytes, const unsigned char mac[6], Wpa2Random random) {
    if (!s || !ssid || !ssid_bytes || ssid_bytes > 32 || !pass || pass_bytes < 8 || pass_bytes > 63 || !mac || !random) return HW_INVALID;
    wipe(s, sizeof(*s));
    pbkdf2_sha1(pass, pass_bytes, ssid, ssid_bytes, 4096, s->pmk, 32);
    memcpy(s->spa, mac, 6);
    s->random = random;
    s->state = WPA2_WAIT_M1;
    return HW_OK;
}

static int send_m2(Wpa2* s, Wifi* w, uint8_t eapol_version) {
    uint8_t f[14 + EAPOL_HDR + KEY_BODY + WPA2_RSN_MAX] = {0};
    unsigned int body = KEY_BODY + s->rsn_bytes;
    memcpy(f, s->aa, 6); memcpy(f + 6, s->spa, 6); f[12] = 0x88; f[13] = 0x8e;
    uint8_t* pdu = f + 14;
    pdu[0] = eapol_version; pdu[1] = 3; pdu[2] = (uint8_t)(body >> 8); pdu[3] = (uint8_t)body;
    uint8_t* k = pdu + EAPOL_HDR;
    k[0] = 2;
    k[K_INFO] = 0x01; k[K_INFO + 1] = 0x0A;
    memcpy(k + K_REPLAY, s->replay, 8);
    memcpy(k + K_NONCE, s->snonce, 32);
    k[K_DLEN] = (uint8_t)(s->rsn_bytes >> 8); k[K_DLEN + 1] = (uint8_t)s->rsn_bytes;
    memcpy(k + KEY_BODY, s->rsn, s->rsn_bytes);
    eapol_mic(s->ptk, pdu, EAPOL_HDR + body, k + K_MIC);
    int r = wifi_eapol_send(w, f, 14 + EAPOL_HDR + body);
    wipe(f, sizeof(f));
    return r;
}

static int make_snonce(Wpa2* s) {
    if (s->have_snonce) return 0;
    for (unsigned int i = 0; i < 2; i++)
        if (s->random(s->snonce + 16 * i, 16) != 0) return -1;
    s->have_snonce = 1;
    return 0;
}

static void probe(Wifi* w, const char* where) {
    uart_writeText("[WPA2] probe "); uart_writeText(where); uart_writeText(": ");
    int r = wifi_ping(w);
    uart_writeText(r == HW_OK ? "ioctl answered\n" : "ioctl FAILED\n");
}

static void on_m1(Wpa2* s, Wifi* w, const uint8_t* f, const uint8_t* k) {
    uart_writeText("[WPA2] M1 received\n");
    if (is_zero(k + K_NONCE, 32)) return;
    if (!s->have_aa) { memcpy(s->aa, f + 6, 6); s->have_aa = 1; }
    else if (memcmp(s->aa, f + 6, 6)) return;
    memcpy(s->anonce, k + K_NONCE, 32);
    memcpy(s->replay, k + K_REPLAY, 8);
    s->m1_count++;
    if (make_snonce(s)) { fail(s, WPA2_NO_ENTROPY, "no entropy for SNonce"); return; }
    derive_ptk(s->pmk, s->aa, s->spa, s->anonce, s->snonce, s->ptk);
    int r = send_m2(s, w, f[14]);
    if (r != HW_OK) {
        uart_writeText("[WPA2] M2 send result=");
        uart_writeHex((uint32_t)r);
        uart_writeText("\n");
        fail(s, WPA2_SEND_FAILED, "M2 send"); return;
    }
    s->m2_sent++; s->state = WPA2_WAIT_M3;
    uart_writeText("[WPA2] M2 sent\n");
    if (s->m2_sent == 1) probe(w, "after M2");
}

static int send_m4(Wpa2* s, Wifi* w, uint8_t eapol_version, const uint8_t* m3_keylen) {
    uint8_t f[14 + EAPOL_HDR + KEY_BODY] = {0};
    memcpy(f, s->aa, 6); memcpy(f + 6, s->spa, 6); f[12] = 0x88; f[13] = 0x8e;
    uint8_t* pdu = f + 14;
    pdu[0] = eapol_version; pdu[1] = 3; pdu[2] = 0; pdu[3] = KEY_BODY;
    uint8_t* k = pdu + EAPOL_HDR;
    k[0] = 2; k[K_INFO] = 0x03; k[K_INFO + 1] = 0x0A;
    k[3] = m3_keylen[0]; k[4] = m3_keylen[1];
    memcpy(k + K_REPLAY, s->replay, 8);
    eapol_mic(s->ptk, pdu, EAPOL_HDR + KEY_BODY, k + K_MIC);
    int r = wifi_eapol_send(w, f, sizeof(f));
    wipe(f, sizeof(f));
    return r;
}

static void on_m3(Wpa2* s, Wifi* w, const uint8_t* f, const uint8_t* k, unsigned int body) {
    if (s->state != WPA2_WAIT_M3) return;
    if (memcmp(k + K_REPLAY, s->replay, 8) <= 0) return;
    if (memcmp(k + K_NONCE, s->anonce, 32)) return;
    uint8_t mic[16];
    eapol_mic(s->ptk, f + 14, EAPOL_HDR + body, mic);
    int ok = ct_equal(mic, k + K_MIC, 16); wipe(mic, 16);
    if (!ok) { uart_writeText("[WPA2] M3 MIC mismatch (dropped)\n"); return; }
    s->m3_count++;

    unsigned int dlen = rd16(k + K_DLEN);
    uint8_t plain[256], gtk[16]; unsigned int gtk_id = 0; int have_gtk = 0;
    if (dlen < 24 || dlen % 8 || dlen - 8 > sizeof(plain) ||
        aes_unwrap(s->ptk + 16, k + KEY_BODY, dlen, plain)) {
        fail(s, WPA2_BAD_M3, "M3 key data unwrap failed"); return;
    }
    for (unsigned int i = 0; i + 2 <= dlen - 8; ) {
        unsigned int id = plain[i], len = plain[i + 1];
        if (id == 0xdd && len == 0) break;
        if (i + 2 + len > dlen - 8) break;
        if (id == 0xdd && len >= 4 + 2 + 16 && !memcmp(plain + i + 2, "\x00\x0f\xac\x01", 4)) {
            gtk_id = plain[i + 6] & 3U;
            memcpy(gtk, plain + i + 8, 16); have_gtk = 1;
        }
        i += 2 + len;
    }
    wipe(plain, sizeof(plain));
    if (!have_gtk) { fail(s, WPA2_BAD_M3, "no GTK KDE in M3"); return; }

    memcpy(s->replay, k + K_REPLAY, 8);
    int r = send_m4(s, w, f[14], k + 3);
    if (r != HW_OK) { wipe(gtk, 16); fail(s, WPA2_SEND_FAILED, "M4 send"); return; }
    uart_writeText("[WPA2] M4 sent\n");
    probe(w, "after M4");

    command_int(w, 86, 0);

    if (wifi_install_key(w, 0, s->ptk + 32, s->aa, 0) != HW_OK ||
        wifi_install_key(w, gtk_id, gtk, NULL, 1) != HW_OK ||
        wifi_set_keyed(w) != HW_OK) {
        wipe(gtk, 16);
        fail(s, WPA2_KEY_INSTALL, "key install");
        return;
    }
    wipe(gtk, 16);
    s->state = WPA2_DONE;
    uart_writeText("[WPA2] keys installed\n");
}

static void on_frame(Wpa2* s, Wifi* w, unsigned int n) {
    const uint8_t* f = s->frame;
    if (n < 14 + EAPOL_HDR + KEY_BODY || rd16(f + 12) != 0x888EU || f[15] != 3) return;
    unsigned int body = rd16(f + 16);
    if (body < KEY_BODY || 14 + EAPOL_HDR + body > n) return;
    const uint8_t* k = f + 14 + EAPOL_HDR;
    if (k[0] != 2 || memcmp(f, s->spa, 6)) return;
    if (KEY_BODY + rd16(k + K_DLEN) > body) return;
    unsigned int info = rd16(k + K_INFO);
    if (info == 0x008A) on_m1(s, w, f, k);
    else if ((info & 7U) == 2U && (info & 0x01C8U) == 0x01C8U) on_m3(s, w, f, k, body);
    else { uart_writeText("[WPA2] ignoring key_info="); uart_writeHex(info); uart_writeText("\n"); }
}

int wpa2_step(Wpa2* s, Wifi* w) {
    if (s->state != WPA2_WAIT_M1 && s->state != WPA2_WAIT_M3) return 0;
    if (!w->joining && !w->connected) { wpa2_end(s); return 0; }
    uint32_t now = w->bus.time_us(w->bus.context);

    if (!s->have_rsn) {
        if (!w->associated) return 0;
        if (s->rsn_tries && now - s->t_rsn < 100000U) return 0;
        s->t_rsn = now;
        uint8_t ies[512]; unsigned int n = 0;
        if (wifi_assoc_req_ies(w, ies, sizeof(ies), &n) == HW_OK) {
            for (unsigned int i = 0; i + 2 <= n && !s->have_rsn; i += 2U + ies[i + 1]) {
                if (i + 2U + ies[i + 1] > n) break;
                if (ies[i] == 48 && 2U + ies[i + 1] <= WPA2_RSN_MAX) {
                    s->rsn_bytes = 2U + ies[i + 1];
                    memcpy(s->rsn, ies + i, s->rsn_bytes);
                    s->have_rsn = 1; s->t0 = now;
                    uart_writeText("[WPA2] RSN IE from assoc request, bytes="); uart_writeHex(s->rsn_bytes);
                    uart_writeText("\n");
                }
            }
        }
        wipe(ies, sizeof(ies));
        if (!s->have_rsn && ++s->rsn_tries >= 20) fail(s, WPA2_NO_RSN, "no RSN IE in association request");
        return 0;
    }

    int n = wifi_eapol_receive(w, s->frame, sizeof(s->frame));
    if (n > 0) {
        on_frame(s, w, (unsigned int)n);
        wipe(s->frame, sizeof(s->frame));
        return 1;
    }
    if (s->state == WPA2_WAIT_M1 && now - s->t0 >= M1_TIMEOUT_US) fail(s, WPA2_M1_TIMEOUT, "no M1 from AP");
    return 0;
}