// src/alert_manager.h
#ifndef ALERT_MANAGER_H
#define ALERT_MANAGER_H

#include <Arduino.h>
#include "../algorithm/data_type.h"
#include "../debug/errorManager/errorManager.hpp"
#include "config.h"

#define ALERT_LOG_SIZE 10

class AlertManager {
public:
    AlertManager();

    void setThresholds(const AlertThresholds_t &thresholds);
    AlertThresholds_t getThresholds() const { return _thresholds; }

    // Vérification complète (appelée à chaque cycle)
    void check(const WeatherData_t &raw, const AdvancedData_t &adv,
               const Forecast_t &forecast);

    // Accès aux alertes
    bool hasActiveAlert() const;
    bool hasNewAlert();
    Alert_t getCurrentAlert() const { return _current; }
    Alert_t getAlertLog(uint8_t index) const;
    uint8_t getAlertLogCount() const { return _log_count; }

    // Gestion
    void clearCurrent();
    void clearAll();

private:
    AlertThresholds_t _thresholds;
    Alert_t _current;
    Alert_t _log[ALERT_LOG_SIZE];
    uint8_t _log_head;
    uint8_t _log_count;

    // Cooldown par type d'alerte
    unsigned long _last_trigger[ALERT_TYPE_COUNT];

    // Méthodes internes
    void triggerAlert(AlertType_t type, AlertSeverity_t severity,
                      const char* message);
    bool isCooldownActive(AlertType_t type);
    void addToLog(const Alert_t &alert);
};

#endif // ALERT_MANAGER_H