#pragma once

#include <Arduino.h>

namespace Config {

// ─────────────────────────────────────────────────────────────────────────
namespace Pins {
    constexpr bool TFT_SD_SHARED_SPI = false;

    // VSPI (TFT)
    constexpr uint8_t SPI_SCK  = 18;
    constexpr uint8_t SPI_MISO = 19;
    constexpr uint8_t SPI_MOSI = 23;
    constexpr uint8_t UI_SCK   = SPI_SCK;
    constexpr uint8_t UI_MISO  = SPI_MISO;
    constexpr uint8_t UI_MOSI  = SPI_MOSI;
    constexpr uint8_t UI_CS    = 26;
    constexpr uint8_t UI_A0    = 2;
    constexpr uint8_t UI_RESET = 4;

    // HSPI (SD Card)
    // CORRECTION : SD_MISO était 19 → CONFLIT avec VSPI_MISO
    // HSPI_MISO standard ESP32 = pin 12
    constexpr uint8_t SD_SCK  = 14;
    constexpr uint8_t SD_MISO = 19;   
    constexpr uint8_t SD_MOSI = 13;
    constexpr uint8_t SD_CS   = 5;

    // I2C
    constexpr uint8_t I2C_SDA = 21;
    constexpr uint8_t I2C_SCL = 22;

    // Boutons
    constexpr uint8_t BTN_UP       = 32;
    constexpr uint8_t BTN_DOWN     = 33;
    constexpr uint8_t BTN_OK       = 34;
    constexpr uint8_t BTN_CANCELED = 35;

    // LED
    constexpr uint8_t LED_STATUS = 27;
}

// ─────────────────────────────────────────────────────────────────────────
namespace UI {
    constexpr uint16_t SCREEN_WIDTH  = 160;
    constexpr uint16_t SCREEN_HEIGHT = 128;
    constexpr uint16_t BUFFER_ROWS   = 20;
    constexpr uint16_t PANEL_WIDTH   = 145;
    constexpr uint16_t PANEL_HEIGHT  = 85;
    constexpr uint16_t CHART_WIDTH   = 120;
    constexpr uint16_t CHART_HEIGHT  = 75;
    constexpr uint8_t  BRIGHTNESS_DEFAULT      = 200;
    constexpr uint16_t UI_UPDATE_INTERVAL_MS   = 100;
    constexpr uint32_t DATA_UPDATE_INTERVAL_MS = 1000;
    constexpr bool     ENABLE_ANIMATIONS       = true;
}

// ─────────────────────────────────────────────────────────────────────────
namespace Network {
    constexpr const char* SSID     = "Malaso";
    constexpr const char* PASSWORD = "1234567890";

    constexpr uint16_t      DELAY_TASK_NETWORK         = 1000;
    constexpr unsigned long WIFI_TIMEOUT_MS             = 15000; // 15 s
    constexpr unsigned long MQTT_RECONNECT_INTERVAL_MS  = 5000;
}

// ─────────────────────────────────────────────────────────────────────────
namespace MQTT {
    // ── HiveMQ Cloud — cluster personnel ─────────────────────────────────
    // URL  : 4cfffe2519a84320920d730a0ef8b222.s1.eu.hivemq.cloud
    // Port MQTT/TLS    : 8883
    // Port WS/TLS      : 8884  (pour dashboard web → voir app.js)
    constexpr const char* SERVER =
        "4cfffe2519a84320920d730a0ef8b222.s1.eu.hivemq.cloud";
    constexpr uint16_t PORT = 8883;   // MQTT over TLS

    // ── Compte ESP32 (publication des données capteurs) ───────────────────
    constexpr const char* MQTT_USERS    = "weather_StationESP";
    constexpr const char* MQTT_PASSWORD = "malasoTeam13";

    // ── Topics ────────────────────────────────────────────────────────────
    constexpr const char* TOPIC_DATA     = "weather/station01/data";
    constexpr const char* TOPIC_ADVANCED = "weather/station01/advanced";
    constexpr const char* TOPIC_FORECAST = "weather/station01/forecast";
    constexpr const char* TOPIC_ALERT    = "weather/station01/alert";
    constexpr const char* TOPIC_STATUS   = "weather/station01/status";
    constexpr const char* TOPIC_COMMAND  = "weather/station01/command";

   
    constexpr int           MQTT_BUFFER_SIZE               = 768;

    constexpr int           MQTT_MAX_ATTEMPTS              = 5;
    constexpr unsigned long MQTT_BASE_RETRY_DELAY_MS       = 2000;

  
    constexpr unsigned long MQTT_MAX_RETRY_DELAY_MS        = 60000;

    constexpr unsigned long MQTT_GLOBAL_RETRY_INTERVAL_MS  = 300000;
    constexpr unsigned long MQTT_STATUS_REPORT_INTERVAL_MS = 30000;
    constexpr unsigned long MQTT_KEEPALIVE_SECONDS         = 60;
    constexpr unsigned long MQTT_CONNECT_TIMEOUT_MS        = 15000; // 15 s
    constexpr unsigned long MQTT_SOCKET_TIME_OUT           = 15;    // secondes
    constexpr unsigned long TLS_HANDSHAKE_TIMEOUT_MS = 30000;
   
    constexpr uint16_t     WS_PORT        = 8884;
    constexpr const char*  WS_USERS       = "weather_Station_Web";
    constexpr const char*  WS_PASSWORD    = "malasoTeam12";
}

// ─────────────────────────────────────────────────────────────────────────
namespace Memory {
  
    constexpr uint32_t MAX_CHART_POINTS = 15;   // ← cohérent avec controller
    constexpr uint32_t BUFFER_SIZE      = 512;
}

// ─────────────────────────────────────────────────────────────────────────
namespace Sensors {
    constexpr uint32_t I2C_CLOCK_HZ = 100000;
    constexpr uint8_t  BME280_ADDR_PRIMARY   = 0x76;
    constexpr uint8_t  BME280_ADDR_SECONDARY = 0x77;
    constexpr uint8_t  BH1750_ADDR           = 0x23;
    constexpr uint8_t  DS3231_ADDR           = 0x68;
    constexpr uint8_t  MOVING_AVG_SIZE       = 5;
    constexpr float    STATION_ALTITUDE_M    = 125.0f;
}

// ─────────────────────────────────────────────────────────────────────────
namespace Timing {
    constexpr uint32_t SENSOR_READ_MS     = 5000;
    constexpr uint32_t DISPLAY_REFRESH_MS = 100;
    constexpr uint32_t CLOUD_SEND_MS      = 30000;
    constexpr uint32_t FORECAST_CALC_MS   = 900000;
    constexpr uint32_t NTP_SYNC_MS        = 3600000;
    constexpr uint32_t HISTORY_SAVE_MS    = 300000;
}

// ─────────────────────────────────────────────────────────────────────────
namespace Storage {
    constexpr size_t        LOG_BUFFER_SIZE        = 50;
    constexpr unsigned long LOG_FLUSH_INTERVAL_MS  = 60000;
    constexpr size_t        MAX_LOG_FILE_SIZE       = 1048576;
    constexpr int           MAX_LOG_FILES           = 10;
    constexpr unsigned long DATA_SAVE_INTERVAL_MS   = 300000;
    constexpr uint32_t      SD_FREQUENCY_HZ         = 400000;

  
    constexpr uint16_t      RECENT_HISTORY_POINTS   = 15;
}

// ─────────────────────────────────────────────────────────────────────────
namespace Alerts {
    constexpr float    TEMP_HIGH   = 35.0f;
    constexpr float    TEMP_LOW    = 0.0f;
    constexpr float    TEMP_FROST  = 2.0f;
    constexpr float    HUM_HIGH    = 85.0f;
    constexpr float    HUM_LOW     = 25.0f;
    constexpr float    PRESS_LOW   = 980.0f;
    constexpr float    PRESS_DROP  = 3.0f;
    constexpr float    HEAT_INDEX  = 32.0f;
    constexpr float    LUX_HIGH    = 50000.0f;
    constexpr uint32_t COOLDOWN_MS = 300000;
}

// ─────────────────────────────────────────────────────────────────────────
namespace History {
    constexpr uint16_t MAX_POINTS  = 288;
    constexpr uint16_t PRESSURE_3H = 36;
}

// ─────────────────────────────────────────────────────────────────────────
namespace Time {
    constexpr const char*   NTP_SERVER          = "pool.ntp.org";
    constexpr int32_t       GMT_OFFSET_SEC      = 10800;   // UTC+3 (Madagascar)
    constexpr int32_t       DST_OFFSET_SEC      = 0;       // pas d'heure d'ete
    constexpr unsigned long RTC_SYNC_INTERVAL_MS =
        24UL * 3600UL * 1000UL;
}

// ─────────────────────────────────────────────────────────────────────────
namespace RTOS {
    // ── Stacks ────────────────────────────────────────────────────────────
    // 
    // Le handshake BearSSL utilise ~3-4 KB de stack en plus du heap.
    // ws_logic et ws_display restent à 8192 (LVGL, calculs météo).
   constexpr uint16_t SENSOR_STACK  = 6144;   // était 8192
    constexpr uint16_t COMPUTE_STACK = 6144;   // était 8192
    constexpr uint16_t DISPLAY_STACK = 6144;   // était 8192
    constexpr uint16_t CLOUD_STACK   = 10240; 
    // ── Priorités ─────────────────────────────────────────────────────────
    constexpr uint8_t SENSOR_PRIORITY  = 3;
    constexpr uint8_t COMPUTE_PRIORITY = 2;
    constexpr uint8_t DISPLAY_PRIORITY = 3;
    constexpr uint8_t CLOUD_PRIORITY   = 1;    // Cloud = basse priorité

    // ── Cores ─────────────────────────────────────────────────────────────
    // Core 0 : WiFi stack Arduino + ws_cloud (réseau)
    // Core 1 : ws_logic (capteurs) + ws_display (LVGL)
    constexpr uint8_t SENSOR_CORE  = 1;
    constexpr uint8_t COMPUTE_CORE = 1;
    constexpr uint8_t DISPLAY_CORE = 1;
    constexpr uint8_t CLOUD_CORE   = 0;

    // ── Périodes ──────────────────────────────────────────────────────────
    constexpr uint32_t LOGIC_TASK_PERIOD_MS   = 1000;
    constexpr uint32_t DISPLAY_TASK_PERIOD_MS = 20;
    constexpr uint32_t CLOUD_TASK_PERIOD_MS   = 250;

    // ── Timeouts mutex ────────────────────────────────────────────────────
    constexpr uint32_t SYNC_LOCK_TIMEOUT_MS      = 50;
    constexpr uint32_t CLOUD_SNAPSHOT_TIMEOUT_MS = 30;
}

} // namespace Config
