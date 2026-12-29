#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
bool net_has_wifi(void);                       // a Wi-Fi name and password are saved on this board
bool net_save(char *name_tab_password);        // "name<TAB>password"
void net_forget(void);
void net_start(void);                          // joins the Wi-Fi and stays joined
bool net_open(const char *hello);              // connects to the Mac
void net_close(void);
bool net_linked(void);
bool net_put(const void *p, size_t n);         // never waits; false when a piece had to be dropped
bool net_room(size_t n);
bool net_say(const char *line);
int  net_status(char *s, size_t n);
