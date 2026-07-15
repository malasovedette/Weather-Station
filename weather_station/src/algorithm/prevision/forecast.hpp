// src/forecast.h
#ifndef FORECAST_H
#define FORECAST_H

#include <Arduino.h>
#include "../src/algorithm/data_type.h"
#include "config.h"
#include "../src/debug/errorManager/errorManager.hpp"

class ForecastEngine {
public:
    ForecastEngine();

    // Ajouter un point de pression à l'historique
    void addPressurePoint(float pressureHPa, unsigned long timestampMs);

    // Calculer la prévision
    void calculate(const WeatherData_t &raw, Forecast_t &forecast);

    // Accès à l'historique
    uint16_t getHistoryCount() const { return _count; }
    float getOldestPressure() const;
    float getNewestPressure() const;

    // Réinitialisation
    void reset();

private:
    // Buffer circulaire de pression (3h = 36 points à 5min)
    static const uint16_t MAX_HISTORY = Config::History::PRESSURE_3H;
    float         _pressure_history[Config::History::PRESSURE_3H];
    unsigned long _time_history[Config::History::PRESSURE_3H];
    uint16_t _head;
    uint16_t _count;

    // Calculs internes
    PressureTrend_t calcTrend(float deltaPressure3h);
    WeatherIcon_t   calcIcon(uint8_t score, float humidity, float tempC);
    uint8_t         calcConfidence();
    float           getPressureAtAge(unsigned long ageMs);
    const char*     trendToString(PressureTrend_t trend);
    const char*     iconToString(WeatherIcon_t icon);
};

#endif // FORECAST_H