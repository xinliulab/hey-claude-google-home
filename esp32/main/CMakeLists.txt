idf_component_register(SRCS "main.c" "net.c" "light.c" "wake.cc"
                       INCLUDE_DIRS "."
                       EMBED_FILES "../model/hey_claude.tflite"
                       PRIV_REQUIRES esp_driver_i2s esp_driver_rmt esp_driver_pcnt esp_driver_uart esp_driver_gpio esp_timer esp_wifi esp_netif esp_event nvs_flash lwip
                       )
