// include/data_types.h
#ifndef DATA_TYPES_H
#define DATA_TYPES_H

#include <Arduino.h>

// ═══════════════════════════════════════════════════════
//  Structures de Données Partagées
// ═══════════════════════════════════════════════════════
#define MAX_NOTIFICATIONS 10 

// ─── Données Brutes des Capteurs ───
typedef struct {
    float temperature;        // °C (calibrée)
    float humidity;           // % RH (calibrée)
    float pressure;           // hPa (calibrée)
    float light_lux;          // lux

    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;

    bool bme280_ok;
    bool bh1750_ok;
    bool rtc_ok;

    unsigned long timestamp;  // millis() de la lecture
} WeatherData_t;

// ─── Données Calculées (Avancées) ───
typedef struct {
    // ─── Calculs physiques ───
    float dew_point;          // °C
    float heat_index;         // °C
    float humidex;            // °C (ressenti avancé)
    float altitude;           // m
    float abs_humidity;       // g/m³
    float air_density;        // kg/m³
    float sea_level_pressure; // hPa
    float dli;                // mol/m²/jour
    float uv_index;           // 0-11+

    // ─── Confort ───
    uint8_t comfort_index;
    uint8_t comfort_thermal;
    uint8_t comfort_humidity;
    uint8_t comfort_light;

    // ─── Analyse météo ───
    int8_t pressure_trend;     // -1, 0, +1
    uint8_t rain_probability;  // %
    uint8_t weather_score;     // 0-100
    bool condensation_risk;

    // ─── Etat ───
    bool valid;

} AdvancedData_t;

// ─── Tendance Barométrique (VALEURS NUMÉRIQUES UNIQUEMENT) ───
typedef enum {
    TREND_RISING_FAST  = 2,   // > +2.0 hPa / 3h
    TREND_RISING_SLOW  = 1,   // +0.5 à +2.0 hPa / 3h
    TREND_STABLE       = 0,   // -0.5 à +0.5 hPa / 3h
    TREND_FALLING_SLOW = -1,  // -2.0 à -0.5 hPa / 3h
    TREND_FALLING_FAST = -2   // < -2.0 hPa / 3h
} PressureTrend_t;

// ─── Icône Météo ───
typedef enum {
    ICON_SUNNY       = 0,     // ☀️
    ICON_PARTLY_CLOUDY,       // 🌤️
    ICON_CLOUDY,              // ⛅
    ICON_OVERCAST,            // 🌥️
    ICON_RAINY,               // 🌧️
    ICON_STORMY,              // ⛈️
    ICON_FROST,               // ❄️
    ICON_UNKNOWN              // ❓
} WeatherIcon_t;

// ─── Prévision Météo ───
typedef struct {
    PressureTrend_t trend;
    float delta_pressure_3h;  // hPa variation sur 3h
    float delta_pressure_1h;  // hPa variation sur 1h
    uint8_t forecast_score;   // 0-100 (0=tempête, 100=beau)
    uint8_t confidence;       // 0-95 %
    WeatherIcon_t icon;
    char text[40];            // Description textuelle
    bool valid;
} Forecast_t;

// ─── Types d'Alertes ───
typedef enum {
    ALERT_NONE = 0,
    ALERT_TEMP_HIGH,          
    ALERT_TEMP_LOW,           
    ALERT_FROST_RISK,         
    ALERT_HUMIDITY_HIGH,      
    ALERT_HUMIDITY_LOW,       
    ALERT_STORM_RISK,         
    ALERT_PRESSURE_DROP,      
    ALERT_HEAT_DISCOMFORT,    
    ALERT_LUX_EXCESSIVE,     
    ALERT_SENSOR_FAILURE,     
    ALERT_WIFI_LOST,          
    ALERT_DEW_POINT_CLOSE,   
    ALERT_TEMPERATURE_HIGH,
    ALERT_TEMPERATURE_LOW,
    ALERT_PRESSURE_LOW,
    ALERT_PRESSURE_DROP_1H,
    ALERT_HEAT_INDEX_HIGH,
    ALERT_LUX_HIGH,
    ALERT_PRESSURE_RAPID_CHANGE,
    ALERT_FORECAST_CHANGE,
    ALERT_TYPE_COUNT          // Nombre total de types (TOUJOURS EN DERNIER)
} AlertType_t;

// ─── Sévérité de l'Alerte ───
typedef enum {
    SEVERITY_INFO    = 0,     
    SEVERITY_WARNING = 1,     
    SEVERITY_CRITICAL = 2     
} AlertSeverity_t;

// ─── Structure d'une Alerte ───
typedef struct {
    AlertType_t type;
    AlertSeverity_t severity;
    char message[50];
    unsigned long timestamp;  // millis() du déclenchement
    bool active;
} Alert_t;

// ─── Seuils d'Alerte (configurables) ───
typedef struct {
    float temp_high;
    float temp_low;
    float temp_frost;
    float humidity_high;
    float humidity_low;
    float pressure_low;
    float pressure_drop_1h;
    float heat_index_high;
    float lux_high;
} AlertThresholds_t;

// ─── Statut Système ───
typedef struct {
    bool wifi_connected;
    bool mqtt_connected;
    int  wifi_rssi;           // dBm
    uint32_t free_heap;       // bytes
    unsigned long uptime_sec; // secondes depuis le démarrage
    char ip_address[16];
    uint16_t sensor_errors;   // Compteur d'erreurs capteurs
} SystemStatus_t;

// ─── Point d'Historique ───
typedef struct {
    float temperature;
    float humidity;
    float pressure;
    float light_lux;
    uint32_t timestamp_unix;  // UNIX timestamp
} HistoryPoint_t;

typedef struct {
    float temperature[24];      // Température sur 24h
    float humidity[24];         // Humidité sur 24h
    float pressure[24];  
    float light_lux[24];       // Pression sur 24h
    uint32_t timestamp_unix[24]; // Timestamp (ms) des points
    uint8_t dataPoints;         // Nombre de points valides (0-24)
} ChartData_t;

typedef struct {
    bool active;
    AlertType_t type;
    AlertSeverity_t severity;
    char message[50];
    unsigned long timestamp;
    WeatherIcon_t icon;
} NotificationItem_t;

// ─── Buffer de notifications ───
typedef struct {
    NotificationItem_t items[MAX_NOTIFICATIONS];
    uint8_t count;           // Nombre total de notifications
    uint8_t currentIndex;    // Index de la notification sélectionnée
} NotificationBuffer_t;

typedef struct {
    float temperature;
    float humidity;
    float pressure;
    float light_lux;
} LogRecord_t;
   struct CloudSnapshot {
        WeatherData_t  weather;
        AdvancedData_t advanced;
        Forecast_t     forecast;
        SystemStatus_t status;
        bool           valid;
    };
#endif // DATA_TYPES_H