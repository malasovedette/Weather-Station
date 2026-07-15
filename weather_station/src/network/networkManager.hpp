#ifndef __NETWORK_MANAGER_HPP__
#define __NETWORK_MANAGER_HPP__

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>

#include "config.h"
#include "../src/algorithm/data_type.h"
#include "../src/debug/errorManager/errorManager.hpp"

class NetworkManager {
public:
    NetworkManager();
    ~NetworkManager();

    bool begin();

    // ─── WiFi ────────────────────────────────────────
    bool   connectWiFi();
    void   disconnectWiFi();
    bool   isWiFiConnected()  const { return _wifiConnected; }
    bool   isWiFiConnecting() const { return (_wifiConnectTime != 0); }
    bool   hasWiFiCredentials() const;
    int    getWiFiSignalStrength() const;
    String getWiFiSSID() const;
    String getWiFiIP()   const;
    void   setWiFiCredentials(const char* ssid, const char* password);

    // ─── MQTT ────────────────────────────────────────
    bool    connectMQTT();
    void    disconnectMQTT();
    bool    isMQTTConnected()   const { return _mqttConnected; }


    uint8_t getMQTTRetryCount() const { return _mqttRetryCount; }

    
    void disableMQTTFor(unsigned long durationMs);

    // ─── Loop ────────────────────────────────────────
    void loop();

    // ─── Publications ────────────────────────────────
    bool publishWeatherData(const WeatherData_t& data);
    bool publishAdvancedData(const AdvancedData_t& data);
    bool publishForecast(const Forecast_t& forecast);
    bool publishAlert(const Alert_t& alert);
    bool publishSystemStatus(const SystemStatus_t& status);

    // ─── Commandes ───────────────────────────────────
    bool subscribeTopic(const char* topic);
    void setCommandCallback(void (*callback)(const char*, const char*));

    // ─── NTP ─────────────────────────────────────────
    bool   syncTimeWithNTP();
    time_t getNetworkTime();

    // ─── Diagnostics ─────────────────────────────────
    bool testInternetConnection();
    bool resolveMQTTBroker();
    void printDiagnostics() const;

private:
    // ─── Clients TLS + MQTT ──────────────────────────
    WiFiClientSecure _wifiClient;
    PubSubClient     _mqttClient;

    // ─── État WiFi ───────────────────────────────────
    bool          _wifiConnected;
    char          _wifiSSID[32];
    char          _wifiPassword[64];
    unsigned long _lastWiFiAttempt;
    uint8_t       _wifiRetryCount;
    unsigned long _wifiConnectTime;

    // ─── État MQTT ───────────────────────────────────
    bool          _mqttConnected;
    unsigned long _lastMqttAttempt;
    uint8_t       _mqttRetryCount;
    unsigned long _mqttConnectTime;

    // ✅ Blocage temporaire MQTT
    bool          _mqttTemporarilyDisabled;
    unsigned long _mqttResumeTime;

    // ─── Cache test Internet ─────────────────────────
    bool          _internetOK;
    unsigned long _lastInternetCheck;

    // ─── Callback commandes ──────────────────────────
    void (*_commandCallback)(const char*, const char*);

    // ─── Singleton ───────────────────────────────────
    static NetworkManager* _instance;

    // ─── Méthodes privées ────────────────────────────
    bool          _mqttPublish(const char* topic,
                                const char* json,
                                bool retain);
    void          _onMqttMessage(char* topic,
                                  byte* payload,
                                  unsigned int length);
    void          _applyTLSConfig();
    unsigned long _getBackoffDelay(uint8_t retryCount) const;
    void          _resetWiFiRetry();
    void          _resetMQTTRetry();
};

#endif // __NETWORK_MANAGER_HPP__