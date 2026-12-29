// The small colour light on the board (GPIO48, on newer boards GPIO38; both are driven).
// It is far too bright, so it runs at a few steps of 255. That is too coarse for a smooth breath, so the level is set 1000 times a second
// and jumps between two neighbour steps so fast that the eye sees the level in between.
#include <math.h>
#include "driver/rmt_tx.h"
#include "esp_timer.h"
#include "light.h"
#include "net.h"
#define BLUE 5                   // of 255
#define GREEN 1.5f               // the top of the breath looks about as bright as the blue: green light looks 3 to 4 times brighter than blue
#define DARK 0.12f               // the bottom of the breath
static rmt_channel_handle_t ch[2]; static rmt_encoder_handle_t enc[2]; static volatile char state = 'O'; static volatile int64_t since, begin; static bool wifi_on;
static void show(int r, int g, int b) {
    static uint8_t p[3]; static int last = -1; int now = r << 16 | g << 8 | b; if (now == last) return;
    last = now; p[0] = g; p[1] = r; p[2] = b; rmt_transmit_config_t c = {.flags.queue_nonblocking = 1};
    for (int i = 0; i < 2; i++) if (ch[i]) rmt_transmit(ch[i], enc[i], p, 3, &c);
}
void light_set(char s) { since = esp_timer_get_time(); if (state == 'O' && s != 'O') begin = since; state = s; }
char light_state(void) { return state; }
bool light_busy(void) { char s = state; return s == 'T' || s == 'S'; }
static void tick(void *a) {
    static float level, rest; static int n; int64_t now = esp_timer_get_time();
    if (state != 'O' && now - since > 90000000) state = 'O';        // the Mac forgot to end the talk
    if (!wifi_on || !net_linked()) { show(0, 0, 0); return; }
    if (state == 'O') { show(0, 0, BLUE); return; }
    if (n++ % 10 == 0) { float w = (1 + cosf((now - begin) / 1e6f * 6.2832f / 2.6f)) / 2; level = DARK + w * w * (GREEN - DARK); }     // one breath in 2.6 s, bright first
    rest += level; int g = (int)rest; rest -= g; show(0, g, 0);
}
void light_start(bool wifi) {
    wifi_on = wifi; const int pin[2] = {48, 38}; esp_timer_handle_t t;
    for (int i = 0; i < 2; i++) {
        rmt_tx_channel_config_t c = {.gpio_num = pin[i], .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 2};
        rmt_bytes_encoder_config_t e = {.bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9}, .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3}, .flags.msb_first = 1};
        if (rmt_new_tx_channel(&c, &ch[i]) != ESP_OK || rmt_new_bytes_encoder(&e, &enc[i]) != ESP_OK || rmt_enable(ch[i]) != ESP_OK) ch[i] = NULL;
    }
    const esp_timer_create_args_t k = {.callback = tick, .name = "light", .skip_unhandled_events = true};
    if (esp_timer_create(&k, &t) == ESP_OK) esp_timer_start_periodic(t, 1000);
}
