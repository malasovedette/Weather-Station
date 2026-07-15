#ifndef __SENSORS_MANAGER_HPP__
#define  __SENSORS_MANAGER_HPP__

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <BH1750.h>
#include "../src/debug/errorManager/errorManager.hpp"
#include "config.h"
#include "../src/algorithm/data_type.h"


class SensorManager {
public:
    SensorManager();
 // Initialisation
   bool begin();

    // ─── Interface de Lecture (Utilisée par le Controller) ───
    void update();
    WeatherData_t getWeatherData() const;

    // ─── Méthodes de lecture interne ───
    bool readAll(WeatherData_t &data);
    bool readBME280(WeatherData_t &data);
    bool readBH1750(WeatherData_t &data);
    void applyCalibration(WeatherData_t &data);
    void applyMovingAverage(WeatherData_t &data);
    void setCalibrationOffsets(float temp_offset, float humidity_offset, float pressure_offset);

    bool isBME280OK() const ;
    bool isBH1750OK() const ;
     uint16_t getErrorCount() const ;
private:
    Adafruit_BME280 bme280;
    BH1750 bh1750;
    bool _bme280_ok;
    bool _bh1750_ok;
    uint16_t _error_count ;
    uint8_t  _retry_count;
       float   _temp_buf[Config::Sensors::MOVING_AVG_SIZE];
    float   _hum_buf[Config::Sensors::MOVING_AVG_SIZE];
    float   _pres_buf[Config::Sensors::MOVING_AVG_SIZE];
    float   _lux_buf[Config::Sensors::MOVING_AVG_SIZE];
    uint8_t _avg_idx;
    float _temp_offset;
    float _humidity_offset;
    float _pressure_offset;

    WeatherData_t _currentData; // Stockage interne de la dernière lecture

    bool    _avg_filled;
    bool scanI2C(uint8_t address);
    float calcAverage(float* buf, uint8_t count);
    bool validateBME280(float t, float h, float p);
    bool validateBH1750(float lux);
    bool retryRead(bool (*readFunc)(void*), void* context, uint8_t maxRetries);
    
};



#endif
