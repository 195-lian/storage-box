idf_component_register(
    SRCS
        "src/box_bsp.c"
        "src/box_display.c"
        "src/box_led.c"
        "src/box_input.c"
        "src/box_power.c"
    INCLUDE_DIRS "include"
    REQUIRES
        esp_adc
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_spi
        esp_lcd
        button
        led_strip
)
