#include "../src/hardWare/sensorManager/sensorManager.hpp"

SensorManager::SensorManager()
    : _bme280_ok(false),
      _bh1750_ok(false),
      _error_count(0),
      _retry_count(3),
      _avg_idx(0),
      _temp_offset(0.0f),
      _humidity_offset(0.0f),
      _pressure_offset(0.0f),
      _avg_filled(false) {
    memset(_temp_buf, 0, sizeof(_temp_buf));
    memset(_hum_buf,  0, sizeof(_hum_buf));
    memset(_pres_buf, 0, sizeof(_pres_buf));
    memset(_lux_buf,  0, sizeof(_lux_buf));
    memset(&_currentData, 0, sizeof(WeatherData_t));
}

bool SensorManager::scanI2C(uint8_t address) {
    Wire.beginTransmission(address);
    return (Wire.endTransmission() == 0);
}

void SensorManager::update() {
    static uint32_t lastRead = 0;

    if (millis() - lastRead >= Config::Timing::SENSOR_READ_MS) {
        lastRead = millis();
        readAll(_currentData);
    }

}

WeatherData_t SensorManager::getWeatherData() const {
    return _currentData;
}

bool SensorManager::begin() {
    Wire.begin(Config::Pins::I2C_SDA, Config::Pins::I2C_SCL);
    Wire.setClock(Config::Sensors::I2C_CLOCK_HZ);
   LOG_INFO_CODE(ErrorCode:: NONE,"SensorManager", "Initialisation des capteurs...");

    // ─── BME280 ───
   _bme280_ok = bme280.begin(Config::Sensors::BME280_ADDR_PRIMARY) || bme280.begin(Config::Sensors::BME280_ADDR_SECONDARY);
   if (_bme280_ok) {
      
        LOG_INFO_CODE(ErrorCode::SENSOR_BME280_OK,"SensorManager", "BME280 trouvé");
        bme280.setSampling(Adafruit_BME280::MODE_NORMAL,
                       Adafruit_BME280::SAMPLING_X2,
                       Adafruit_BME280::SAMPLING_X2,
                       Adafruit_BME280::SAMPLING_X2,
                       Adafruit_BME280::FILTER_X4,
                       Adafruit_BME280::STANDBY_MS_500);
    } else {
        LOG_ERROR_CODE(ErrorCode::SENSOR_BME280_FAIL, "SensorManager", "BME280 non trouvé!");
    }
    

    // ─── BH1750 ───
    _bh1750_ok = bh1750.begin(BH1750::CONTINUOUS_LOW_RES_MODE);
    if (_bh1750_ok) {
        LOG_INFO_CODE(ErrorCode::SENSOR_BH1750_OK,"SensorManager", "BH1750 trouvé");
    } else {
        LOG_ERROR_CODE(ErrorCode::SENSOR_BH1750_FAIL, "SensorManager", "BH1750 non trouvé");
    }

    uint8_t ok_count = (_bme280_ok ? 1 : 0) + (_bh1750_ok ? 1 : 0) ;

    return (ok_count > 0);
}
bool SensorManager::validateBME280(float t, float h, float p) {
    if (isnan(t) || isnan(h) || isnan(p)) return false;
    if (t < -40.0f || t > 85.0f)   return false;
    if (h < 0.0f   || h > 100.0f)  return false;
    if (p < 300.0f || p > 1100.0f) return false;
    return true;
}
bool SensorManager::validateBH1750(float lux) {
    return (!isnan(lux) && lux >= 0.0f && lux <= 65535.0f);
}
bool SensorManager::readBME280(WeatherData_t &data) {
    if (!_bme280_ok) {
        data.bme280_ok = false;
        return false;
    }

    float t = bme280.readTemperature();
    float h = bme280.readHumidity();
    float p = bme280.readPressure() / 100.0F;

    if (!validateBME280(t, h, p)) {
        // ─── Retry ───
        for (uint8_t retry = 0; retry < _retry_count; retry++) {
                LOG_WARNING_CODE(ErrorCode::SENSOR_BME280_FAIL, "SensorManager", "Lecture BME280 invalide, tentative de retry %d/%d", retry + 1, _retry_count);      
            t = bme280.readTemperature();
            h = bme280.readHumidity();
            p = bme280.readPressure() / 100.0F;

            if (validateBME280(t, h, p)) break;
        }

        if (!validateBME280(t, h, p)) {
           
            _error_count++;
            data.bme280_ok = false;
            return false;
        }
    }

    data.temperature = t;
    data.humidity    = h;
    data.pressure    = p;
    data.bme280_ok   = true;
    return true;
}
// ─── Lecture BH1750 ───
bool SensorManager::readBH1750(WeatherData_t &data) {
    if (!_bh1750_ok) {
        data.bh1750_ok = false;
        return false;
    }

    float lux = bh1750.readLightLevel();

    if (!validateBH1750(lux)) {
        for (uint8_t retry = 0; retry < _retry_count; retry++) {
            delay(50);
            lux = bh1750.readLightLevel();
            if (validateBH1750(lux)) break;
        }

        if (!validateBH1750(lux)) {
           LOG_WARNING_CODE(ErrorCode::SENSOR_BH1750_FAIL, "SensorManager", "Lecture BH1750 invalide après %d tentatives", _retry_count);
            _error_count++;
            data.bh1750_ok = false;
            return false;
        }
    }

    data.light_lux = lux;
    data.bh1750_ok = true;
    return true;
}


// ─── Calibration ───
void SensorManager::applyCalibration(WeatherData_t &data) {
    if (!data.bme280_ok) return;

    data.temperature += _temp_offset;
    data.humidity += _humidity_offset;
    data.pressure += _pressure_offset;

    // Clamp humidité
    data.humidity = constrain(data.humidity, 0.0f, 100.0f);
}

void SensorManager::setCalibrationOffsets(float temp_offset, float humidity_offset, float pressure_offset) {
    _temp_offset = temp_offset;
    _humidity_offset = humidity_offset;
    _pressure_offset = pressure_offset;
}

// ─── Moyenne Glissante ───
float SensorManager::calcAverage(float* buf, uint8_t count) {
    if (count == 0) return 0.0f;
    float sum = 0.0f;
    for (uint8_t i = 0; i < count; i++) {
        sum += buf[i];
    }
    return sum / (float)count;
}
void SensorManager::applyMovingAverage(WeatherData_t &data) {
    //
    if (data.bme280_ok) {
        _temp_buf[_avg_idx] = data.temperature;
        _hum_buf[_avg_idx]  = data.humidity;
        _pres_buf[_avg_idx] = data.pressure;
    }
    if (data.bh1750_ok) {
        _lux_buf[_avg_idx]  = data.light_lux;
    }

    _avg_idx++;
    if (_avg_idx >= Config::Sensors::MOVING_AVG_SIZE) {
        _avg_idx = 0;
        _avg_filled = true;
    }
//
    uint8_t count = _avg_filled ? Config::Sensors::MOVING_AVG_SIZE : _avg_idx;

    if (data.bme280_ok) {
        data.temperature = calcAverage(_temp_buf, count);
        data.humidity    = calcAverage(_hum_buf, count);
        data.pressure    = calcAverage(_pres_buf, count);
    }
    if (data.bh1750_ok) {
        data.light_lux   = calcAverage(_lux_buf, count);
    }
}
    bool SensorManager::readAll(WeatherData_t &data) {
        bool allOk = true;

        if (!readBME280(data)) allOk = false;
        if (!readBH1750(data)) allOk = false;

        if (!data.bme280_ok && !data.bh1750_ok) {
            LOG_ERROR_CODE(ErrorCode::SENSOR_ALL_FAIL, "SensorManager", "Échec de lecture de tous les capteurs");
        }

        // Calibration et filtrage
        applyCalibration(data);
        applyMovingAverage(data);

        data.timestamp = millis();

        return allOk;
    }
  // Statut
    bool SensorManager::isBME280OK()  const { 
        return _bme280_ok; 
    }
    bool SensorManager::isBH1750OK() const {
         return _bh1750_ok; 
        }
     uint16_t SensorManager:: getErrorCount() const { 
        return _error_count ; 
    }
