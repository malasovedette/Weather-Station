#include "../src/debug/dataLogger/dataLogger.hpp"

// ═══════════════════════════════════════════════════════
//  DataLogger — Implémentation
// ═══════════════════════════════════════════════════════

DataLogger::DataLogger() {
    // Réserver la capacité du buffer pour éviter les réallocations
    buffer.reserve(Config::Storage::LOG_BUFFER_SIZE);
}

bool DataLogger::begin() {
    // Tentatives multiples d'initialisation de la SD
    for (int retry = 0; retry < 3; retry++) {
        sdReady = SD.begin(Config::Pins::SD_CS);
        
        if (sdReady) {
            LOG_INFO_CODE(ErrorCode::NONE, "DataLogger", 
                         "Carte SD initialisée (tentative %d/3)", retry + 1);
            
            // Trouver le dernier fichier log existant
            for (int i = 0; i < Config::Storage::MAX_LOG_FILES; i++) {
                if (SD.exists(getLogFilename(i))) {
                    currentLogNumber = i;
                }
            }
            
            LOG_INFO_CODE(ErrorCode::NONE, "DataLogger", 
                         "Fichier log actuel : #%d", currentLogNumber);
            return true;
        }
        
        delay(100);
    }
    
    LOG_ERROR_CODE(ErrorCode::SD_CARD_FAIL, "DataLogger", 
                  "Échec initialisation SD après 3 tentatives");
    return false;
}

void DataLogger::logSensorData(float temp, float humAir, float humSoil, 
                               float pressure, int luminosity, int battery) {
    StaticJsonDocument<256> doc;
    doc["temp"] = serialized(String(temp, 1));
    doc["humAir"] = serialized(String(humAir, 1));
    doc["humSoil"] = serialized(String(humSoil, 1));
    doc["pressure"] = serialized(String(pressure, 1));
    doc["luminosity"] = luminosity;
    doc["battery"] = battery;
    
    LogEntry entry = {
        .type = LogType::SENSOR_DATA,
        .timestamp = millis(),
        .data = doc
    };
    
    buffer.push_back(entry);
    
    // Flush si buffer plein ou intervalle dépassé
    if (isBufferFull() || 
        (millis() - lastFlushTime > Config::Storage::LOG_FLUSH_INTERVAL_MS)) {
        flushBuffer();
    }
}

void DataLogger::logSystemEvent(const String& event, 
                                const StaticJsonDocument<256>& details) {
    StaticJsonDocument<256> doc;
    doc["event"] = event;
    
    if (!details.isNull()) {
        doc["details"] = details;
    }
    
    LogEntry entry = {
        .type = LogType::SYSTEM_EVENT,
        .timestamp = millis(),
        .data = doc
    };
    
    buffer.push_back(entry);
}

void DataLogger::logError(const ErrorInfo& error) {
    StaticJsonDocument<256> doc;
    doc["code"] = static_cast<int>(error.code);
    doc["severity"] = static_cast<int>(error.severity);
    doc["message"] = error.message;
    doc["module"] = error.module;
    
    LogEntry entry = {
        .type = LogType::ERROR_LOG,
        .timestamp = error.timestamp,
        .data = doc
    };
    
    buffer.push_back(entry);
    
    // Flush immédiat pour les erreurs critiques
    if (error.severity == ErrorSeverity::CRITICAL) {
        flushBuffer();
    }
}

void DataLogger::logUserAction(const String& action, 
                               const StaticJsonDocument<256>& params) {
    StaticJsonDocument<256> doc;
    doc["action"] = action;
    
    if (!params.isNull()) {
        doc["params"] = params;
    }
    
    LogEntry entry = {
        .type = LogType::USER_ACTION,
        .timestamp = millis(),
        .data = doc
    };
    
    buffer.push_back(entry);
}

void DataLogger::logControlAction(const String& action, float value) {
    StaticJsonDocument<256> doc;
    doc["action"] = action;
    doc["value"] = serialized(String(value, 2));
    
    LogEntry entry = {
        .type = LogType::CONTROL_ACTION,
        .timestamp = millis(),
        .data = doc
    };
    
    buffer.push_back(entry);
}

void DataLogger::flushBuffer() {
    if (!sdReady || buffer.empty()) {
        return;
    }
    
    // Vérifier que la SD est toujours accessible
    if (!SD.exists("/")) {
        sdReady = false;
        LOG_ERROR_CODE(ErrorCode::SD_CARD_FAIL, "DataLogger", 
                      "Carte SD retirée, données perdues");
        buffer.clear();  // ⚠️ On perd les données
        return;
    }
    
    checkAndRotate();
    
    std::vector<LogEntry> failedEntries;
    
    // Tenter d'écrire chaque entrée
    for (const auto& entry : buffer) {
        if (!writeLogEntry(entry)) {
            failedEntries.push_back(entry);
        }
    }
    
    buffer.clear();
    
    // Réinsérer les entrées échouées pour réessayer au prochain flush
    if (!failedEntries.empty()) {
        buffer = failedEntries;
        LOG_WARNING_CODE(ErrorCode::SD_WRITE_FAIL, "DataLogger", 
                        "%d entrées non écrites, réessai au prochain flush", 
                        failedEntries.size());
    }
    
    lastFlushTime = millis();
}

bool DataLogger::writeLogEntry(const LogEntry& entry) {
    if (!sdReady) return false;
    
    // ⚠️ AJOUTER le verrou SPI
    SPIBusLock::Guard lock(pdMS_TO_TICKS(200));
    if (!lock.locked()) {
        LOG_ERROR_CODE(ErrorCode::SD_WRITE_FAIL, "DataLogger", 
                      "Impossible de verrouiller le bus SPI");
        return false;
    }
    
    SPIBusLock::selectSD();  // ⚠️ Sélectionner SD

    File file = SD.open(getCurrentLogFilename(), FILE_APPEND);
    if (!file) {
        LOG_ERROR_CODE(ErrorCode::SD_WRITE_FAIL, "DataLogger", 
                      "Impossible d'ouvrir le fichier log");
        SPIBusLock::deselectAll();
        return false;
    }
    
    file.printf("[%lu] [%s] ", entry.timestamp, logTypeToString(entry.type));
    serializeJson(entry.data, file);
    file.println();
    file.close();
    
    SPIBusLock::deselectAll();  // ⚠️ Désélectionner SD
    
    totalLogsWritten++;
    return true;
}

bool DataLogger::checkAndRotate() {
    // ⚠️ AJOUTER le verrou SPI
    SPIBusLock::Guard lock(pdMS_TO_TICKS(200));
    if (!lock.locked()) {
        return false;
    }
    
    SPIBusLock::selectSD();
    
    File file = SD.open(getCurrentLogFilename(), FILE_READ);
    
    if (!file) {
        SPIBusLock::deselectAll();
        createNewLogFile();
        return true;  // ⚠️ Ne pas oublier de désélectionner
    }
    
    size_t fileSize = file.size();
    file.close();
    
    SPIBusLock::deselectAll();
    
    if (fileSize > Config::Storage::MAX_LOG_FILE_SIZE) {
        LOG_INFO_CODE(ErrorCode::NONE, "DataLogger", 
                     "Fichier log plein (%d bytes), rotation", fileSize);
        rotateLogFiles();
    }
    
    return true;
}
bool DataLogger::rotateLogFiles() {
    //  verrou SPI
    SPIBusLock::Guard lock(pdMS_TO_TICKS(200));
    if (!lock.locked()) {
        return false;
    }
    
    SPIBusLock::selectSD();
    
    currentLogNumber = (currentLogNumber + 1) % Config::Storage::MAX_LOG_FILES;
    
    // Supprimer l'ancien fichier s'il existe
    String filename = getCurrentLogFilename();
    if (SD.exists(filename)) {
        SD.remove(filename);
        LOG_INFO_CODE(ErrorCode::NONE, "DataLogger", 
                     "Fichier supprimé : %s", filename.c_str());
    }
    
    SPIBusLock::deselectAll();
    
    return createNewLogFile();
}
bool DataLogger::createNewLogFile() {
    //  verrou SPI
    SPIBusLock::Guard lock(pdMS_TO_TICKS(200));
    if (!lock.locked()) {
        LOG_ERROR_CODE(ErrorCode::SD_WRITE_FAIL, "DataLogger", 
                      "Impossible de verrouiller le bus SPI");
        return false;
    }
    
    SPIBusLock::selectSD();
    
    File file = SD.open(getCurrentLogFilename(), FILE_WRITE);
    if (!file) {
        LOG_ERROR_CODE(ErrorCode::SD_WRITE_FAIL, "DataLogger", 
                      "Impossible de créer nouveau fichier log");
        SPIBusLock::deselectAll();
        return false;
    }
    
    // En-tête du fichier
    StaticJsonDocument<256> doc;
    doc["created"] = millis();
    doc["version"] = "1.0";
    doc["device"] = "Weather Station Pro";
    
    serializeJson(doc, file);
    file.println();
    file.close();
    
    SPIBusLock::deselectAll();
    
    LOG_INFO_CODE(ErrorCode::NONE, "DataLogger", 
                 "Nouveau fichier créé : %s", getCurrentLogFilename().c_str());
    return true;
}
bool DataLogger::archiveOldLogs() {
    // Vérifier l'espace total utilisé
    size_t totalSize = 0;
    auto files = getLogFiles();
    
    for (const auto& filename : files) {
        File f = SD.open(filename);
        if (f) {
            totalSize += f.size();
            f.close();
        }
    }
    
    // Si > 10 MB, supprimer les plus vieux
    const size_t MAX_TOTAL_SIZE = 10 * 1024 * 1024;  // 10 MB
    
    if (totalSize > MAX_TOTAL_SIZE) {
        LOG_WARNING_CODE(ErrorCode::NONE, "DataLogger", 
                        "Espace log dépassé (%d bytes), nettoyage", totalSize);
        
        // Supprimer les fichiers un par un jusqu'à libérer de l'espace
        for (const auto& filename : files) {
            if (totalSize <= MAX_TOTAL_SIZE) break;
            
            File f = SD.open(filename);
            if (f) {
                size_t size = f.size();
                f.close();
                
                SD.remove(filename);
                totalSize -= size;
                
                LOG_INFO_CODE(ErrorCode::NONE, "DataLogger", 
                             "Fichier supprimé : %s (gain: %d bytes)", 
                             filename.c_str(), size);
            }
        }
    }
    
    return true;
}

String DataLogger::getCurrentLogFilename() const {
    return getLogFilename(currentLogNumber);
}

String DataLogger::getLogFilename(int number) const {
    char filename[32];
    snprintf(filename, sizeof(filename), "/log_%03d.txt", number);
    return String(filename);
}

size_t DataLogger::getLogFileSize() const {
    if (!sdReady) return 0;
    
    File file = SD.open(getCurrentLogFilename(), FILE_READ);
    if (!file) return 0;
    
    size_t size = file.size();
    file.close();
    return size;
}

std::vector<String> DataLogger::getLogFiles() const {
    std::vector<String> files;
    
    for (int i = 0; i < Config::Storage::MAX_LOG_FILES; i++) {
        String filename = getLogFilename(i);
        if (SD.exists(filename)) {
            files.push_back(filename);
        }
    }
    
    return files;
}

const char* DataLogger::logTypeToString(LogType type) const {
    switch (type) {
        case LogType::SENSOR_DATA:    return "SENSOR";
        case LogType::SYSTEM_EVENT:   return "SYSTEM";
        case LogType::ERROR_LOG:      return "ERROR";
        case LogType::USER_ACTION:    return "USER";
        case LogType::CONTROL_ACTION: return "CONTROL";
        case LogType::RTC_SYNC:       return "RTC_SYNC";
        default:                      return "UNKNOWN";
    }
}