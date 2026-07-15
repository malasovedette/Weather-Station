#ifndef __DATA_LOGGER_HPP__
#define __DATA_LOGGER_HPP__

#include <Arduino.h>
#include <SD.h>
#include <vector>
#include <ArduinoJson.h>
#include "config.h"
#include "../src/debug/errorManager/errorManager.hpp"
#include"../src/hardWare/spi/spiBusLock.hpp"

// ═══════════════════════════════════════════════════════
//  DataLogger — Stockage de Logs sur Carte SD
//  - Buffer avec rotation automatique
//  - JSON structuré
//  - Retry automatique en cas d'erreur SD
// ═══════════════════════════════════════════════════════

enum class LogType {
    SENSOR_DATA,
    SYSTEM_EVENT,
    ERROR_LOG,
    USER_ACTION,
    CONTROL_ACTION,
    RTC_SYNC
};

struct LogEntry {
    LogType type;
    unsigned long timestamp;
    StaticJsonDocument<256> data; 
};

class DataLogger {
public:
    DataLogger();
    bool begin();
    
    // Méthodes de logging
    void logSensorData(float temp, float humAir, float humSoil, float pressure, 
                       int luminosity, int battery);
    void logSystemEvent(const String& event, const StaticJsonDocument<256>& details = StaticJsonDocument<256>());
    void logError(const ErrorInfo& error);
    void logUserAction(const String& action, const StaticJsonDocument<256>& params = StaticJsonDocument<256>());
    void logControlAction(const String& action, float value);
    
    // Gestion des fichiers
    bool rotateLogFiles();
    bool archiveOldLogs();
    size_t getLogFileSize() const;
    std::vector<String> getLogFiles() const;
    
    // Gestion du buffer
    void flushBuffer();
    bool isBufferFull() const { return buffer.size() >= Config::Storage::LOG_BUFFER_SIZE; }
    
    // Statistiques
    unsigned long getTotalLogsWritten() const { return totalLogsWritten; }
    unsigned long getLastFlushTime() const { return lastFlushTime; }
    bool isSDReady() const { return sdReady; }
    
private:
    bool sdReady = false;
    std::vector<LogEntry> buffer;
    unsigned long lastFlushTime = 0;
    unsigned long totalLogsWritten = 0;
    int currentLogNumber = 0;
    
    // Méthodes internes
    String getCurrentLogFilename() const;
    String getLogFilename(int number) const;
    bool writeLogEntry(const LogEntry& entry);
    bool createNewLogFile();
    bool checkAndRotate();
    void checkAndRetrySD();
    const char* logTypeToString(LogType type) const;
};

#endif // __DATA_LOGGER_HPP__