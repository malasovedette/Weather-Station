#ifndef __ERROR_MANAGER_HPP__
#define __ERROR_MANAGER_HPP__

#include <Arduino.h>
#include <vector>
#include <array>
#include <functional>

// ═══════════════════════════════════════════════════════
//  ErrorManager — Gestionnaire d'Erreurs Optimisé
//  - Buffer circulaire fixe (pas d'allocation dynamique)
//  - Thread-safe pour FreeRTOS
//  - Macros de logging sans effets de bord
// ═══════════════════════════════════════════════════════

// ─── Codes d'Erreur ───
enum class ErrorCode {
    NONE = 0,
    
    // Capteurs
    SENSOR_INIT_FAILED,  
    SENSOR_BME280_FAIL,
    SENSOR_BME280_OK,
    SENSOR_BH1750_FAIL,
    SENSOR_BH1750_OK,
    SENSOR_RTC_OK,
    SENSOR_INVALID_READING,
    SENSOR_ALL_FAIL,
    
    // UI (Interface Graphique)
    UI_INIT_FAILED,     
    
    // Stockage
    SD_CARD_FAIL,
    SD_WRITE_FAIL,
    STORAGE_INIT_FAIL,
    CONFIG_SAVE_FAIL,
    CONFIG_LOAD_FAIL,
     STORAGE_EEPROM_FAILED =40,  
    STORAGE_SD_FAILED,      
    STORAGE_EEPROM_INVALID,
    STORAGE_FILE_ERROR, 
    // Réseau
    WIFI_CONNECTION_FAIL,
    MQTT_CONNECTION_FAIL,
    NETWORK_WIFI_FAILED,
    NETWORK_MQTT_FAILED,
    NETWORK_JSON_FAILED,
    NETWORK_NTP_FAILED,
    NETWORK_DNS_FAILED,
    // RTC
    RTC_FAIL,
    RTC_INIT = 30,
    RTC_READ_ERROR,
    RTC_SYNC,
    RTC_LOST_POWER,
    RTC_SYNC_NEEDED,
    RTC_SYNC_ERROR,
    // Système
    MEMORY_LOW,          
    MEMORY_ALLOCATION_FAIL,
    FORECAST_CALCULATED,
    ALERT_TRIGGERED,
    UNKNOWN_ERROR,
    FORECAST_INVALID_PRESSURE,
    FORECAST_INVALID_HUMIDITY,
    FORECAST_INVALID_TEMPERATURE,
    FORECAST_INVALID_LIGHT,
    FORECAST_CALCULATION_FAIL,
    FORECAST_TREND_UNDEFINED,
    FORECAST_INSUFFICIENT_DATA,
    FORECAST_NO_SENSOR,
    FORECAST_SUCCESS,
    FORECAST_ERROR,
    FORECAST_WARNING,
    COMFORT_INDEX_CALCULATED,
    COMFORT_INDEX_ERROR,
    COMFORT_INDEX_SUCCESS,
    COMFORT_INDEX_WARNING,
    INIT_FAILED
};

// ─── Niveaux de Sévérité ───
enum class ErrorSeverity {
    INFO,      // Information
    WARNING,   // Avertissement
    ERROR,     // Erreur
    CRITICAL   // Critique (nécessite intervention)
};

// ─── Structure d'Erreur (TAILLE FIXE) ───
struct ErrorInfo {
    ErrorCode code;
    ErrorSeverity severity;
    char message[128];     
    unsigned long timestamp;
    char module[32];      
};

// ═══════════════════════════════════════════════════════
//  ErrorManager — Singleton Thread-Safe
// ═══════════════════════════════════════════════════════
class ErrorManager {
public:
    // Obtenir l'instance unique
    static ErrorManager& getInstance() {
        static ErrorManager instance;
        return instance;
    }
    
    // Logger une erreur
    void logError(ErrorCode code, ErrorSeverity severity, 
                  const String& message, const String& module = "");
    
    // Définir un callback pour les erreurs
    void setErrorCallback(std::function<void(const ErrorInfo&)> callback);
    
    // Obtenir les erreurs récentes
    std::vector<ErrorInfo> getRecentErrors(size_t count = 10) const;
    std::vector<ErrorInfo> getErrorsBySeverity(ErrorSeverity severity) const;
    std::vector<ErrorInfo> getErrorsByCode(ErrorCode code) const;
    
    // Gestion des erreurs
    void clearErrors();
    bool hasErrors() const { return errorCount > 0; }
    bool hasCriticalErrors() const;
    size_t getErrorCount() const { return errorCount; }
    
    // Statistiques
    size_t getErrorCountBySeverity(ErrorSeverity severity) const;
    ErrorInfo getLastError() const;
    
private:
    ErrorManager() : head(0), errorCount(0) {}
    
    static constexpr size_t MAX_ERRORS = 20;
    std::array<ErrorInfo, MAX_ERRORS> errors;  
    size_t head;
    size_t errorCount;
    
    std::function<void(const ErrorInfo&)> errorCallback;
    
    // Empêcher la copie
    ErrorManager(const ErrorManager&) = delete;
    ErrorManager& operator=(const ErrorManager&) = delete;
};

// ═══════════════════════════════════════════════════════
//  Macros de Logging (SANS EFFETS DE BORD)
// ═══════════════════════════════════════════════════════

#define LOG_ERROR_CODE(code, module, msg, ...) \
    do { \
        char buffer[256]; \
        const char* mod = (module); \
        snprintf(buffer, sizeof(buffer), msg, ##__VA_ARGS__); \
        ErrorManager::getInstance().logError(code, ErrorSeverity::ERROR, String(buffer), mod); \
        Serial.printf("[ERROR][%s] %s\n", mod, buffer); \
    } while(0)

#define LOG_WARNING_CODE(code, module, msg, ...) \
    do { \
        char buffer[256]; \
        const char* mod = (module); \
        snprintf(buffer, sizeof(buffer), msg, ##__VA_ARGS__); \
        ErrorManager::getInstance().logError(code, ErrorSeverity::WARNING, String(buffer), mod); \
        Serial.printf("[WARN][%s] %s\n", mod, buffer); \
    } while(0)

#define LOG_INFO_CODE(code, module, msg, ...) \
    do { \
        char buffer[256]; \
        const char* mod = (module); \
        snprintf(buffer, sizeof(buffer), msg, ##__VA_ARGS__); \
        ErrorManager::getInstance().logError(code, ErrorSeverity::INFO, String(buffer), mod); \
        Serial.printf("[INFO][%s] %s\n", mod, buffer); \
    } while(0)

#define LOG_CRITICAL_CODE(code, module, msg, ...) \
    do { \
        char buffer[256]; \
        const char* mod = (module); \
        snprintf(buffer, sizeof(buffer), msg, ##__VA_ARGS__); \
        ErrorManager::getInstance().logError(code, ErrorSeverity::CRITICAL, String(buffer), mod); \
        Serial.printf("[CRITICAL][%s] %s\n", mod, buffer); \
    } while(0)

#define LOG_DEBUG_CODE(code, module, msg, ...) \
    do { \
        if (Serial) { \
            char buffer[256]; \
            const char* mod = (module); \
            snprintf(buffer, sizeof(buffer), msg, ##__VA_ARGS__); \
            Serial.printf("[DEBUG][%s] %s\n", mod, buffer); \
        } \
    } while(0)

#endif // __ERROR_MANAGER_HPP__