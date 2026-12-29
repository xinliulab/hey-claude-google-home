// "Hey Claude" on the board itself. Every 10 ms the last 30 ms of sound become 40 numbers (how loud 40 bands from 125 to 7500 Hz are);
// the model turns them into one number: how sure it is. Three answers in a row, on average above WAKE_CUT, count as a call.
// The settings of the 40 numbers must be the ones the model was trained with (microWakeWord).
#include "wake.h"
#include <string.h>
#include <stdio.h>
#include <new>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/stream_buffer.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "frontend.h"
#include "frontend_util.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
extern const uint8_t model_start[] asm("_binary_hey_claude_tflite_start");
static const int BANDS = 40, IN_A_ROW = 3, REST = 100;     // REST: about a second of "no" before the next call counts
static const size_t ARENA = 30000, VARS = 1024;
static FrontendConfig cfg; static FrontendState fe; static tflite::MicroInterpreter *net; static tflite::MicroResourceVariables *vars;
static StreamBufferHandle_t in; static uint8_t last[IN_A_ROW]; static int at, wait, col; static volatile uint32_t calls; static volatile int sure, top; static volatile bool forget;
static uint32_t runs, spent, worst; static const char *why = "not started";

bool wake_plain;
static bool load(void) {
    static tflite::MicroMutableOpResolver<20> op;
    op.AddCallOnce(); op.AddVarHandle(); op.AddReshape(); op.AddReadVariable(); op.AddStridedSlice(); op.AddConcatenation(); op.AddAssignVariable(); op.AddConv2D(); op.AddMul(); op.AddAdd();
    op.AddMean(); op.AddFullyConnected(); op.AddLogistic(); op.AddQuantize(); op.AddDepthwiseConv2D(); op.AddAveragePool2D(); op.AddMaxPool2D(); op.AddPad(); op.AddPack(); op.AddSplitV();
    uint8_t *a = (uint8_t *)heap_caps_aligned_alloc(16, ARENA, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), *b = (uint8_t *)heap_caps_aligned_alloc(16, VARS, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!a || !b) { why = "memory"; return false; }
    const tflite::Model *m = tflite::GetModel(model_start);
    if (m->version() != TFLITE_SCHEMA_VERSION) { why = "model version"; return false; }
    vars = tflite::MicroResourceVariables::Create(tflite::MicroAllocator::Create(b, VARS), 20);
    net = new (std::nothrow) tflite::MicroInterpreter(m, op, a, ARENA, vars);
    if (!net || net->AllocateTensors() != kTfLiteOk) { why = "model does not fit"; return false; }
    const TfLiteTensor *i = net->input(0), *o = net->output(0);
    if (i->dims->size != 3 || i->dims->data[2] != BANDS || i->type != kTfLiteInt8 || o->type != kTfLiteUInt8) { why = "model shape"; return false; }
    cfg.window.size_ms = 30; cfg.window.step_size_ms = 10; cfg.filterbank.num_channels = BANDS; cfg.filterbank.lower_band_limit = 125.0f; cfg.filterbank.upper_band_limit = 7500.0f;
    cfg.noise_reduction.smoothing_bits = 10; cfg.noise_reduction.even_smoothing = 0.025f; cfg.noise_reduction.odd_smoothing = 0.06f; cfg.noise_reduction.min_signal_remaining = 0.05f;
    cfg.pcan_gain_control.enable_pcan = 1; cfg.pcan_gain_control.strength = 0.95f; cfg.pcan_gain_control.offset = 80.0f; cfg.pcan_gain_control.gain_bits = 21; cfg.log_scale.enable_log = 1; cfg.log_scale.scale_shift = 6;
    if (!FrontendPopulateState(&cfg, &fe, 16000)) { why = "sound part"; return false; }
    why = "ok"; return true;
}
static void clear(void) { memset(last, 0, sizeof last); at = col = 0; wait = REST; }
int wake_step(const int16_t *x, size_t n) {
    int best = -1;
    while (n) {
        size_t used = 0; FrontendOutput f = FrontendProcessSamples(&fe, x, n, &used); x += used; n -= used;
        if (!f.size) continue;
        TfLiteTensor *i = net->input(0); int8_t *p = i->data.int8 + BANDS * col;
        for (int k = 0; k < BANDS; k++) { int v = (f.values[k] * 256 + 333) / 666 - 128; p[k] = v > 127 ? 127 : v; }
        if (++col >= i->dims->data[1]) {
            col = 0; int64_t t = esp_timer_get_time(); if (net->Invoke() != kTfLiteOk) { why = "run failed"; return -1; }
            uint32_t d = esp_timer_get_time() - t; runs++; spent += d; if (d > worst) worst = d;
            last[at] = net->output(0)->data.uint8[0]; at = (at + 1) % IN_A_ROW;
        }
        if (wake_plain) { int v = last[(at + IN_A_ROW - 1) % IN_A_ROW]; if (v > best) best = v; continue; }
        int sum = 0; for (int k = 0; k < IN_A_ROW; k++) sum += last[k];
        if (last[(at + IN_A_ROW - 1) % IN_A_ROW] < WAKE_CUT && wait > 0) wait--;
        int a = wait ? 0 : sum / IN_A_ROW; if (a > best) best = a; if (a > top) top = a;
        if (!wait && sum > WAKE_CUT * IN_A_ROW) { sure = a; calls = calls + 1; clear(); col = 0; }
    }
    return best;
}
void wake_fresh(void) { FrontendReset(&fe); net->Reset(); if (vars) vars->ResetAll(); clear(); }
static void task(void *a) {
    int16_t b[160];
    for (;;) {
        size_t n = xStreamBufferReceive(in, b, sizeof b, portMAX_DELAY);
        if (forget) { forget = false; clear(); }
        wake_step(b, n / 2);
    }
}
bool wake_start(void) {
    if (!load()) return false;
    clear(); in = xStreamBufferCreate(6400, 320); if (!in) { why = "memory"; return false; }     // 0.2 s of store
    return xTaskCreatePinnedToCore(task, "wake", 8192, NULL, 4, NULL, 1) == pdPASS;
}
void wake_hear(const int16_t *x, size_t n) { if (in) xStreamBufferSend(in, x, n * 2, 0); }
uint32_t wake_count(int *best) { if (best) *best = sure; return calls; }
int wake_near(void) { int t = top; top = 0; return t; }
void wake_forget(void) { forget = true; top = 0; }
void wake_info(char *s, size_t n) {
    snprintf(s, n, "WAKE %s arena=%u of %u step=%d runs=%lu average=%luus worst=%luus calls=%lu free=%u\n", why, net ? (unsigned)net->arena_used_bytes() : 0, (unsigned)ARENA, net && !strcmp(why, "ok") ? (int)net->input(0)->dims->data[1] : 0,
        (unsigned long)runs, (unsigned long)(runs ? spent / runs : 0), (unsigned long)worst, (unsigned long)calls, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    runs = spent = worst = 0;
}
