#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
// The small model that knows "Hey Claude" (model/hey_claude.tflite). It runs on this board; no sound leaves the board for it.
#define WAKE_CUT 54                                    // 0.21 of 255, the value that came with the model
bool wake_start(void);                                 // loads the model and starts its task
void wake_hear(const int16_t *x, size_t n);            // 16 kHz sound; never waits
uint32_t wake_count(int *best);                        // how many times it was called so far, and how sure it was (0..255) the last time
int  wake_near(void);                                  // highest certainty since the last question, for finding out why a call was missed
void wake_forget(void);                                // what was heard so far belongs to the past
extern bool wake_plain;                                // for tests: give the plain answers of the model, without counting calls
int  wake_step(const int16_t *x, size_t n);            // for tests: runs at once; returns the highest certainty in this bit of sound, -1 none yet
void wake_fresh(void);                                 // for tests: like after switching on
void wake_info(char *s, size_t n);
#ifdef __cplusplus
}
#endif
