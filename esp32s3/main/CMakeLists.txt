idf_component_register(SRCS "elevator_ctrl.c" "espnow_sender.c" "pca9685.c" "i2c_bus.c" "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_driver_uart esp_driver_i2c esp_driver_gpio
                             nvs_flash esp_wifi esp_netif esp-now esp_event)
