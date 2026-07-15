#ifndef __MODEL_HPP__
#define __MODEL_HPP__

#include <Arduino.h>
#include "config.h"
#include "../src/algorithm/data_type.h"
#include "../src/debug/errorManager/errorManager.hpp"

// ═══════════════════════════════════════════════════════
//  WeatherModel — Couche Modèle (Gestion des Données)
//  Responsabilités :
//  - Acquisition des données capteurs
//  - Stockage des données partagées
//  - État du système (Données uniquement)
// ═══════════════════════════════════════════════════════

class WeatherModel {
public:
    WeatherModel();
    ~WeatherModel();
    
    // ─── Initialisation ───
    bool begin();
 
    // ─── Accès aux Données (Thread-Safe) ───
    WeatherData_t getWeatherData() const;
    void setWeatherData(const WeatherData_t& data);

    AdvancedData_t getAdvancedData() const;
    void setAdvancedData(const AdvancedData_t& data);

    Forecast_t getForecast() const;
    void setForecast(const Forecast_t& data);

    Alert_t getCurrentAlert() const;
    void setCurrentAlert(const Alert_t& alert);

    SystemStatus_t getSystemStatus() const;
    void setSystemStatus(const SystemStatus_t& status);
    
    // ─── Statistiques ───
    uint32_t getSensorCycles() const;
    uint32_t getComputeCycles() const ;
    size_t getErrorCount() const;
    
    // ─── Configuration ───
    void setAlertThresholds(const AlertThresholds_t &thresholds);
    AlertThresholds_t getAlertThresholds() const;
    
private:
    // ─── Données Partagées ───
    WeatherData_t   _weatherData;
    AdvancedData_t  _advancedData;
    Forecast_t      _forecastData;
    SystemStatus_t  _systemStatus;
    Alert_t         _currentAlert;
    AlertThresholds_t _alertThresholds;

    // ─── Compteurs ───
    uint32_t _sensorCycles;
    uint32_t _computeCycles;
};

#endif // __WEATHER_MODEL_HPP__