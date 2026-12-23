#pragma once

#include "driver/gpio.h"

/* ESP32-S3-WROOM-1 IO numbers, from the V1.1 schematic netlist. */
#define BOX_PIN_BOOT_N       GPIO_NUM_0
#define BOX_PIN_BAT_SENSE    GPIO_NUM_1
#define BOX_PIN_VBUS_VALID   GPIO_NUM_2
#define BOX_PIN_LED_DATA     GPIO_NUM_4
#define BOX_PIN_LED_BOOST_EN GPIO_NUM_5
#define BOX_PIN_USER_KEY_N   GPIO_NUM_6
#define BOX_PIN_CHRG_N       GPIO_NUM_7
#define BOX_PIN_TP_SDA       GPIO_NUM_8
#define BOX_PIN_LCD_DC       GPIO_NUM_9
#define BOX_PIN_LCD_CS       GPIO_NUM_10
#define BOX_PIN_LCD_MOSI     GPIO_NUM_11
#define BOX_PIN_LCD_SCLK     GPIO_NUM_12
#define BOX_PIN_BQ_EN1       GPIO_NUM_13
#define BOX_PIN_LCD_BL_PWM   GPIO_NUM_14
#define BOX_PIN_LCD_PWR_EN   GPIO_NUM_15
#define BOX_PIN_TP_RST       GPIO_NUM_16
#define BOX_PIN_TP_INT       GPIO_NUM_17
#define BOX_PIN_TP_SCL       GPIO_NUM_18
#define BOX_PIN_LED_SW_EN    GPIO_NUM_21
