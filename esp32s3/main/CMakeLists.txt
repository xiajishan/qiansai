idf_component_register(SRCS "mq2.c" "dht11.c" "onenet_mqtt.c" "elevator_ctrl.c" "espnow_sender.c" "pca9685.c" "i2c_bus.c" "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_driver_uart esp_driver_i2c esp_driver_gpio esp_adc esp_driver_rmt
                             nvs_flash esp_wifi esp_netif esp-now esp_event
                             mqtt json)
