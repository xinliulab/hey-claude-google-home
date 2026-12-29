// The way out over the home Wi-Fi: one TCP connection to the Mac (see config.h), with about one second of store for bad moments.
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "nvs.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "net.h"
#include "light.h"
#include "config.h"
static volatile bool have_ip, linked; static int sock = -1; static StreamBufferHandle_t store; static SemaphoreHandle_t busy;
static uint32_t dropped, joins, reason; static esp_ip4_addr_t ip; static volatile uint32_t sent;

static bool get(char *ssid, char *pass) {
    nvs_handle_t h; size_t a = 33, b = 65; if (nvs_open("wifi", NVS_READONLY, &h) != ESP_OK) return false;
    bool ok = nvs_get_str(h, "ssid", ssid, &a) == ESP_OK && nvs_get_str(h, "pass", pass, &b) == ESP_OK; nvs_close(h); return ok && ssid[0];
}
bool net_has_wifi(void) { char s[33], p[65]; bool ok = get(s, p); memset(p, 0, sizeof p); return ok; }
bool net_save(char *s) {
    char *t = strchr(s, '\t'); if (!t || t == s || t - s > 32 || strlen(t + 1) > 64) return false;
    *t++ = 0; nvs_handle_t h; if (nvs_open("wifi", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_str(h, "ssid", s) == ESP_OK && nvs_set_str(h, "pass", t) == ESP_OK && nvs_commit(h) == ESP_OK; nvs_close(h); return ok;
}
void net_forget(void) { nvs_handle_t h; if (nvs_open("wifi", NVS_READWRITE, &h) == ESP_OK) { nvs_erase_all(h); nvs_commit(h); nvs_close(h); } }

static void event(void *a, esp_event_base_t base, int32_t id, void *d) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) esp_wifi_connect();
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) { have_ip = false; linked = false; reason = ((wifi_event_sta_disconnected_t *)d)->reason; vTaskDelay(pdMS_TO_TICKS(500)); esp_wifi_connect(); }
    else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) { ip = ((ip_event_got_ip_t *)d)->ip_info.ip; joins++; have_ip = true; }
}
static bool all(const char *p, size_t n) { while (n) { int k = send(sock, p, n, 0); if (k <= 0) return false; p += k; n -= k; sent += k; } return true; }
static void sender(void *a) {
    static char b[2048];
    for (;;) {
        if (!linked) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
        xSemaphoreTake(busy, portMAX_DELAY);
        size_t n = linked ? xStreamBufferReceive(store, b, sizeof b, pdMS_TO_TICKS(50)) : 0;
        if (n && !all(b, n)) linked = false;
        char o; if (linked && recv(sock, &o, 1, MSG_DONTWAIT) == 1) light_set(o);            // the Mac tells what the light shows
        xSemaphoreGive(busy); taskYIELD();
    }
}
static int started = -1;                                  // 0: the radio is up; otherwise the chip's error number (257: not enough memory)
void net_start(void) {
    store = xStreamBufferCreate(16 * 1024, 520); busy = xSemaphoreCreateMutex();
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT(); wifi_config_t c = {0}; char s[33] = {0}, p[65] = {0};
    esp_netif_init(); esp_event_loop_create_default(); esp_netif_create_default_wifi_sta(); started = esp_wifi_init(&ic); esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event, NULL); esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event, NULL);
    get(s, p); memcpy(c.sta.ssid, s, strnlen(s, 32)); memcpy(c.sta.password, p, strnlen(p, 64)); memset(p, 0, sizeof p);
    c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN; c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_mode(WIFI_MODE_STA); esp_wifi_set_config(WIFI_IF_STA, &c); memset(&c, 0, sizeof c); esp_wifi_start();
    xTaskCreatePinnedToCore(sender, "sender", 4096, NULL, 5, NULL, 0);
}
bool net_open(const char *hello) {
    if (!have_ip) return false;
    struct addrinfo h = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *r = NULL;
    if (getaddrinfo(MAC_HOST, MAC_PORT, &h, &r) || !r) return false;
    sock = socket(AF_INET, SOCK_STREAM, 0); struct timeval tv = {.tv_sec = 4}; int one = 1;
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    bool ok = connect(sock, r->ai_addr, r->ai_addrlen) == 0; freeaddrinfo(r);
    if (ok) ok = all(hello, strlen(hello));
    if (!ok) { close(sock); sock = -1; return false; }
    xStreamBufferReset(store); light_set('O'); linked = true; return true;
}
void net_close(void) {
    linked = false; if (sock < 0) return;
    shutdown(sock, SHUT_RDWR); xSemaphoreTake(busy, portMAX_DELAY); close(sock); sock = -1; xSemaphoreGive(busy);
}
bool net_linked(void) { return linked; }
bool net_put(const void *p, size_t n) {
    if (xStreamBufferSpacesAvailable(store) < n) { dropped++; return false; }
    return xStreamBufferSend(store, p, n, 0) == n;
}
bool net_room(size_t n) { return xStreamBufferSpacesAvailable(store) >= n; }
bool net_say(const char *line) { return net_put(line, strlen(line)); }
int net_status(char *s, size_t n) {
    wifi_ap_record_t a = {0}; int rssi = have_ip && esp_wifi_sta_get_ap_info(&a) == ESP_OK ? a.rssi : 0;
    return snprintf(s, n, "NET radio=%d joined=%d ip=" IPSTR " signal=%d channel=%d joins=%lu last_refusal=%lu mac=%d sent=%lu dropped=%lu\n", started, have_ip, IP2STR(&ip), rssi, a.primary, (unsigned long)joins, (unsigned long)reason, linked, (unsigned long)sent, (unsigned long)dropped);
}
