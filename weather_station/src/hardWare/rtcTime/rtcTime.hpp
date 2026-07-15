#ifndef __RTCTIME_HPP__
#define  __RTCTIME_HPP__

#include <Arduino.h>
#include <Wire.h>
#include <RTClib.h>
#include "config.h"
#include "../src/algorithm/data_type.h"
#include "../src/debug/errorManager/errorManager.hpp"

constexpr uint16_t MIN_VALID_YEAR = 2024;
constexpr uint16_t MAX_VALID_YEAR = 2050;


class RTCManager {
public:
    RTCManager();
 // Initialisation
   bool begin();

    // Lecture
    bool readRTC(WeatherData_t &data);
    void syncRTC(uint16_t year, uint8_t month, uint8_t day,
                 uint8_t hour, uint8_t minute, uint8_t second);
   
     bool isRTCOK() const ;
    /**
     * @brief Synchronise le RTC avec un timestamp NTP
     * @param ntpTimestamp Timestamp UNIX (secondes depuis 1970)
     * @return true si succès
     */
    bool syncFromNTP(uint32_t ntpTimestamp);
    
    /**
     * @brief Synchronise le RTC avec l'heure actuelle du WiFi
     * @return true si succès
     */
    bool syncFromWiFi();
    
    /**
     * @brief Obtient le timestamp UNIX actuel du RTC
     * @return Timestamp UNIX en secondes
     */
    uint32_t getUnixTimestamp() ;
    
    /**
     * @brief Vérifie si le RTC a besoin d'être synchronisé (>1h de dérive)
     * @param referenceTimestamp Timestamp de référence (NTP)
     * @return true si synchronisation nécessaire
     */
    bool needsSync(uint32_t referenceTimestamp) ;
  
    private :
    
    RTC_DS3231 _rtc;
    uint16_t _error_count;
     bool scanI2C(uint8_t address);
      bool _rtc_ok;
      
};



#endif