#pragma once
#include <vantage/drivers/wifi.h>

#define WPA2_RSN_MAX 64U

enum {
    WPA2_IDLE,
    WPA2_WAIT_M1,
    WPA2_WAIT_M3,
    WPA2_M3_VERIFIED,
    WPA2_FAILED,
    WPA2_DONE
};

enum {
    WPA2_OK,
    WPA2_NO_RSN,
    WPA2_NO_ENTROPY,
    WPA2_SEND_FAILED,
    WPA2_M1_TIMEOUT,
    WPA2_BAD_M3,
    WPA2_KEY_INSTALL
};

typedef int (*Wpa2Random)(void* data, unsigned int bytes);

typedef struct {
    int state, failure;
    uint8_t pmk[32], ptk[48], snonce[32], anonce[32];
    uint8_t spa[6], aa[6], replay[8];
    uint8_t rsn[WPA2_RSN_MAX];
    unsigned int rsn_bytes, rsn_tries;
    int have_rsn, have_aa, have_snonce;
    uint32_t t0;
    unsigned int m1_count, m2_sent, m3_count;
    Wpa2Random random;
    uint8_t frame[WIFI_FRAME_MAX];
    uint32_t t_rsn;
} Wpa2;

int wpa2_begin(Wpa2* s, const unsigned char* ssid, unsigned int ssid_bytes, const unsigned char* passphrase, unsigned int passphrase_bytes, const unsigned char mac[6], Wpa2Random random);
void wpa2_end(Wpa2* s);
int wpa2_step(Wpa2* s, Wifi* w);