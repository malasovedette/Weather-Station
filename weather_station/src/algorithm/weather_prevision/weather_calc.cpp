#include "../src/algorithm/weather_prevision/weather_calc.hpp"
/**
 * @brief 
 * 
 * @file weather_calc.cpp
 * 
 */
WeatherCalculator::WeatherCalculator()
    : _accumulated_dli(0.0f), _lux_integral(0.0f) 
    ,
      _last_pressure(1013.25f) {}

// ─────────── BASE ───────────
float WeatherCalculator::calcAlpha(float tempC, float humidity) {
    // Eviter log(0) ou négatif
    if (humidity <= 0.0f) return NAN;
    return (MAGNUS_A * tempC) / (MAGNUS_B + tempC) + log(humidity / 100.0f);
}

float WeatherCalculator::calcDewPoint(float tempC, float humidity) {
    // Utilise la formule de Magnus-Tetens
    float alpha = calcAlpha(tempC, humidity);
    return (MAGNUS_B * alpha) / (MAGNUS_A - alpha);
}

float WeatherCalculator::calcHeatIndex(float tempC, float humidity) {
    // Utilise la formule de la NOAA (approximative)
    if (tempC < 27.0f) return tempC;

    float T = celsiusToFahrenheit(tempC);
    float RH = humidity;

    float HI = -42.379f + 2.04901523f*T + 10.14333127f*RH
             - 0.22475541f*T*RH - 0.00683783f*T*T
             - 0.05481717f*RH*RH + 0.00122874f*T*T*RH
             + 0.00085282f*T*RH*RH - 0.00000199f*T*T*RH*RH;

    return fahrenheitToCelsius(HI);
}

float WeatherCalculator::calcHumidex(float tempC, float humidity) {
    // Utilise la formule de humidex (canadienne)
    float dew = calcDewPoint(tempC, humidity);
    float e = 6.11f * exp(5417.7530f * ((1 / 273.16f) - (1 / (273.15f + dew))));
    return tempC + 0.5555f * (e - 10.0f);
}

float WeatherCalculator::calcAltitude(float pressure, float seaLevel) {
    // Utilise la formule barométrique standard
    return 44330.0f * (1.0f - pow(pressure / seaLevel, 0.1903f));
}

float WeatherCalculator::calcAbsoluteHumidity(float tempC, float humidity) {
    // Utilise la formule de l'humidité absolue
    float num = 6.112f * exp((17.67f * tempC) / (tempC + 243.5f)) * humidity * 2.1674f;
    return num / (273.15f + tempC);
}

float WeatherCalculator::calcSeaLevelPressure(float pressure, float altitude) {
    // Utilise la formule de correction de pression au niveau de la mer
    float base = 1.0f - (0.0065f * altitude) / (273.15f + 20.0f);
    return pressure * pow(base, -5.257f);
}

float WeatherCalculator::calcAirDensity(float pressure, float tempC, float humidity) {
    float T = celsiusToKelvin(tempC);
    float P = pressure * 100.0f;

    float Ps = 611.21f * exp((18.678f - tempC / 234.5f) * (tempC / (257.14f + tempC)));
    float Pv = (humidity / 100.0f) * Ps;
    float Pd = P - Pv;

    return (Pd / (R_DRY_AIR * T)) + (Pv / (R_VAPOR * T));
}

// ─────────── LUMIÈRE ───────────
void WeatherCalculator::addLuxSample(float lux, unsigned long deltaMs) {
    float seconds = deltaMs / 1000.0f;
    _lux_integral += lux * 0.0185f * seconds;
    _accumulated_dli = _lux_integral / 1000000.0f;
}

void WeatherCalculator::resetDLI() {
    _accumulated_dli = 0;
    _lux_integral = 0;
}

float WeatherCalculator::calcDLI(float luxAvg, float hours) {
    return luxAvg * 0.0185f * hours * 3600.0f / 1000000.0f;
}

float WeatherCalculator::calcUVIndex(float lux) {
    return constrain(lux / 10000.0f, 0.0f, 11.0f);
}

// ─────────── ENVIRONNEMENT ───────────
float WeatherCalculator::calcWindChill(float tempC, float wind) {
    if (tempC > 10.0f) return tempC;
    return 13.12f + 0.6215f*tempC - 11.37f*pow(wind,0.16f) + 0.3965f*tempC*pow(wind,0.16f);
}

bool WeatherCalculator::calcCondensationRisk(float t, float dp) {
    return (t - dp) < 2.0f;
}

int8_t WeatherCalculator::calcPressureTrend(float cur, float prev) {
    float d = cur - prev;
    if (d > 1.5f) return 1;
    if (d < -1.5f) return -1;
    return 0;
}

uint8_t WeatherCalculator::calcRainProbability(float h, float p, float t) {
    uint8_t prob = 0;
    if (h > 80) prob += 40;
    if (p < 1000) prob += 30;
    if (t < 20) prob += 10;
    return constrain(prob, 0, 100);
}

// ─────────── CONFORT ───────────
uint8_t WeatherCalculator::calcThermalComfort(float t) {
    return constrain(100 - fabs(t - 22.0f)*8, 0, 100);
}

uint8_t WeatherCalculator::calcHumidityComfort(float h) {
    float diff = fabs(h - 50);
    return constrain(100 - (diff > 10 ? (diff - 10)*4 : 0), 0, 100);
}

uint8_t WeatherCalculator::calcLightComfort(float lux) {
    return constrain(100 * exp(-(lux-400)*(lux-400)/(2*300*300)), 0, 100);
}

uint8_t WeatherCalculator::calcComfortIndex(float t,float h,float l) {
    return (calcThermalComfort(t)*0.4f +
            calcHumidityComfort(h)*0.35f +
            calcLightComfort(l)*0.25f);
}

uint8_t WeatherCalculator::calcWeatherScore(float t,float h,float p,float l){
    uint8_t s=100;
    if(t<0||t>35)s-=20;
    if(h>85)s-=15;
    if(p<980)s-=20;
    if(l<100)s-=10;
    return constrain(s,0,100);
}

// ─────────── MAIN ───────────
void WeatherCalculator::calculateAll(const WeatherData_t &raw, AdvancedData_t &adv) {

    memset(&adv, 0, sizeof(adv));
    adv.valid = false;

    if (!raw.bme280_ok) return;

    float T = raw.temperature;
    float H = raw.humidity;
    float P = raw.pressure;
    float L = raw.bh1750_ok ? raw.light_lux : 0;


    adv.dew_point = calcDewPoint(T,H);
    adv.heat_index = calcHeatIndex(T,H);
    adv.humidex = calcHumidex(T,H);

    adv.sea_level_pressure = calcSeaLevelPressure(P, Config::Sensors::STATION_ALTITUDE_M);
    adv.altitude = calcAltitude(P, STD_PRESSURE);

    adv.abs_humidity = calcAbsoluteHumidity(T,H);
    adv.air_density = calcAirDensity(P,T,H);

    adv.dli = getCurrentDLI();
    adv.uv_index = calcUVIndex(L);

    adv.condensation_risk = calcCondensationRisk(T, adv.dew_point);
   adv.pressure_trend = calcPressureTrend(P, _last_pressure);

    adv.rain_probability = calcRainProbability(H,P,T);

    adv.comfort_thermal = calcThermalComfort(T);
    adv.comfort_humidity = calcHumidityComfort(H);
    adv.comfort_light = calcLightComfort(L);
    adv.comfort_index = calcComfortIndex(T,H,L);

    adv.weather_score = calcWeatherScore(T,H,P,L);

   _last_pressure = P;
    adv.valid = true;
}