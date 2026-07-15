#ifndef WEATHER_CALC_H
#define WEATHER_CALC_H
/**
 * @file weather_calc.hpp
 * @author Randriantsialonina Tody pascal (todypascal@gmail.com)
 * @brief 
 * @version 0.1
 * @date 2026-04-03
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#include <Arduino.h>
#include <cmath>
#include "../src/algorithm/data_type.h"
#include"config.h"
/*
 * @brief Classe pour le calcul des paramètres météorologiques
 */
class WeatherCalculator {
public:
    WeatherCalculator();

    // Calcul principal
    void calculateAll(const WeatherData_t &raw, AdvancedData_t &adv);

    // Calculs principaux
    float calcDewPoint(float tempC, float humidity);
    float calcHeatIndex(float tempC, float humidity);
    float calcHumidex(float tempC, float humidity);
    float calcAltitude(float pressureHPa, float seaLevelHPa);
    float calcAbsoluteHumidity(float tempC, float humidity);
    float calcAirDensity(float pressureHPa, float tempC, float humidity);
    float calcSeaLevelPressure(float pressureHPa, float altitudeM);
    float calcDLI(float luxAverage, float hoursOfLight);
    float calcUVIndex(float lux);
    float calcWindChill(float tempC, float windSpeedKmh);

    // Indices
    uint8_t calcComfortIndex(float tempC, float humidity, float lux);
    uint8_t calcThermalComfort(float tempC);
    uint8_t calcHumidityComfort(float humidity);
    uint8_t calcLightComfort(float lux);
    uint8_t calcRainProbability(float humidity, float pressure, float tempC);
    uint8_t calcWeatherScore(float temp, float humidity, float pressure, float lux);

    int8_t calcPressureTrend(float current, float previous);
    bool calcCondensationRisk(float tempC, float dewPoint);

    // DLI accumulation
    void addLuxSample(float lux, unsigned long deltaMs);
    void resetDLI();
    float getCurrentDLI() const { return _accumulated_dli; }

private:
    static constexpr float MAGNUS_A = 17.27f;
    static constexpr float MAGNUS_B = 237.7f;
    static constexpr float R_DRY_AIR = 287.058f;
    static constexpr float R_VAPOR = 461.495f;
    static constexpr float STD_PRESSURE = 1013.25f;

    float _accumulated_dli;
    float _lux_integral;
    float _last_pressure;

    float calcAlpha(float tempC, float humidity);
    float celsiusToKelvin(float tempC) { return tempC + 273.15f; }
    float celsiusToFahrenheit(float tempC) { return tempC * 1.8f + 32.0f; }
    float fahrenheitToCelsius(float tempF) { return (tempF - 32.0f) / 1.8f; }
};

#endif