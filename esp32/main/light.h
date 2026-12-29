#pragma once
#include <stdbool.h>
// off = no Mac, blue = connected to the Mac, green and breathing = in a talk, from "Hey Claude" to the end of it
void light_start(bool wifi);
char light_state(void);
bool light_busy(void);           // Claude is thinking or the speaker is talking: nothing to listen to
void light_set(char state);      // W heard "Hey Claude", T thinking, S speaking, F a follow-up is welcome: all are a talk; O no talk
