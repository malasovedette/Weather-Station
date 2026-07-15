// src/forecast.cpp
#include "../src/algorithm/prevision/forecast.hpp"

// ═══════════════════════════════════════════════════════
//  ForecastEngine — Prévision Météo Locale
//  Basé sur l'algorithme Zambretti 
// ══════════════════════════════════════════════════

ForecastEngine::ForecastEngine()
    // Initialisation du buffer circulaire
    : _head(0), _count(0) {
    memset(_pressure_history, 0, sizeof(_pressure_history));
    memset(_time_history, 0, sizeof(_time_history));
}

void ForecastEngine::reset() {
    // Réinitialise l'historique de pression
    _head = 0;
    _count = 0;
    memset(_pressure_history, 0, sizeof(_pressure_history));
    memset(_time_history, 0, sizeof(_time_history));
}

// ─── Ajouter un point de pression ───
void ForecastEngine::addPressurePoint(float pressureHPa, unsigned long timestampMs) {
    _pressure_history[_head] = pressureHPa;
    _time_history[_head]     = timestampMs;

    _head = (_head + 1) % MAX_HISTORY;
    if (_count < MAX_HISTORY) _count++;
}

// ─── Obtenir la pression à un âge donné ───
float ForecastEngine::getPressureAtAge(unsigned long ageMs) {
    //
    if (_count == 0) return 0.0f;

    unsigned long now = millis();
    unsigned long targetTime = now - ageMs;

    // Chercher le point le plus proche dans le temps
    float closestPressure = 0.0f;
    unsigned long closestDiff = ULONG_MAX;

    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (_head - 1 - i + MAX_HISTORY) % MAX_HISTORY;
        unsigned long diff = (targetTime > _time_history[idx])
                            ? (targetTime - _time_history[idx])
                            : (_time_history[idx] - targetTime);

        if (diff < closestDiff) {
            closestDiff = diff;
            closestPressure = _pressure_history[idx];
        }
    }

    return closestPressure;
}

float ForecastEngine::getOldestPressure() const {
    if (_count == 0) return 0.0f;
    uint16_t idx = (_head - _count + MAX_HISTORY) % MAX_HISTORY;
    return _pressure_history[idx];
}

float ForecastEngine::getNewestPressure() const {
    if (_count == 0) return 0.0f;
    uint16_t idx = (_head - 1 + MAX_HISTORY) % MAX_HISTORY;
    return _pressure_history[idx];
}

// ─── Calculer la tendance ───
PressureTrend_t ForecastEngine::calcTrend(float deltaPressure3h) {
    if (deltaPressure3h > 2.0f)       return TREND_RISING_FAST;
    if (deltaPressure3h > 0.5f)       return TREND_RISING_SLOW;
    if (deltaPressure3h > -0.5f)      return TREND_STABLE;
    if (deltaPressure3h > -2.0f)      return TREND_FALLING_SLOW;
    return TREND_FALLING_FAST;
}

// ─── Calculer l'icône météo ───
WeatherIcon_t ForecastEngine::calcIcon(uint8_t score, float humidity, float tempC) {
    // Gel
    if (tempC < 2.0f && humidity > 90.0f) return ICON_FROST;

    if (score > 75)  return ICON_SUNNY;
    if (score > 60)  return ICON_PARTLY_CLOUDY;
    if (score > 45)  return ICON_CLOUDY;
    if (score > 30)  return ICON_OVERCAST;
    if (score > 15)  return ICON_RAINY;
    return ICON_STORMY;
}

// ─── Calculer la confiance ───
uint8_t ForecastEngine::calcConfidence() {
    // Base : 30%
    // +40% si on a 3h de données (36 points)
    // Proportionnel au nombre de points disponibles
    float base = 30.0f;
    float dataBonus = ((float)_count / (float)MAX_HISTORY) * 40.0f;
    float confidence = base + dataBonus;
    return (uint8_t)constrain(confidence, 0.0f, 95.0f);
}

const char* ForecastEngine::trendToString(PressureTrend_t trend) {
    switch (trend) {
        case TREND_RISING_FAST:  return "Hausse rapide";
        case TREND_RISING_SLOW:  return "Hausse lente";
        case TREND_STABLE:       return "Stable";
        case TREND_FALLING_SLOW: return "Baisse lente";
        case TREND_FALLING_FAST: return "Baisse rapide";
        default:                 return "Inconnu";
    }
}

const char* ForecastEngine::iconToString(WeatherIcon_t icon) {
    switch (icon) {
        case ICON_SUNNY:          return "Ensoleille";
        case ICON_PARTLY_CLOUDY:  return "Partiellement nuageux";
        case ICON_CLOUDY:         return "Nuageux";
        case ICON_OVERCAST:       return "Couvert";
        case ICON_RAINY:          return "Pluvieux";
        case ICON_STORMY:         return "Orageux";
        case ICON_FROST:          return "Gel/Givre";
        default:                  return "Inconnu";
    }
}

// ─── CALCUL PRINCIPAL DE LA PRÉVISION ───
// ═══════════════════════════════════════════════════════
//  CALCUL PRINCIPAL DE LA PRÉVISION
//  Algorithme Zambretti modifié avec validation robuste
// ═══════════════════════════════════════════════════════

void ForecastEngine::calculate(const WeatherData_t &raw, Forecast_t &forecast) {
    // ─── Initialisation ───
    memset(&forecast, 0, sizeof(Forecast_t));
    forecast.valid = false;

    // ─── Validation 1 : Capteur BME280 ───
    if (!raw.bme280_ok) {
        snprintf(forecast.text, sizeof(forecast.text), "Capteur indisponible");
        forecast.icon = ICON_UNKNOWN;
        forecast.confidence = 0;
        LOG_WARNING_CODE(ErrorCode::FORECAST_NO_SENSOR, "ForecastEngine", 
                        "Impossible de calculer : BME280 hors ligne");
        return;
    }

    // ─── Validation 2 : Historique suffisant (minimum 2 points) ───
    if (_count < 2) {
        snprintf(forecast.text, sizeof(forecast.text), "Collecte de donnees...");
        forecast.icon = ICON_UNKNOWN;
        forecast.confidence = 0;
        forecast.valid = false;
        LOG_INFO_CODE(ErrorCode::FORECAST_INSUFFICIENT_DATA, "ForecastEngine", 
                     "Historique insuffisant : %d/%d points", _count, MAX_HISTORY);
        return;
    }

    // ─── Récupération des données actuelles ───
    float P_now = raw.pressure;
    float H_now = raw.humidity;
    float T_now = raw.temperature;

    // ─── Validation 3 : Plages physiques ───
    if (P_now < 900.0f || P_now > 1100.0f) {
        snprintf(forecast.text, sizeof(forecast.text), "Pression invalide");
        forecast.icon = ICON_UNKNOWN;
        LOG_ERROR_CODE(ErrorCode::FORECAST_INVALID_PRESSURE, "ForecastEngine", 
                      "Pression hors limites : %.1f hPa", P_now);
        return;
    }

    // ─── Étape 1 : Variation de pression ───
    float P_3h = getPressureAtAge(3UL * 3600UL * 1000UL);  // 3 heures
    float P_1h = getPressureAtAge(1UL * 3600UL * 1000UL);  // 1 heure

    float delta_3h = 0.0f;
    float delta_1h = 0.0f;

    // Calcul des deltas seulement si données historiques valides
    if (P_3h > 0.0f && _count >= 36) {  // 36 points = 3h à 5min d'intervalle
        delta_3h = P_now - P_3h;
    }
    if (P_1h > 0.0f && _count >= 12) {  // 12 points = 1h à 5min
        delta_1h = P_now - P_1h;
    }

    forecast.delta_pressure_3h = delta_3h;
    forecast.delta_pressure_1h = delta_1h;

    // ─── Étape 2 : Tendance barométrique ───
    forecast.trend = calcTrend(delta_3h);

    // ─── Étape 3 : Score de base Zambretti (0-100) ───
    // Mapping linéaire : 970 hPa → 0, 1040 hPa → 100
    constexpr float P_MIN = 970.0f;
    constexpr float P_MAX = 1040.0f;
    float score = ((P_now - P_MIN) / (P_MAX - P_MIN)) * 100.0f;
    score = constrain(score, 0.0f, 100.0f);

    // ─── Étape 4 : Modificateurs contextuels ───
    
    // Humidité élevée → augmente risque pluie
    if (H_now > 85.0f) {
        score -= 15.0f;
    } else if (H_now > 75.0f) {
        score -= 8.0f;
    }
    
    // Humidité faible → temps stable
    if (H_now < 40.0f) {
        score += 8.0f;
    }

    // Pression en chute rapide (3h) → dégradation
    if (delta_3h < -2.0f) {
        score -= 20.0f;  // Chute rapide
    } else if (delta_3h < -1.0f) {
        score -= 12.0f;  // Chute modérée
    }

    // Pression en hausse (3h) → amélioration
    if (delta_3h > 2.0f) {
        score += 15.0f;  // Hausse rapide
    } else if (delta_3h > 1.0f) {
        score += 8.0f;   // Hausse modérée
    }

    // Variation récente (1h) → renforce la tendance
    if (delta_1h < -1.5f) {
        score -= 10.0f;  // Dégradation rapide récente
    } else if (delta_1h > 1.5f) {
        score += 8.0f;   // Amélioration rapide récente
    }

    // Température froide + humidité élevée → risque gel/neige
    if (T_now < 5.0f && H_now > 85.0f) {
        score -= 5.0f;
    }

    // ─── Limiter le score final ───
    score = constrain(score, 0.0f, 100.0f);
    forecast.forecast_score = static_cast<uint8_t>(score);

    // ─── Étape 5 : Prévision textuelle ───
    if (T_now < 2.0f && H_now > 90.0f) {
        snprintf(forecast.text, sizeof(forecast.text), "Risque gel/givre");
    } 
    else if (score >= 80) {
        snprintf(forecast.text, sizeof(forecast.text), "Tres beau temps");
    } 
    else if (score >= 65) {
        snprintf(forecast.text, sizeof(forecast.text), "Beau temps");
    } 
    else if (score >= 50) {
        snprintf(forecast.text, sizeof(forecast.text), "Plutot beau");
    } 
    else if (score >= 40) {
        snprintf(forecast.text, sizeof(forecast.text), "Temps variable");
    } 
    else if (score >= 30) {
        snprintf(forecast.text, sizeof(forecast.text), "Couvert");
    } 
    else if (score >= 20) {
        snprintf(forecast.text, sizeof(forecast.text), "Risque de pluie");
    } 
    else if (score >= 10) {
        snprintf(forecast.text, sizeof(forecast.text), "Pluie probable");
    }
    else {
        snprintf(forecast.text, sizeof(forecast.text), "Tempete probable");
    }

    // ─── Étape 6 : Icône météo ───
    forecast.icon = calcIcon(forecast.forecast_score, H_now, T_now);

    // ─── Étape 7 : Calcul de confiance ───
    forecast.confidence = calcConfidence();

    // ─── Bonus confiance si tendance claire et données complètes ───
    if (fabs(delta_3h) > 1.0f && _count >= MAX_HISTORY / 2) {
        forecast.confidence = min(95, static_cast<int>(forecast.confidence) + 15);
    }

    // ─── Marquage final ───
    forecast.valid = true;

    // ─── Logs détaillés ───
    LOG_INFO_CODE(ErrorCode::FORECAST_CALCULATED, "ForecastEngine", 
                 "Prevision : %s (Score=%d, Confiance=%d%%)", 
                 forecast.text, forecast.forecast_score, forecast.confidence);
    
    LOG_DEBUG_CODE(ErrorCode::NONE, "ForecastEngine", 
                  "Details : P=%.1f hPa, ΔP(3h)=%+.1f, ΔP(1h)=%+.1f, H=%.1f%%, T=%.1f°C", 
                  P_now, delta_3h, delta_1h, H_now, T_now);
}