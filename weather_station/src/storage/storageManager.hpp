#ifndef __STORAGE_MANAGER_HPP__
#define __STORAGE_MANAGER_HPP__

#include <Arduino.h>
#include <EEPROM.h>
#include <SD.h>
#include <SPI.h>
#include "config.h"
#include "../src/algorithm/data_type.h"
#include "../src/hardWare/spi/spiBusLock.hpp"

// ═══════════════════════════════════════════════════════
//  StorageManager — Gestion Persistente des Données
//  Responsabilités :
//  - Sauvegarde configurations en EEPROM
//  - Gestion fichiers SD (logs, données historiques)
//  - Rotation des fichiers logs
//  - Archive des anciennes données
// ═══════════════════════════════════════════════════════

typedef struct {
    uint32_t magic;
    uint16_t version;
    char ssid[32];
    char password[64];
    uint16_t brightness;
    uint8_t reserved;
    uint32_t last_ntp_sync;
    float calibration_temp_offset;
    float calibration_humidity_offset;
    float calibration_pressure_offset;
    float alert_temp_high;
    float alert_temp_low;
    float alert_temp_frost;
    float alert_humidity_high;
    float alert_humidity_low;
    float alert_pressure_low;
    float alert_pressure_drop_1h;
    float alert_heat_index_high;
    float alert_lux_high;
} EEPROMConfig_t;

class StorageManager {
public:
    StorageManager();
    ~StorageManager();

    // ─── Initialisation ───
    bool begin();

    // ─── EEPROM Configuration ───
    bool loadConfig(EEPROMConfig_t& config);
    bool saveConfig(const EEPROMConfig_t& config);
    bool resetConfig();
    
    // ─── WiFi Credentials ───
    bool saveWiFiCredentials(const char* ssid, const char* password);
    bool loadWiFiCredentials(char* ssid, char* password);
    
    // ─── Sensor Calibration ───
    bool saveSensorCalibration(float temp_offset, float humidity_offset, float pressure_offset);
    bool loadSensorCalibration(float& temp_offset, float& humidity_offset, float& pressure_offset);
    bool saveBrightness(uint16_t brightness);
    bool loadBrightness(uint16_t& brightness);
    bool saveAlertThresholds(const AlertThresholds_t& thresholds);
    bool loadAlertThresholds(AlertThresholds_t& thresholds);
    
    // ─── SD Card Management ───
    bool isSDAvailable() const { return _sdAvailable; }
    size_t getSDFreeSpace();
    
    // ─── File Operations ───
    bool fileExists(const char* filename);
    bool deleteFile(const char* filename);
    
    // ─── Data Archive ───
    bool archiveDataPoint(const WeatherData_t& data);
    bool archiveAdvancedData(const AdvancedData_t& data);
    
    // ─── Log Management ───
    bool rotateLogFiles();
    uint32_t getLogfileCount();
     bool readLast24Hours(HistoryPoint_t* buffer, uint8_t& count);
    /**
     * @brief Efface toutes les données stockées sur la carte SD
     * @return true si succès, false sinon
     */

    bool eraseAllData();
      /**
     * @brief Efface uniquement les logs
     * @return true si succès, false sinon
     */
    bool eraseLogs();
      /**
     * @brief Efface uniquement l'archive de données
     * @return true si succès, false sinon
     */
    bool eraseArchive();
    
private:
    bool _sdAvailable;
    unsigned long _lastSDCheck;
    static const uint32_t EEPROM_MAGIC = 0x57535432;
    static const uint16_t EEPROM_VERSION = 2;
    static const uint16_t EEPROM_SIZE = 512;
    SPIClass _dedicatedSpi;
    SPIClass* _spiSD;
    // ─── Internal Methods ───
    bool _initSD();
    bool _retrySD();
    bool _checkSD();
    bool _createDataDirectory();
    uint32_t _resolveTimestamp(const WeatherData_t& data) const;
    String _getLogFilename(uint32_t index);
    String _getArchiveFilename();
};

#endif
