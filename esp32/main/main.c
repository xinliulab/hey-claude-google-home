// Listens to the two microphones of a 2016 Google Home while the speaker keeps working by itself.
// Wires soldered to four neighbouring pins:  brown TP5 clock -> 13,  white TP6 sound -> 14,  red TP17 5 V -> 5V,  black TP4 ground -> G.
// The same four wires through a USB cable into the socket marked "USB" (GPIO20, GPIO19) work too:
// the program looks for the clock on all four pins, so clock and sound may also be swapped.
// The socket marked "COM" is for loading programs and for the commands below.
// Both pins are inputs only: this board never drives the speaker's lines.
// Commands (one line each, 921600 baud):  id | net | wifi <name><TAB><password> | forget | clk | rec <seconds> | raw | wake | light <letter>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "wake.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_pdm.h"
#include "driver/pulse_cnt.h"
#include "driver/uart.h"
#include "soc/usb_serial_jtag_struct.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "filters.h"
#include "net.h"
#include "light.h"
#include "esp_system.h"
#include "freertos/semphr.h"
static int PIN_CLK = 13, PIN_DAT = 14;          // set by find_clock()
#define BAUD 921600

static volatile uint32_t lost;

static void out(const void *p, size_t n) {
    const uint8_t *b = p;
    while (n) {
        int w = uart_write_bytes(UART_NUM_0, b, n > 2048 ? 2048 : n);
        if (w <= 0) return;                 // the computer stopped reading
        b += w; n -= w;
    }
}
#define SAY(...) do { char s_[200]; int k_ = snprintf(s_, sizeof s_, __VA_ARGS__); out(s_, k_); } while (0)

static void inputs_only(void) {
    USB_SERIAL_JTAG.conf0.pad_pull_override = 1; USB_SERIAL_JTAG.conf0.dp_pullup = 0; USB_SERIAL_JTAG.conf0.usb_pad_enable = 0;   // the socket is not USB here
    gpio_config_t c = {.pin_bit_mask = 1ULL << 13 | 1ULL << 14 | 1ULL << 19 | 1ULL << 20, .mode = GPIO_MODE_INPUT};
    gpio_config(&c);
}

// rising edges per second on a pin
static uint32_t edges(int pin, int ms) {
    pcnt_unit_handle_t u; pcnt_channel_handle_t ch;
    pcnt_unit_config_t uc = {.low_limit = -1, .high_limit = 30000, .flags.accum_count = 1};
    pcnt_chan_config_t cc = {.edge_gpio_num = pin, .level_gpio_num = -1};
    if (pcnt_new_unit(&uc, &u) != ESP_OK) return 0;
    pcnt_new_channel(u, &cc, &ch);
    pcnt_channel_set_edge_action(ch, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_HOLD);
    pcnt_unit_add_watch_point(u, 30000);
    pcnt_unit_enable(u); pcnt_unit_clear_count(u);
    int n = 0; int64_t t = esp_timer_get_time();
    pcnt_unit_start(u); vTaskDelay(pdMS_TO_TICKS(ms)); pcnt_unit_stop(u);
    t = esp_timer_get_time() - t;
    pcnt_unit_get_count(u, &n);
    pcnt_unit_disable(u); pcnt_unit_remove_watch_point(u, 30000); pcnt_del_channel(ch); pcnt_del_unit(u);
    inputs_only();
    return (uint32_t)((int64_t)n * 1000000 / t);
}

// The clock is the busiest wire: it rises once per period, the sound wire about half as often. Returns the clock in Hz.
static uint32_t find_clock(void) {
    static const int pair[4][2] = {{13, 14}, {14, 13}, {20, 19}, {19, 20}};
    uint32_t best = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t e = edges(pair[i][0], 100);
        if (e > best + best / 20) { best = e; PIN_CLK = pair[i][0]; PIN_DAT = pair[i][1]; }
    }
    return best;
}

static bool IRAM_ATTR on_lost(i2s_chan_handle_t h, i2s_event_data_t *e, void *a) { lost++; return false; }

static i2s_chan_handle_t open_mic(bool raw, uint32_t clk, uint32_t *rate) {
    i2s_chan_handle_t rx = NULL;
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);   // slave: the speaker makes the clock
    cc.dma_desc_num = 16; cc.dma_frame_num = 512;
    if (i2s_new_channel(&cc, NULL, &rx) != ESP_OK) return NULL;
    bool div128 = clk > 1600000;
    *rate = raw ? clk : clk / (div128 ? 128 : 64);
    i2s_pdm_rx_config_t c = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(48000),   // only sets this chip's own working clock, kept faster than the speaker's
        .slot_cfg = I2S_PDM_RX_SLOT_PCM_FMT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.clk = PIN_CLK, .dins = {PIN_DAT, -1, -1, -1}},
    };
    if (raw) { c.slot_cfg.data_fmt = I2S_PDM_DATA_FMT_RAW; c.clk_cfg.sample_rate_hz = 3072000; }
    else c.clk_cfg.dn_sample_mode = div128 ? I2S_PDM_DSR_16S : I2S_PDM_DSR_8S;
    i2s_event_callbacks_t cb = {.on_recv_q_ovf = on_lost};
    if (i2s_channel_init_pdm_rx_mode(rx, &c) != ESP_OK || i2s_channel_register_event_callback(rx, &cb, NULL) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) { i2s_del_channel(rx); return NULL; }
    return rx;
}
static void close_mic(i2s_chan_handle_t rx) { i2s_channel_disable(rx); i2s_del_channel(rx); inputs_only(); }

// Turns the one-bit stream into 16 kHz sound. Done here because the chip's own converter gives only noise when the speaker makes the clock.
static float T1[32][256];
typedef struct { uint8_t h[64]; int hp; float s[256]; int sp, phase; float dc; } chan_t;
static void tables(void) {
    if (T1[0][255] != 0) return;
    for (int k = 0; k < 32; k++) for (int v = 0; v < 256; v++) { float a = 0; for (int j = 0; j < 8; j++) a += (v >> (7 - j) & 1 ? 1.f : -1.f) * H1[k * 8 + j]; T1[k][v] = a; }
}
// 32 new bits in; returns true and a sample on every fourth call
static bool feed(chan_t *c, const uint8_t *b4, float *y) {
    for (int i = 0; i < 4; i++) { c->h[c->hp] = c->h[c->hp + 32] = b4[i]; c->hp = (c->hp + 1) & 31; }
    const uint8_t *h = c->h + c->hp; float a = 0;
    for (int k = 0; k < 32; k++) a += T1[k][h[k]];
    c->s[c->sp] = c->s[c->sp + 128] = a; c->sp = (c->sp + 1) & 127;
    if (++c->phase < 4) return false;
    c->phase = 0; const float *s = c->s + c->sp; a = 0;
    for (int k = 0; k < 128; k++) a += s[k] * H2[k];
    c->dc += (a - c->dc) * 0.002f; *y = a - c->dc;       // removes the constant part (below about 5 Hz)
    return true;
}
#define GAIN 8.f                                          // speech is quiet compared with the loudest sound the microphone can take

// Pieces: 'G','H',0xA5,0x5A, 4-byte number, then 128 samples of both microphones. Runs until stop() or the wanted number of pieces.
// Result: 0 fine, 1 no clock (the speaker has no power), 2 input did not start, 3 the sound stopped
static uint32_t took_ms;
static int listen_mic(uint32_t sec, void (*begin)(uint32_t clk, uint32_t pieces), bool (*put)(const void *, size_t), bool (*stop)(void)) {
    static uint8_t buf[4096]; static chan_t ch[2]; static struct { uint8_t m[4]; uint32_t n; int16_t v[256]; } f = {.m = {'G', 'H', 0xA5, 0x5A}};
    uint32_t clk = find_clock(), rate; size_t got;
    if (clk < 500000) return 1;
    tables(); memset(ch, 0, sizeof ch);
    i2s_chan_handle_t rx = open_mic(true, clk, &rate);
    if (!rx) return 2;
    uint32_t pieces = sec ? clk / 128 * sec / 128 : 0xF0000000u, warm = 40;
    int64_t t = 0;
    for (uint32_t n = 0; n < pieces + warm; n++) {
        if (i2s_channel_read(rx, buf, sizeof buf, &got, 1000) != ESP_OK || got != sizeof buf) { close_mic(rx); return 3; }
        int o[2] = {0, 0};
        for (int i = 0; i < 4096; i += 8) for (int c = 0; c < 2; c++) {
            const uint8_t *p = buf + i + c * 2; uint8_t b4[4] = {p[1], p[0], p[5], p[4]}; float y;
            if (feed(&ch[c], b4, &y)) { y *= 32767.f * GAIN; f.v[2 * o[c]++ + c] = y > 32767.f ? 32767 : y < -32768.f ? -32768 : (int16_t)y; }
        }
        if (n < warm) { if (n == warm - 1) { lost = 0; t = esp_timer_get_time(); if (begin) begin(clk, pieces); } continue; }
        f.n = n - warm; put(&f, sizeof f);
        if (stop()) break;
    }
    took_ms = (esp_timer_get_time() - t) / 1000;
    close_mic(rx); return 0;
}
static void u_begin(uint32_t clk, uint32_t pieces) { SAY("DATA rate=%lu ch=2 bits=16 pieces=%lu clk=%lu\n", (unsigned long)(clk / 128), (unsigned long)pieces, (unsigned long)clk); }
static bool u_put(const void *p, size_t n) { out(p, n); return true; }
static bool u_stop(void) { char c; return uart_read_bytes(UART_NUM_0, &c, 1, 0) == 1; }
static void record(int sec) {                             // over the cable; a byte from the computer ends it early
    int r = listen_mic(sec, u_begin, u_put, u_stop);
    if (r) SAY("ERR %s\n", r == 1 ? "no clock: the speaker has no power or the brown wire is off" : r == 2 ? "microphone input did not start" : "no sound data");
    else SAY("END ms=%lu lost=%lu\n", (unsigned long)took_ms, (unsigned long)lost);
}

// Nothing goes out over Wi-Fi until this board itself has heard "Hey Claude" (wake.cc). Then the last 1.7 seconds go out, so the Mac can check the call
// (the small model also takes "cloud" or "closed" for it) and turn the light green,
// and everything up to 0.8 s of quiet. While a talk is going on (light green) any speech goes out, without "Hey Claude".
// Loudness: a look every 32 ms; three loud looks in a row (10 dB above the quiet room) are speech. Only the microphone with less hiss is used.
// Items sent: 'G','H',0xA5,type, 4-byte number.  0x5B: 256 samples follow (16 ms)   0x5C: the speech is over   0x5D: still here (every 5 s)
#define PRE 110                                           // pieces of 16 ms kept from before: 1.8 s
#define PRE_TALK 32                                       // in a talk half a second is enough
#define LOUD 10.f
#define ENDS 26                                           // quiet looks that end the speech
static struct {
    struct { uint8_t m[4]; uint32_t n; int16_t v[256]; } ring[PRE];     // the only store of sound; a slow Wi-Fi may fall behind by up to 1.8 s
    float hiss[2], room, sum; int use, half, run, quiet, looks; uint32_t in, out, end, from, n, calls; bool talking, closing, first; int64_t told;
} G;                                                      // in, out, end, from count pieces: written so far, next to send, last to send, oldest that may be sent
static void item(uint8_t type, uint32_t n) { struct { uint8_t m[4]; uint32_t n; } h = {{'G', 'H', 0xA5, type}, n}; net_put(&h, sizeof h); G.told = esp_timer_get_time(); }
static void send_some(void) {                             // up to 5 pieces every 16 ms, so the 1.7 s from before are gone in half a second
    for (int k = 0; k < 5 && G.out != G.end && net_room(sizeof G.ring[0]); k++) {
        if (G.in - G.out > PRE) { uint32_t skip = G.in - G.out - PRE; if (skip > G.end - G.out) skip = G.end - G.out; G.out += skip; G.n += skip; continue; }     // too late: overwritten; the gap in the numbers shows it
        int i = G.out++ % PRE; memcpy(G.ring[i].m, "GH\xA5\x5B", 4); G.ring[i].n = G.n++; net_put(&G.ring[i], sizeof G.ring[i]); G.told = esp_timer_get_time();
    }
    if (G.closing && G.out == G.end && net_room(64)) { G.closing = false; item(0x5C, G.n); }
}
static StreamBufferHandle_t fake;                         // for tests: sound from the computer that takes the place of the microphones
static float db(float sum, int n) { return 10 * log10f(sum / n + 1e-3f); }
static bool gate(const void *p, size_t len) {             // gets 8 ms of both microphones
    int16_t *s = (int16_t *)((uint8_t *)p + 8); float e[2] = {0, 0};
    if (fake && xStreamBufferBytesAvailable(fake) >= 256) { int16_t y[128]; xStreamBufferReceive(fake, y, sizeof y, 0); for (int i = 0; i < 128; i++) s[2 * i] = s[2 * i + 1] = y[i]; }     // a test
    for (int i = 0; i < 128; i++) for (int k = 0; k < 2; k++) e[k] += (float)s[2 * i + k] * s[2 * i + k];
    for (int k = 0; k < 2; k++) { float d = db(e[k], 128); if (d < 0) d = 99; G.hiss[k] = G.first ? G.hiss[k] + (d - G.hiss[k]) * (d < G.hiss[k] ? 0.09f : 0.0008f) : d; }     // below 0: a silent wire, not a microphone
    if (!G.talking && !G.closing && G.hiss[1 - G.use] < G.hiss[G.use] - 4) G.use = 1 - G.use;
    int16_t *v = G.ring[G.in % PRE].v + G.half * 128;
    for (int i = 0; i < 128; i++) v[i] = s[2 * i + G.use];
    if (!light_busy()) wake_hear(v, 128);
    G.sum += e[G.use]; G.half ^= 1; if (G.half) return true;
    G.in++; int sure; bool talk = light_state() != 'O'; uint32_t calls = wake_count(&sure);
    if (light_busy()) { G.talking = G.closing = false; G.run = G.quiet = G.looks = 0; G.sum = 0; G.from = G.out = G.end = G.in; G.calls = calls; wake_forget(); }
    else {
        if (G.talking) G.end = G.in;
        send_some();
        if (++G.looks == 2) {
            float d = db(G.sum, 512); G.looks = 0; G.sum = 0;
            G.room = G.first ? G.room + (d - G.room) * (d < G.room ? 0.2f : 0.002f) : d; G.first = true;
            bool loud = d > G.room + LOUD;
            if (G.talking) { if ((G.quiet = loud ? 0 : G.quiet + 1) >= ENDS) { G.talking = false; G.closing = true; G.run = 0; G.from = G.in; G.calls = calls; } }
            else {
                G.run = loud ? G.run + 1 : 0; bool called = calls != G.calls && !talk; G.calls = calls;
                if (!G.closing && (called || (talk && G.run >= 3))) {
                    uint32_t back = G.in - G.from, most = called ? PRE - 2 : PRE_TALK; if (back > most) back = most;
                    G.talking = true; G.quiet = 0; G.end = G.in; G.out = G.in - back;
                    if (called) { char t[24]; snprintf(t, sizeof t, "WAKE %.2f\n", sure / 255.f); net_put(t, strlen(t)); }
                }
            }
        }
    }
    if (!G.talking && !G.closing && esp_timer_get_time() - G.told > 5000000) {
        int near = wake_near(); if (near > 12 && near <= WAKE_CUT && !talk) { char t[24]; snprintf(t, sizeof t, "NEAR %.2f\n", near / 255.f); net_put(t, strlen(t)); }     // almost a call: helps to set the limit
        item(0x5D, (uint32_t)G.use << 16 | (uint16_t)(G.room * 100));
    }
    return true;
}
static void n_begin(uint32_t clk, uint32_t pieces) { memset(&G, 0, sizeof G); G.told = esp_timer_get_time(); G.calls = wake_count(NULL); wake_forget(); }

// Over Wi-Fi: as soon as a Wi-Fi is saved, speech goes to the Mac. The cable commands may borrow the microphone.
static SemaphoreHandle_t mic; static volatile bool cable;
static bool n_stop(void) { return cable || !net_linked(); }
static void live(void *a) {
    net_start();
    for (;;) {
        char s[120]; snprintf(s, sizeof s, "GHMIC 12 reset=%d\n", (int)esp_reset_reason());
        if (cable || !net_open(s)) { vTaskDelay(pdMS_TO_TICKS(500)); continue; }
        while (net_linked() && !cable) {
            xSemaphoreTake(mic, portMAX_DELAY); int r = listen_mic(0, n_begin, gate, n_stop); xSemaphoreGive(mic);
            if (r) { net_say(r == 1 ? "NOCLOCK\n" : "NOSOUND\n"); vTaskDelay(pdMS_TO_TICKS(2000)); }
        }
        net_close(); vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// For tests: the computer sends 16 kHz sound in bits of 512 bytes, the board answers each with one byte: how sure it is that this was "Hey Claude"
static void wake_test(int bits, bool plain) {
    static int16_t x[256]; wake_fresh(); wake_plain = plain; SAY("GO %d\n", bits);
    for (int i = 0; i < bits; i++) {
        if (uart_read_bytes(UART_NUM_0, x, sizeof x, pdMS_TO_TICKS(2000)) != sizeof x) { SAY("\nERR sound stopped\n"); break; }
        int b = wake_step(x, 256); uint8_t a = b < 0 ? 0 : b; out(&a, 1);
    }
    SAY("\nEND\n"); wake_plain = false; wake_fresh();
}

// For tests of the whole way without making a noise: sound from the computer (bits of 512 bytes) instead of the microphones
static void play(int bits) {
    static int16_t x[256]; if (!fake) fake = xStreamBufferCreate(4096, 1);
    if (!fake) { SAY("ERR memory\n"); return; }
    SAY("GO %d\n", bits);
    for (int i = 0; i < bits; i++) {
        if (uart_read_bytes(UART_NUM_0, x, sizeof x, pdMS_TO_TICKS(2000)) != sizeof x) break;
        xStreamBufferSend(fake, x, sizeof x, pdMS_TO_TICKS(2000)); out("\1", 1);
    }
    SAY("\nEND\n");
}

// the untouched one-bit stream, for checking on the computer when "rec" sounds wrong
static void raw(void) {
    const size_t N = 131072; size_t have = 0, got; uint32_t clk = find_clock(), rate;
    uint8_t *b = malloc(N); if (!b) { SAY("ERR memory\n"); return; }
    i2s_chan_handle_t rx = clk < 500000 ? NULL : open_mic(true, clk, &rate);
    if (!rx) { free(b); SAY("ERR no clock or input did not start (%lu Hz)\n", (unsigned long)clk); return; }
    for (int i = 0; i < 4; i++) i2s_channel_read(rx, b, 8192, &got, 1000);
    lost = 0;
    while (have < N && i2s_channel_read(rx, b + have, 8192, &got, 1000) == ESP_OK) have += got;
    close_mic(rx);
    SAY("RAW bytes=%u clk=%lu\n", (unsigned)have, (unsigned long)clk); out(b, have); SAY("END ms=0 lost=%lu\n", (unsigned long)lost);
    free(b);
}

static void run(char *s) {
    if (!strcmp(s, "id")) { SAY("GHMIC 12\n"); return; }
    if (!strcmp(s, "net")) { char t[200]; if (net_has_wifi()) net_status(t, sizeof t); else strcpy(t, "NET no Wi-Fi saved\n"); SAY("%s", t); return; }
    if (!strncmp(s, "wifi ", 5)) { bool ok = net_save(s + 5); memset(s, 0, 160); SAY(ok ? "WIFI saved, restarting\n" : "ERR Wi-Fi not saved\n"); if (ok) { vTaskDelay(pdMS_TO_TICKS(200)); esp_restart(); } return; }
    if (!strcmp(s, "wake")) { char t[200]; wake_info(t, sizeof t); SAY("%s", t); return; }
    if (!strncmp(s, "play ", 5)) { play(atoi(s + 5)); return; }
    if (!strncmp(s, "light ", 6)) { light_set(s[6]); SAY("LIGHT %c\n", s[6]); return; }
    if (!strcmp(s, "forget")) { net_forget(); SAY("WIFI forgotten, restarting\n"); vTaskDelay(pdMS_TO_TICKS(200)); esp_restart(); }
    cable = true; xSemaphoreTake(mic, portMAX_DELAY);
    if (!strncmp(s, "wake ", 5)) wake_test(atoi(s + 5), strstr(s, "plain"));
    else if (!strcmp(s, "clk")) { uint32_t c = find_clock(); SAY("CLK clock=%lu data=%lu clock_pin=%d\n", (unsigned long)c, (unsigned long)edges(PIN_DAT, 200), PIN_CLK); }
    else if (!strncmp(s, "rec ", 4)) { int n = atoi(s + 4); record(n < 1 ? 1 : n > 86400 ? 86400 : n); }
    else if (!strcmp(s, "raw")) raw();
    else if (*s) SAY("ERR unknown command\n");
    xSemaphoreGive(mic); cable = false;
}

void app_main(void) {
    inputs_only();
    uart_config_t uc = {.baud_rate = BAUD, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1, .source_clk = UART_SCLK_DEFAULT};
    uart_driver_install(UART_NUM_0, 4096, 8192, 0, NULL, 0);
    uart_param_config(UART_NUM_0, &uc);
    uart_set_pin(UART_NUM_0, 43, 44, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);   // the socket marked COM; must be set by hand because the console is off
    if (nvs_flash_init() != ESP_OK) { nvs_flash_erase(); nvs_flash_init(); }   // keeps the Wi-Fi name and password
    SAY("\nREADY\n");
    mic = xSemaphoreCreateMutex(); bool wifi = net_has_wifi();
    light_start(wifi); wake_start();
    if (wifi) xTaskCreatePinnedToCore(live, "live", 8192, NULL, 6, NULL, 1);
    static char line[160]; int n = 0;
    for (;;) {
        char c;
        if (uart_read_bytes(UART_NUM_0, &c, 1, 10) != 1) continue;
        if (c == '\n' || c == '\r') { line[n] = 0; n = 0; run(line); }
        else if (n < 159) line[n++] = c;
    }
}
