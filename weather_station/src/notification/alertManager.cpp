// src/alert_manager.cpp
#include "../notification/alertManager.hpp"

// ═══════════════════════════════════════════════════════
//  AlertManager — Système d'Alertes Intelligent
// ═══════════════════════════════════════════════════════

AlertManager::AlertManager()
    : _log_head(0), _log_count(0) {
    // Seuils par défaut
    _thresholds.temp_high       = ALERT_TEMP_HIGH;
    _thresholds.temp_low        = ALERT_TEMP_LOW;
    _thresholds.temp_frost      = Config::Alerts::TEMP_FROST;
    _thresholds.humidity_high   = ALERT_HUMIDITY_HIGH;
    _thresholds.humidity_low    = ALERT_HUMIDITY_LOW;
    _thresholds.pressure_low    = Config::Alerts::PRESS_LOW;
    _thresholds.pressure_drop_1h = ALERT_PRESSURE_DROP;
    _thresholds.heat_index_high = Config::Alerts::HEAT_INDEX;
    _thresholds.lux_high        = Config::Alerts::LUX_HIGH;

    memset(&_current, 0, sizeof(Alert_t));
    memset(_log, 0, sizeof(_log));
    memset(_last_trigger, 0, sizeof(_last_trigger));
}

void AlertManager::setThresholds(const AlertThresholds_t &thresholds) {
    _thresholds = thresholds;
    Serial.println("[ALERT] Seuils mis à jour");
}

bool AlertManager::isCooldownActive(AlertType_t type) {
    if (type >= ALERT_TYPE_COUNT) return true;
    unsigned long now = millis();
    return (now - _last_trigger[type]) < Config::Alerts::COOLDOWN_MS ;
}

void AlertManager::triggerAlert(AlertType_t type, AlertSeverity_t severity,
                                const char* message) {
    if (isCooldownActive(type)) return;

    _current.type      = type;
    _current.severity  = severity;
    _current.timestamp = millis();
    _current.active    = true;
    strncpy(_current.message, message, sizeof(_current.message) - 1);

    _last_trigger[type] = millis();

    addToLog(_current);

    // Log série
    const char* sev_str = (severity == SEVERITY_CRITICAL) ? "🔴 CRITIQUE" :
                          (severity == SEVERITY_WARNING)  ? "⚠️  ATTENTION" :
                                                           "ℹ️  INFO";
  LOG_INFO_CODE(ErrorCode::ALERT_TRIGGERED, "AlertManager", "Alerte déclenchée : [%s] %s", sev_str, message);
}

void AlertManager::addToLog(const Alert_t &alert) {
    _log[_log_head] = alert;
    _log_head = (_log_head + 1) % ALERT_LOG_SIZE;
    if (_log_count < ALERT_LOG_SIZE) _log_count++;
}

Alert_t AlertManager::getAlertLog(uint8_t index) const {
    Alert_t empty;
    memset(&empty, 0, sizeof(Alert_t));
    if (index >= _log_count) return empty;
    uint16_t idx = (_log_head - 1 - index + ALERT_LOG_SIZE) % ALERT_LOG_SIZE;
    return _log[idx];
}

// ─── VÉRIFICATION COMPLÈTE ───
void AlertManager::check(const WeatherData_t &raw, const AdvancedData_t &adv,
                          const Forecast_t &forecast) {
    // Reset alerte courante
    _current.active = false;

    // ─── A10 : Capteur défaillant (priorité max) ───
    if (!raw.bme280_ok && !raw.bh1750_ok) {
        triggerAlert(ALERT_SENSOR_FAILURE, SEVERITY_CRITICAL,
                     "Capteurs defaillants!");
        return;
    }

    if (raw.bme280_ok) {
        float T = raw.temperature;
        float H = raw.humidity;
        float P = raw.pressure;

        // ─── A01 : Température haute ───
        if (T > _thresholds.temp_high) {
            char msg[50];
            snprintf(msg, sizeof(msg), "T elevee: %.1f C (>%.0f)", T, _thresholds.temp_high);
            triggerAlert(ALERT_TEMP_HIGH, SEVERITY_CRITICAL, msg);
        }

        // ─── A02 : Température basse ───
        if (T < _thresholds.temp_low) {
            char msg[50];
            snprintf(msg, sizeof(msg), "T basse: %.1f C (<%.0f)", T, _thresholds.temp_low);
            triggerAlert(ALERT_TEMP_LOW, SEVERITY_CRITICAL, msg);
        }

        // ─── A03 : Risque de gel ───
        if (T < _thresholds.temp_frost && T >= _thresholds.temp_low && H > 90.0f) {
            triggerAlert(ALERT_FROST_RISK, SEVERITY_WARNING,
                         "Risque gel/givre!");
        }

        // ─── A04 : Humidité élevée ───
        if (H > _thresholds.humidity_high) {
            char msg[50];
            snprintf(msg, sizeof(msg), "Humidite: %.1f%% (>%.0f%%)", H, _thresholds.humidity_high);
            triggerAlert(ALERT_HUMIDITY_HIGH, SEVERITY_WARNING, msg);
        }

        // ─── A05 : Air trop sec ───
        if (H < _thresholds.humidity_low) {
            char msg[50];
            snprintf(msg, sizeof(msg), "Air sec: %.1f%% (<%.0f%%)", H, _thresholds.humidity_low);
            triggerAlert(ALERT_HUMIDITY_LOW, SEVERITY_WARNING, msg);
        }

        // ─── A06 : Risque de tempête ───
        if (P < _thresholds.pressure_low) {
            char msg[50];
            snprintf(msg, sizeof(msg), "P basse: %.1f hPa", P);
            triggerAlert(ALERT_STORM_RISK, SEVERITY_CRITICAL, msg);
        }

        // ─── A07 : Chute de pression rapide ───
        if (forecast.valid && forecast.delta_pressure_1h < -_thresholds.pressure_drop_1h) {
            char msg[50];
            snprintf(msg, sizeof(msg), "Chute P: %+.1f hPa/h", forecast.delta_pressure_1h);
            triggerAlert(ALERT_PRESSURE_DROP, SEVERITY_CRITICAL, msg);
        }

        // ─── A08 : Inconfort thermique ───
        if (adv.valid && adv.heat_index > _thresholds.heat_index_high) {
            char msg[50];
            snprintf(msg, sizeof(msg), "Chaleur ressentie: %.1f C", adv.heat_index);
            triggerAlert(ALERT_HEAT_DISCOMFORT, SEVERITY_WARNING, msg);
        }

        // ─── A12 : Point de rosée proche (condensation) ───
        if (adv.valid && (T - adv.dew_point) < 2.0f && (T - adv.dew_point) > 0.0f) {
            triggerAlert(ALERT_DEW_POINT_CLOSE, SEVERITY_WARNING,
                         "Condensation imminente!");
        }
    }

    // ─── A09 : Luminosité excessive ───
    if (raw.bh1750_ok && raw.light_lux > _thresholds.lux_high) {
        triggerAlert(ALERT_LUX_EXCESSIVE, SEVERITY_INFO,
                     "Luminosite tres forte");
    }
}

bool AlertManager::hasActiveAlert() const {
    return _current.active;
}

bool AlertManager::hasNewAlert() {
    return _current.active;
}

void AlertManager::clearCurrent() {
    _current.active = false;
}

void AlertManager::clearAll() {
    clearCurrent();
    _log_count = 0;
    _log_head = 0;
}