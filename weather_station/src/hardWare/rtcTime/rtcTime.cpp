    #include "../src/hardWare/rtcTime/rtcTime.hpp"

    RTCManager::RTCManager()
        :
    _error_count(0),
    _rtc_ok(false) {
    
    }

    bool RTCManager :: scanI2C(uint8_t address) {
        Wire.beginTransmission(address);
        return (Wire.endTransmission() == 0);
    }

    bool RTCManager::begin() {
    // ─── DS3231 ───
        LOG_INFO_CODE(ErrorCode::RTC_INIT,"RTCManager", "Initialisation du RTC...");
        if (scanI2C(Config::Sensors::DS3231_ADDR)) {
            _rtc_ok = _rtc.begin(&Wire);
            if (_rtc_ok) {
                if (_rtc.lostPower()) {
                LOG_WARNING_CODE(ErrorCode::RTC_LOST_POWER, "RTCManager", "RTC a perdu l'alimentation, réinitialisation à la date de compilation");
                    _rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
                } else {
                    LOG_WARNING_CODE(ErrorCode::SENSOR_RTC_OK, "RTCManager", "RTC trouvé et opérationnel");
                }
                _rtc.disable32K();
            } else {
            LOG_ERROR_CODE(ErrorCode::RTC_FAIL, "RTCManager", "RTC trouvé mais échec de l'initialisation");
            }
        } else {
            LOG_ERROR_CODE(ErrorCode::RTC_FAIL, "RTCManager", "RTC non trouvé sur le bus I2C");
        }
        return _rtc_ok;
        }



        bool RTCManager::readRTC(WeatherData_t &data) {
        if (! _rtc_ok) {
            data.rtc_ok = false;
            return false;
        }

        DateTime now = _rtc.now();

    if (now.year() < MIN_VALID_YEAR || now.year() > MAX_VALID_YEAR) {
        LOG_WARNING_CODE(ErrorCode::RTC_READ_ERROR, "RTCManager", 
            "Année invalide: %d (attendu %d-%d)", 
            now.year(), MIN_VALID_YEAR, MAX_VALID_YEAR);
        return false;
        }

        data.year   = now.year();
        data.month  = now.month();
        data.day    = now.day();
        data.hour   = now.hour();
        data.minute = now.minute();
        data.second = now.second();
        data.rtc_ok = true;
        return true;
    }
  

    // ═══════════════════════════════════════════════════════
//  SYNCHRONISATION NTP
// ═══════════════════════════════════════════════════════

bool RTCManager::syncFromNTP(uint32_t ntpTimestamp) {
    if (!_rtc_ok) {
        LOG_ERROR_CODE(ErrorCode::RTC_FAIL, "RTCManager", "RTC non initialisé");
        return false;
    }

    if (ntpTimestamp == 0) {
        LOG_ERROR_CODE(ErrorCode::RTC_SYNC_ERROR, "RTCManager", "Timestamp NTP invalide");
        return false;
    }

    // Convertir timestamp UNIX en DateTime
    DateTime ntpDateTime(ntpTimestamp);

    // Vérifier la validité de la date
    if (ntpDateTime.year() < MIN_VALID_YEAR || ntpDateTime.year() > MAX_VALID_YEAR) {
        LOG_ERROR_CODE(ErrorCode::RTC_SYNC_ERROR, "RTCManager", 
                      "Année NTP invalide: %d", ntpDateTime.year());
        return false;
    }

    // Ajuster le RTC
    _rtc.adjust(ntpDateTime);

    LOG_INFO_CODE(ErrorCode::RTC_SYNC, "RTCManager", 
                 "✓ RTC synchronisé avec NTP: %04d-%02d-%02d %02d:%02d:%02d", 
                 ntpDateTime.year(), ntpDateTime.month(), ntpDateTime.day(),
                 ntpDateTime.hour(), ntpDateTime.minute(), ntpDateTime.second());

    return true;
}

bool RTCManager::syncFromWiFi() {
    if (!_rtc_ok) {
        LOG_ERROR_CODE(ErrorCode::RTC_FAIL, "RTCManager", "RTC non initialisé");
        return false;
    }

    configTime(Config::Time::GMT_OFFSET_SEC,
               Config::Time::DST_OFFSET_SEC,
               Config::Time::NTP_SERVER,
               "time.nist.gov",
               "time.google.com");
    
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo, 10000)) {  // Timeout 10s
        LOG_ERROR_CODE(ErrorCode::RTC_SYNC_ERROR, "RTCManager", "Échec obtention heure NTP");
        return false;
    }

    const uint16_t year = static_cast<uint16_t>(timeinfo.tm_year + 1900);
    const uint8_t month = static_cast<uint8_t>(timeinfo.tm_mon + 1);
    const uint8_t day = static_cast<uint8_t>(timeinfo.tm_mday);
    const uint8_t hour = static_cast<uint8_t>(timeinfo.tm_hour);
    const uint8_t minute = static_cast<uint8_t>(timeinfo.tm_min);
    const uint8_t second = static_cast<uint8_t>(timeinfo.tm_sec);

    if (year < MIN_VALID_YEAR || year > MAX_VALID_YEAR) {
        LOG_ERROR_CODE(ErrorCode::RTC_SYNC_ERROR, "RTCManager",
                       "Année NTP invalide: %u", year);
        return false;
    }

    _rtc.adjust(DateTime(year, month, day, hour, minute, second));

    LOG_INFO_CODE(ErrorCode::RTC_SYNC, "RTCManager",
                  "✓ RTC synchronisé avec NTP: %04u-%02u-%02u %02u:%02u:%02u",
                  year, month, day, hour, minute, second);
    return true;
}

uint32_t RTCManager::getUnixTimestamp()  {
    if (!_rtc_ok) {
        return 0;
    }

    DateTime now = _rtc.now();
    return now.unixtime();
}

bool RTCManager::needsSync(uint32_t referenceTimestamp)  {
    if (!_rtc_ok || referenceTimestamp == 0) {
        return true;
    }

    uint32_t rtcTimestamp = getUnixTimestamp();
    
    // Calculer la différence absolue
    uint32_t diff = (rtcTimestamp > referenceTimestamp) 
                    ? (rtcTimestamp - referenceTimestamp) 
                    : (referenceTimestamp - rtcTimestamp);

    // Si dérive > 1 heure, synchronisation nécessaire
    bool needSync = (diff > Config::Time::DST_OFFSET_SEC);

    if (needSync) {
        LOG_WARNING_CODE(ErrorCode::RTC_SYNC_NEEDED, "RTCManager", 
                        "Dérive RTC détectée: %lu secondes", diff);
    }

    return needSync;
}

// ═══════════════════════════════════════════════════════
//  MÉTHODE EXISTANTE - Synchronisation manuelle
// ═══════════════════════════════════════════════════════

void RTCManager::syncRTC(uint16_t year, uint8_t month, uint8_t day,
                         uint8_t hour, uint8_t minute, uint8_t second) {
    if (!_rtc_ok) {
        LOG_ERROR_CODE(ErrorCode::RTC_FAIL, "RTCManager", "RTC non initialisé");
        return;
    }

    // Validation des données
    if (year < MIN_VALID_YEAR || year > MAX_VALID_YEAR ||
        month < 1 || month > 12 ||
        day < 1 || day > 31 ||
        hour > 23 || minute > 59 || second > 59) {
        LOG_ERROR_CODE(ErrorCode::RTC_SYNC_ERROR, "RTCManager", 
                      "Paramètres de date/heure invalides");
        return;
    }

    _rtc.adjust(DateTime(year, month, day, hour, minute, second));
    
    LOG_INFO_CODE(ErrorCode::RTC_SYNC, "RTCManager", 
                 "✓ RTC synchronisé manuellement: %04d-%02d-%02d %02d:%02d:%02d", 
                 year, month, day, hour, minute, second);
}
bool RTCManager::isRTCOK() const {
    return _rtc_ok;
}
