#ifndef THERMOSTAT_CONFIG_H
#define THERMOSTAT_CONFIG_H

#include <Arduino.h>

// ========== Внешняя периферия ==========
#define RELAY_PIN           5       // Реле нагрева (GPIO5)
#define RELAY_ACTIVE_LOW    false    // Реле срабатывает от LOW(true) HIGH(false)
#define RELAY_ON            (RELAY_ACTIVE_LOW ? LOW : HIGH)
#define RELAY_OFF           (RELAY_ACTIVE_LOW ? HIGH : LOW)

#define BUZZER_PIN          0       // Зуммер (GPIO0)
#define BOOT_BUTTON_PIN     9       // Кнопка BOOT (GPIO9)
#define RGB_LED_PIN         8       // Встроенный RGB светодиод (GPIO8)

// ========== I2C для датчика SHTC3 ==========
#define I2C_SDA_PIN         1       // SDA для SHTC3 (GPIO1)
#define I2C_SCL_PIN         2       // SCL для SHTC3 (GPIO2)

// ========== Дисплей ST7789 (172x320, горизонтальный 320x172) ==========
#define TFT_MOSI_PIN        6
#define TFT_SCLK_PIN        7
#define TFT_CS_PIN          14
#define TFT_DC_PIN          15
#define TFT_RST_PIN         21
#define TFT_BL_PIN          22
#define TFT_BL_BRIGHTNESS   120     // ~47% (строго <= 128 для защиты матрицы!)
#define TFT_ROTATION        3       // 1 или 3 — горизонтальная ориентация (320x172)

// ========== Настройки SHTC3 ==========
#define SHTC3_ADDR              0x70
#define SHTC3_CMD_WAKEUP        0x3517
#define SHTC3_CMD_SLEEP         0xB098
#define SHTC3_CMD_MEASURE_TF    0x7866
#define SHTC3_CMD_MEASURE_HF    0x5C24

// ========== КАЛИБРОВКА ДАТЧИКА ==========
#define TEMP_CALIBRATION        0.0
#define HUM_CALIBRATION         0.0

// ========== Тайминги ==========
#define SENSOR_READ_INTERVAL     2000
#define SENSOR_FAILURE_THRESHOLD 5
#define SENSOR_ALARM_INTERVAL    5000UL
#define WEB_SERVER_PORT          80
#define AP_TIMEOUT               300000
#define RESET_HOLD_TIME          5000
#define MEMORY_CHECK_INTERVAL    60000

// ========== Настройки по умолчанию ==========
#define DEFAULT_AUTO_TARGET     22.0
#define DEFAULT_HYSTERESIS      0.5
#define DEFAULT_DAY_TEMP        22.0
#define DEFAULT_NIGHT_TEMP      18.0
#define DEFAULT_DAY_START       "07:00"
#define DEFAULT_NIGHT_START     "23:00"
#define DEFAULT_MODE            "auto"
#define DEFAULT_PASSWORD        "admin"
#define AP_SSID                 "ThermoSmart"
#define AP_PASSWORD             "18101990"

// ========== Пределы ==========
#define MIN_TEMP                1.0
#define MAX_TEMP                30.0
#define MIN_HYSTERESIS          0.1
#define MAX_HYSTERESIS          2.0

// ========== Пороги памяти ==========
#define LOW_MEMORY_THRESHOLD      30000
#define CRITICAL_MEMORY_THRESHOLD 20000

#endif
