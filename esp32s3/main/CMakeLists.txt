idf_component_register(SRCS "audio_player.c" "sdcard.c" "feishu_alert.c" "mq2.c" "dht11.c" "onenet_mqtt.c" "elevator_ctrl.c" "espnow_sender.c" "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_driver_uart esp_driver_gpio esp_adc esp_driver_rmt
                             esp_driver_spi esp_driver_i2s fatfs
                             nvs_flash esp_wifi esp_netif esp-now esp_event
                             esp_http_client mqtt json)
