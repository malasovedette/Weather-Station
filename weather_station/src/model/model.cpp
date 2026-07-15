#include "../model/model.hpp"

// ═══════════════════════════════════════════════════════
//  WeatherModel — Implémentation
// ═══════════════════════════════════════════════════════

WeatherModel::WeatherModel():
    _sensorCycles(0),
    _computeCycles(0) {
    memset(&_weatherData,  0, sizeof(WeatherData_t));
    memset(&_advancedData, 0, sizeof(AdvancedData_t));
    memset(&_forecastData, 0, sizeof(Forecast_t));
    memset(&_systemStatus, 0, sizeof(SystemStatus_t));
    memset(&_currentAlert, 0, sizeof(Alert_t));
    _alertThresholds.temp_high = Config::Alerts::TEMP_HIGH;
    _alertThresholds.temp_low = Config::Alerts::TEMP_LOW;
    _alertThresholds.temp_frost = Config::Alerts::TEMP_FROST;
    _alertThresholds.humidity_high = Config::Alerts::HUM_HIGH;
    _alertThresholds.humidity_low = Config::Alerts::HUM_LOW;
    _alertThresholds.pressure_low = Config::Alerts::PRESS_LOW;
    _alertThresholds.pressure_drop_1h = Config::Alerts::PRESS_DROP;
    _alertThresholds.heat_index_high = Config::Alerts::HEAT_INDEX;
    _alertThresholds.lux_high = Config::Alerts::LUX_HIGH;
}

WeatherModel::~WeatherModel() {}

bool WeatherModel::begin() {
    LOG_INFO_CODE(ErrorCode::NONE, "WeatherModel", "Modèle de données initialisé");
    return true;
}

// ─── Accès Thread-Safe aux Données ───
WeatherData_t WeatherModel::getWeatherData() const {
    return _weatherData;
}

void WeatherModel::setWeatherData(const WeatherData_t& data) {
    _weatherData = data;
    _sensorCycles++;
}

AdvancedData_t WeatherModel::getAdvancedData() const {
    return _advancedData;
}

void WeatherModel::setAdvancedData(const AdvancedData_t& data) {
    _advancedData = data;
    _computeCycles++;
}

Forecast_t WeatherModel::getForecast() const {
    return _forecastData;
}

void WeatherModel::setForecast(const Forecast_t& data) {
    _forecastData = data;
}

Alert_t WeatherModel::getCurrentAlert() const {
    return _currentAlert;
}

void WeatherModel::setCurrentAlert(const Alert_t& alert) {
    _currentAlert = alert;
}

SystemStatus_t WeatherModel::getSystemStatus() const {
    return _systemStatus;
}

void WeatherModel::setSystemStatus(const SystemStatus_t& status) {
    _systemStatus = status;
}

void WeatherModel::setAlertThresholds(const AlertThresholds_t &thresholds) {
    _alertThresholds = thresholds;
}

AlertThresholds_t WeatherModel::getAlertThresholds() const {
    return _alertThresholds;
}

size_t WeatherModel::getErrorCount() const {
    return ErrorManager::getInstance().getErrorCount();
}
uint32_t WeatherModel::getComputeCycles() const { return _computeCycles; }
uint32_t WeatherModel::getSensorCycles() const { return _sensorCycles; }
