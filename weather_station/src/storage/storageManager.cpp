#include "storageManager.hpp"

#include <ArduinoJson.h>
#include <time.h>

#include "../src/debug/errorManager/errorManager.hpp"

// ═══════════════════════════════════════════════════════
//  CORRECTION 1 : Ne pas utiliser &SPI (bus VSPI partagé avec TFT).
//  On force HSPI comme bus dédié à la SD, indépendamment de
//  TFT_SD_SHARED_SPI — la constante est gardée dans config.h pour
//  d'autres usages éventuels mais on ne l'applique plus ici.
// ═══════════════════════════════════════════════════════
StorageManager::StorageManager()
    : _sdAvailable(false),
      _lastSDCheck(0),
      _dedicatedSpi(HSPI),   // Bus HSPI réservé à la SD
      _spiSD(&_dedicatedSpi) // Toujours HSPI, jamais &SPI (VSPI du TFT)
{}

StorageManager::~StorageManager() {
    SPIBusLock::Guard lock;
    if (lock.locked() && _sdAvailable) {
        SD.end();
    }
}

bool StorageManager::begin() {
    LOG_INFO_CODE(ErrorCode::NONE, "Storage", "Initialisation...");

    if (!EEPROM.begin(EEPROM_SIZE)) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_EEPROM_FAILED, "Storage", "Echec EEPROM");
        return false;
    }
    EEPROM.end();
    delay(100);

    if (!EEPROM.begin(EEPROM_SIZE)) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_EEPROM_FAILED, "Storage",
                       "EEPROM definitivement HS");
        return false;
    }

    // CORRECTION 2 : SPIBusLock::begin() est déjà appelé dans
    // WeatherController::begin() AVANT storageManager->begin().
    // On ne le rappelle plus ici pour éviter le double
    // addApbChangeCallback() qui génère le warning et perturbe le SPI.
    // SPIBusLock::begin();  ← SUPPRIMÉ

    LOG_DEBUG_CODE(ErrorCode::NONE, "Storage", "EEPROM OK (%d bytes)", EEPROM_SIZE);

    if (!_initSD()) {
        LOG_WARNING_CODE(ErrorCode::STORAGE_SD_FAILED, "Storage",
                         "SD non disponible (continuant sans)");
    }

    LOG_INFO_CODE(ErrorCode::NONE, "Storage", "Stockage pret");
    return true;
}

bool StorageManager::loadConfig(EEPROMConfig_t& config) {
    EEPROM.readBytes(0, &config, sizeof(EEPROMConfig_t));

    if (config.magic != EEPROM_MAGIC || config.version != EEPROM_VERSION) {
        LOG_WARNING_CODE(ErrorCode::STORAGE_EEPROM_INVALID, "Storage",
                         "Config invalide, reinitialisation");
        if (!resetConfig()) {
            return false;
        }
        EEPROM.readBytes(0, &config, sizeof(EEPROMConfig_t));
    }

    LOG_DEBUG_CODE(ErrorCode::NONE, "Storage", "Configuration chargee depuis EEPROM");
    return true;
}

bool StorageManager::saveConfig(const EEPROMConfig_t& config) {
    if (sizeof(EEPROMConfig_t) > EEPROM_SIZE) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_EEPROM_FAILED, "Storage",
                       "Structure trop grande (%d > %d bytes)",
                       sizeof(EEPROMConfig_t), EEPROM_SIZE);
        return false;
    }

    EEPROMConfig_t copy = config;
    copy.magic   = EEPROM_MAGIC;
    copy.version = EEPROM_VERSION;

    const uint8_t* data      = reinterpret_cast<const uint8_t*>(&copy);
    const size_t   totalSize = sizeof(EEPROMConfig_t);

    for (size_t i = 0; i < totalSize; i++) {
        EEPROM.write(i, data[i]);
    }

    for (uint8_t retry = 0; retry < 3; retry++) {
        if (EEPROM.commit()) {
            LOG_DEBUG_CODE(ErrorCode::NONE, "Storage",
                           "Configuration sauvegardee (%d bytes)", totalSize);
            return true;
        }
        delay(10);
    }

    LOG_ERROR_CODE(ErrorCode::STORAGE_EEPROM_FAILED, "Storage",
                   "Echec ecriture EEPROM apres 3 tentatives");
    return false;
}

bool StorageManager::resetConfig() {
    EEPROMConfig_t config = {};
    config.magic   = EEPROM_MAGIC;
    config.version = EEPROM_VERSION;
    strncpy(config.ssid,     Config::Network::SSID,     sizeof(config.ssid) - 1);
    strncpy(config.password, Config::Network::PASSWORD, sizeof(config.password) - 1);
    config.brightness                = Config::UI::BRIGHTNESS_DEFAULT;
    config.last_ntp_sync             = 0;
    config.calibration_temp_offset     = 0.0f;
    config.calibration_humidity_offset = 0.0f;
    config.calibration_pressure_offset = 0.0f;
    config.alert_temp_high           = Config::Alerts::TEMP_HIGH;
    config.alert_temp_low            = Config::Alerts::TEMP_LOW;
    config.alert_temp_frost          = Config::Alerts::TEMP_FROST;
    config.alert_humidity_high       = Config::Alerts::HUM_HIGH;
    config.alert_humidity_low        = Config::Alerts::HUM_LOW;
    config.alert_pressure_low        = Config::Alerts::PRESS_LOW;
    config.alert_pressure_drop_1h    = Config::Alerts::PRESS_DROP;
    config.alert_heat_index_high     = Config::Alerts::HEAT_INDEX;
    config.alert_lux_high            = Config::Alerts::LUX_HIGH;
    return saveConfig(config);
}

bool StorageManager::saveWiFiCredentials(const char* ssid, const char* password) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) return false;
    if (ssid) {
        strncpy(config.ssid, ssid, sizeof(config.ssid) - 1);
        config.ssid[sizeof(config.ssid) - 1] = '\0';
    }
    if (password) {
        strncpy(config.password, password, sizeof(config.password) - 1);
        config.password[sizeof(config.password) - 1] = '\0';
    }
    return saveConfig(config);
}

bool StorageManager::loadWiFiCredentials(char* ssid, char* password) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) return false;
    strcpy(ssid,     config.ssid);
    strcpy(password, config.password);
    LOG_DEBUG_CODE(ErrorCode::NONE, "Storage", "WiFi credentials: %s", ssid);
    return true;
}

bool StorageManager::saveSensorCalibration(float temp_offset, float humidity_offset,
                                           float pressure_offset) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) return false;
    config.calibration_temp_offset     = temp_offset;
    config.calibration_humidity_offset = humidity_offset;
    config.calibration_pressure_offset = pressure_offset;
    LOG_DEBUG_CODE(ErrorCode::NONE, "Storage",
                   "Etalonnage: T%+.2f H%+.2f P%+.2f",
                   temp_offset, humidity_offset, pressure_offset);
    return saveConfig(config);
}

bool StorageManager::loadSensorCalibration(float& temp_offset, float& humidity_offset,
                                           float& pressure_offset) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) {
        temp_offset = humidity_offset = pressure_offset = 0.0f;
        return false;
    }
    temp_offset     = config.calibration_temp_offset;
    humidity_offset = config.calibration_humidity_offset;
    pressure_offset = config.calibration_pressure_offset;
    return true;
}

bool StorageManager::saveBrightness(uint16_t brightness) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) return false;
    config.brightness = brightness;
    return saveConfig(config);
}

bool StorageManager::loadBrightness(uint16_t& brightness) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) {
        brightness = Config::UI::BRIGHTNESS_DEFAULT;
        return false;
    }
    brightness = config.brightness;
    return true;
}

bool StorageManager::saveAlertThresholds(const AlertThresholds_t& thresholds) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) return false;
    config.alert_temp_high        = thresholds.temp_high;
    config.alert_temp_low         = thresholds.temp_low;
    config.alert_temp_frost       = thresholds.temp_frost;
    config.alert_humidity_high    = thresholds.humidity_high;
    config.alert_humidity_low     = thresholds.humidity_low;
    config.alert_pressure_low     = thresholds.pressure_low;
    config.alert_pressure_drop_1h = thresholds.pressure_drop_1h;
    config.alert_heat_index_high  = thresholds.heat_index_high;
    config.alert_lux_high         = thresholds.lux_high;
    return saveConfig(config);
}

bool StorageManager::loadAlertThresholds(AlertThresholds_t& thresholds) {
    EEPROMConfig_t config;
    if (!loadConfig(config)) {
        thresholds.temp_high        = Config::Alerts::TEMP_HIGH;
        thresholds.temp_low         = Config::Alerts::TEMP_LOW;
        thresholds.temp_frost       = Config::Alerts::TEMP_FROST;
        thresholds.humidity_high    = Config::Alerts::HUM_HIGH;
        thresholds.humidity_low     = Config::Alerts::HUM_LOW;
        thresholds.pressure_low     = Config::Alerts::PRESS_LOW;
        thresholds.pressure_drop_1h = Config::Alerts::PRESS_DROP;
        thresholds.heat_index_high  = Config::Alerts::HEAT_INDEX;
        thresholds.lux_high         = Config::Alerts::LUX_HIGH;
        return false;
    }
    thresholds.temp_high        = config.alert_temp_high;
    thresholds.temp_low         = config.alert_temp_low;
    thresholds.temp_frost       = config.alert_temp_frost;
    thresholds.humidity_high    = config.alert_humidity_high;
    thresholds.humidity_low     = config.alert_humidity_low;
    thresholds.pressure_low     = config.alert_pressure_low;
    thresholds.pressure_drop_1h = config.alert_pressure_drop_1h;
    thresholds.heat_index_high  = config.alert_heat_index_high;
    thresholds.lux_high         = config.alert_lux_high;
    return true;
}

// ═══════════════════════════════════════════════════════
//  CORRECTION 3 : _initSD()
//  - On démarre HSPI manuellement AVANT SD.begin()
//  - On passe la fréquence basse (400 kHz) explicitement
//  - On isole bien UI_CS (TFT) à HIGH avant de parler à la SD
// ═══════════════════════════════════════════════════════
bool StorageManager::_initSD() {
    // Forcer les deux CS à HIGH avant toute communication SPI
    pinMode(Config::Pins::UI_CS, OUTPUT);
    digitalWrite(Config::Pins::UI_CS, HIGH);
    pinMode(Config::Pins::SD_CS, OUTPUT);
    digitalWrite(Config::Pins::SD_CS, HIGH);
    delay(20); // laisser le bus se stabiliser

    SPIBusLock::Guard lock(pdMS_TO_TICKS(500));
    if (!lock.locked()) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_SD_FAILED, "Storage", "Mutex SPI indisponible");
        _sdAvailable = false;
        return false;
    }

    // Démarrer explicitement le bus HSPI avec les bons pins
    _dedicatedSpi.begin(Config::Pins::SD_SCK,
                        Config::Pins::SD_MISO,
                        Config::Pins::SD_MOSI,
                        Config::Pins::SD_CS);

    SPIBusLock::deselectAll();
    delay(50);
    SPIBusLock::selectSD();

    if (!SD.begin(Config::Pins::SD_CS, *_spiSD, Config::Storage::SD_FREQUENCY_HZ)) {
        LOG_WARNING_CODE(ErrorCode::STORAGE_SD_FAILED, "Storage", "Tentative 1/2 échouée");

        SPIBusLock::deselectAll();
        delay(200);
        SPIBusLock::selectSD();

        if (!SD.begin(Config::Pins::SD_CS, *_spiSD, Config::Storage::SD_FREQUENCY_HZ)) {
            _sdAvailable = false;
            SPIBusLock::deselectAll();
            return false;
        }
    }

    if (SD.cardType() == CARD_NONE) {
        SD.end();
        _sdAvailable = false;
        SPIBusLock::deselectAll();
        return false;
    }

    _sdAvailable  = true;
    _lastSDCheck  = millis();
    SPIBusLock::deselectAll();
    _createDataDirectory();

    const uint64_t totalMb = SD.totalBytes() / (1024 * 1024);
    const uint64_t usedMb  = SD.usedBytes()  / (1024 * 1024);
    LOG_INFO_CODE(ErrorCode::NONE, "Storage",
                  "SD prête - %llu MB / %llu MB", usedMb, totalMb);
    return true;
}

bool StorageManager::_retrySD() {
    SPIBusLock::Guard lock;
    if (!lock.locked()) {
        _sdAvailable = false;
        return false;
    }

    digitalWrite(Config::Pins::UI_CS, HIGH);
    digitalWrite(Config::Pins::SD_CS, HIGH);
    vTaskDelay(pdMS_TO_TICKS(10));

    if (!SD.begin(Config::Pins::SD_CS, *_spiSD, Config::Storage::SD_FREQUENCY_HZ)) {
        _sdAvailable = false;
        return false;
    }

    if (SD.cardType() == CARD_NONE) {
        SD.end();
        _sdAvailable = false;
        return false;
    }

    _sdAvailable = true;
    _lastSDCheck = millis();
    _createDataDirectory();
    LOG_INFO_CODE(ErrorCode::NONE, "Storage", "SD detectee en cours d'execution");
    return true;
}

bool StorageManager::_checkSD() {
    SPIBusLock::Guard lock;
    if (!lock.locked()) return false;

    const unsigned long now = millis();
    if (now - _lastSDCheck < 30000) return _sdAvailable;

    _lastSDCheck = now;
    if (_sdAvailable) {
        if (!SD.exists("/")) {
            _sdAvailable = false;
            return false;
        }
        return true;
    }
    return _retrySD();
}

bool StorageManager::_createDataDirectory() {
    if (!_sdAvailable) return false;

    if (!SD.exists("/logs")    && !SD.mkdir("/logs")) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_SD_FAILED, "Storage", "Impossible creer /logs");
        return false;
    }
    if (!SD.exists("/archive") && !SD.mkdir("/archive")) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_SD_FAILED, "Storage", "Impossible creer /archive");
        return false;
    }
    return true;
}

size_t StorageManager::getSDFreeSpace() {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD()) return 0;
    return SD.totalBytes() - SD.usedBytes();
}

bool StorageManager::fileExists(const char* filename) {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD()) return false;
    return SD.exists(filename);
}

bool StorageManager::deleteFile(const char* filename) {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD()) return false;
    if (SD.remove(filename)) {
        LOG_DEBUG_CODE(ErrorCode::NONE, "Storage", "Fichier supprime: %s", filename);
        return true;
    }
    return false;
}

uint32_t StorageManager::_resolveTimestamp(const WeatherData_t& data) const {
    if (data.rtc_ok && data.year >= 2024 &&
        data.month >= 1 && data.month <= 12 &&
        data.day   >= 1 && data.day   <= 31) {
        tm timeinfo       = {};
        timeinfo.tm_year  = static_cast<int>(data.year) - 1900;
        timeinfo.tm_mon   = static_cast<int>(data.month) - 1;
        timeinfo.tm_mday  = data.day;
        timeinfo.tm_hour  = data.hour;
        timeinfo.tm_min   = data.minute;
        timeinfo.tm_sec   = data.second;
        timeinfo.tm_isdst = -1;
        const time_t epoch = mktime(&timeinfo);
        if (epoch > 0) return static_cast<uint32_t>(epoch);
    }
    return static_cast<uint32_t>(data.timestamp / 1000UL);
}

bool StorageManager::archiveDataPoint(const WeatherData_t& data) {
    SPIBusLock::Guard lock(pdMS_TO_TICKS(200));
    if (!lock.locked() || !_checkSD() || !_sdAvailable) return false;

    SPIBusLock::selectSD();
    File file = SD.open("/archive/weather_data.jsonl", FILE_APPEND);
    if (!file) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_FILE_ERROR, "Storage",
                       "Impossible ouvrir /archive/weather_data.jsonl");
        SPIBusLock::deselectAll();
        return false;
    }

    StaticJsonDocument<320> doc;
    doc["ts"]  = _resolveTimestamp(data);
    doc["ms"]  = data.timestamp;
    doc["T"]   = data.temperature;
    doc["H"]   = data.humidity;
    doc["P"]   = data.pressure;
    doc["L"]   = data.light_lux;
    doc["rtc"] = data.rtc_ok;

    char buffer[320];
    const size_t written = serializeJson(doc, buffer, sizeof(buffer));
    if (written == 0) {
        file.close();
        SPIBusLock::deselectAll();
        return false;
    }

    file.println(buffer);
    file.close();
    SPIBusLock::deselectAll();
    return true;
}

bool StorageManager::archiveAdvancedData(const AdvancedData_t& data) {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable || !data.valid) return false;

    File file = SD.open("/archive/advanced_data.jsonl", FILE_APPEND);
    if (!file) return false;

    StaticJsonDocument<384> doc;
    doc["ts"] = static_cast<uint32_t>(millis() / 1000UL);
    doc["dp"] = data.dew_point;
    doc["hi"] = data.heat_index;
    doc["ci"] = data.comfort_index;
    doc["ws"] = data.weather_score;
    doc["rp"] = data.rain_probability;

    char buffer[384];
    if (serializeJson(doc, buffer, sizeof(buffer)) == 0) {
        file.close();
        return false;
    }

    file.println(buffer);
    file.close();
    return true;
}

bool StorageManager::rotateLogFiles() {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable) return false;

    const String currentLog = "/logs/current.log";
    if (!SD.exists(currentLog)) return true;

    File file = SD.open(currentLog, FILE_READ);
    if (!file) return false;
    const uint32_t size = file.size();
    file.close();

    if (size <= 512 * 1024) return true;

    const String archiveLog = "/logs/archive_" + String(millis()) + ".log";
    if (SD.rename(currentLog, archiveLog)) {
        LOG_INFO_CODE(ErrorCode::NONE, "Storage", "Rotation log: %s", archiveLog.c_str());
        return true;
    }
    return false;
}

uint32_t StorageManager::getLogfileCount() {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable) return 0;

    File dir = SD.open("/logs");
    if (!dir) return 0;

    uint32_t count = 0;
    while (File file = dir.openNextFile()) {
        if (!file.isDirectory()) count++;
        file.close();
    }
    dir.close();
    return count;
}

String StorageManager::_getLogFilename(uint32_t index) {
    return "/logs/log_" + String(index) + ".json";
}

String StorageManager::_getArchiveFilename() {
    return "/archive/data_" + String(millis() / 1000UL) + ".jsonl";
}

bool StorageManager::readLast24Hours(HistoryPoint_t* buffer, uint8_t& count) {
    count = 0;
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable || !buffer) return false;

    const String filename = "/archive/weather_data.jsonl";
    if (!SD.exists(filename)) return false;

    File file = SD.open(filename, FILE_READ);
    if (!file) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_FILE_ERROR, "Storage",
                       "Impossible d'ouvrir %s", filename.c_str());
        return false;
    }

    HistoryPoint_t rolling[Config::Storage::RECENT_HISTORY_POINTS] = {};
    uint16_t totalPoints = 0;

    while (file.available()) {
        String line = file.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) continue;

        StaticJsonDocument<320> doc;
        if (deserializeJson(doc, line) != DeserializationError::Ok) continue;

        HistoryPoint_t point       = {};
        point.timestamp_unix       = doc["ts"] | 0U;
        point.temperature          = doc["T"]  | 0.0f;
        point.humidity             = doc["H"]  | 0.0f;
        point.pressure             = doc["P"]  | 0.0f;
        point.light_lux            = doc["L"]  | 0.0f;
        rolling[totalPoints % Config::Storage::RECENT_HISTORY_POINTS] = point;
        totalPoints++;
    }
    file.close();

    const uint16_t available =
        totalPoints < Config::Storage::RECENT_HISTORY_POINTS
            ? totalPoints
            : Config::Storage::RECENT_HISTORY_POINTS;

    for (uint16_t i = 0; i < available; ++i) {
        const uint16_t sourceIndex =
            (totalPoints >= Config::Storage::RECENT_HISTORY_POINTS)
                ? (totalPoints + i) % Config::Storage::RECENT_HISTORY_POINTS
                : i;
        buffer[i] = rolling[sourceIndex];
    }

    count = static_cast<uint8_t>(available);
    return count > 0;
}

bool StorageManager::eraseAllData() {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_SD_FAILED, "Storage", "SD non disponible");
        return false;
    }
    LOG_WARNING_CODE(ErrorCode::NONE, "Storage", "Effacement total des donnees demande");
    bool success = eraseLogs();
    success      = eraseArchive() && success;
    if (success) {
        LOG_INFO_CODE(ErrorCode::NONE, "Storage", "Toutes les donnees SD ont ete effacees");
    }
    return success;
}

bool StorageManager::eraseLogs() {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable) return false;

    File dir = SD.open("/logs");
    if (!dir) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_FILE_ERROR, "Storage",
                       "Impossible d'ouvrir /logs");
        return false;
    }
    while (File file = dir.openNextFile()) {
        if (!file.isDirectory()) {
            const String filename = String("/logs/") + file.name();
            file.close();
            SD.remove(filename);
        } else {
            file.close();
        }
    }
    dir.close();
    return true;
}

bool StorageManager::eraseArchive() {
    SPIBusLock::Guard lock;
    if (!lock.locked() || !_checkSD() || !_sdAvailable) return false;

    File dir = SD.open("/archive");
    if (!dir) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_FILE_ERROR, "Storage",
                       "Impossible d'ouvrir /archive");
        return false;
    }
    while (File file = dir.openNextFile()) {
        if (!file.isDirectory()) {
            const String filename = String("/archive/") + file.name();
            file.close();
            SD.remove(filename);
        } else {
            file.close();
        }
    }
    dir.close();
    return true;
}