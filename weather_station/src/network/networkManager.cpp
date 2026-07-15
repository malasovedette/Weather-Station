#include "../src/network/networkManager.hpp"

NetworkManager* NetworkManager::_instance = nullptr;

namespace {

const char* forecastIconToKey(WeatherIcon_t icon) {
    switch (icon) {
        case ICON_SUNNY: return "sunny";
        case ICON_PARTLY_CLOUDY: return "partly_cloudy";
        case ICON_CLOUDY: return "cloudy";
        case ICON_OVERCAST: return "overcast";
        case ICON_RAINY: return "rainy";
        case ICON_STORMY: return "stormy";
        case ICON_FROST: return "frost";
        case ICON_UNKNOWN:
        default:
            return "unknown";
    }
}

}  // namespace

// ═══════════════════════════════════════════════════════
//  Constructeur / Destructeur
// ═══════════════════════════════════════════════════════

NetworkManager::NetworkManager()
    : _mqttClient(_wifiClient),
      _wifiConnected(false),
      _lastWiFiAttempt(0),
      _wifiRetryCount(0),
      _wifiConnectTime(0),
      _mqttConnected(false),
      _lastMqttAttempt(0),
      _mqttRetryCount(0),
      _mqttConnectTime(0),
      _mqttTemporarilyDisabled(false),   
      _mqttResumeTime(0),                
      _internetOK(false),
      _lastInternetCheck(0),
      _commandCallback(nullptr)
{
    _instance = this;

    strncpy(_wifiSSID, Config::Network::SSID,
            sizeof(_wifiSSID) - 1);
    _wifiSSID[sizeof(_wifiSSID) - 1] = '\0';

    strncpy(_wifiPassword, Config::Network::PASSWORD,
            sizeof(_wifiPassword) - 1);
    _wifiPassword[sizeof(_wifiPassword) - 1] = '\0';
}

NetworkManager::~NetworkManager() {
    disconnectMQTT();
    disconnectWiFi();
    _instance = nullptr;
}

// ═══════════════════════════════════════════════════════
//  begin()
// ═══════════════════════════════════════════════════════

bool NetworkManager::begin() {
    LOG_INFO_CODE(ErrorCode::NONE, "Network", "Initialisation...");

    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_STA);
    delay(10);

    _applyTLSConfig();

    _mqttClient.setServer(Config::MQTT::SERVER, Config::MQTT::PORT);
    _mqttClient.setCallback(
        [](char* topic, byte* payload, unsigned int length) {
            if (NetworkManager::_instance)
                NetworkManager::_instance->_onMqttMessage(
                    topic, payload, length);
        }
    );
    _mqttClient.setKeepAlive(Config::MQTT::MQTT_KEEPALIVE_SECONDS);
    _mqttClient.setSocketTimeout(Config::MQTT::MQTT_SOCKET_TIME_OUT);
    _mqttClient.setBufferSize(Config::MQTT::MQTT_BUFFER_SIZE);

    LOG_INFO_CODE(ErrorCode::NONE, "Network", "✓ Initialisé (TLS)");
    return true;
}

// ═══════════════════════════════════════════════════════
//  TLS
// ═══════════════════════════════════════════════════════

void NetworkManager::_applyTLSConfig() {
    _wifiClient.setInsecure();
  //  _wifiClient.setTimeout(30);
    _wifiClient.setHandshakeTimeout(30);
}

// ═══════════════════════════════════════════════════════
//  Blocage temporaire MQTT
// ═══════════════════════════════════════════════════════

void NetworkManager::disableMQTTFor(unsigned long durationMs) {
    _mqttTemporarilyDisabled = true;
    _mqttResumeTime          = millis() + durationMs;

    LOG_WARNING_CODE(ErrorCode::NONE, "MQTT",
        "MQTT suspendu pendant %lu min",
        durationMs / 60000UL);
}

// ═══════════════════════════════════════════════════════
//  Diagnostics réseau
// ═══════════════════════════════════════════════════════

bool NetworkManager::testInternetConnection() {
    if (!_wifiConnected || WiFi.status() != WL_CONNECTED)
        return false;

    WiFiClient testClient;
    testClient.setTimeout(3);

    const bool ok = testClient.connect("8.8.8.8", 53);
    if (ok) {
        testClient.stop();
        LOG_DEBUG_CODE(ErrorCode::NONE, "Network",
                       "✓ Accès Internet OK");
    } else {
        LOG_WARNING_CODE(ErrorCode::NETWORK_WIFI_FAILED,
                         "Network", "Pas d'accès Internet");
    }
    return ok;
}

bool NetworkManager::resolveMQTTBroker() {
    IPAddress mqttIP;
    const bool ok = WiFi.hostByName(Config::MQTT::SERVER, mqttIP);

    if (ok) {
        LOG_DEBUG_CODE(ErrorCode::NONE, "Network",
                       "DNS OK → %s = %s",
                       Config::MQTT::SERVER,
                       mqttIP.toString().c_str());
    } else {
        LOG_WARNING_CODE(ErrorCode::NETWORK_DNS_FAILED,
                         "Network", "DNS échec pour %s",
                         Config::MQTT::SERVER);
    }
    return ok;
}

void NetworkManager::printDiagnostics() const {
    Serial.println("\n=== DIAGNOSTICS RÉSEAU ===");
    Serial.printf("WiFi     : %s\n",
        _wifiConnected ? "Connecté" : "Déconnecté");
    if (_wifiConnected) {
        Serial.printf("SSID     : %s\n", WiFi.SSID().c_str());
        Serial.printf("IP       : %s\n",
            WiFi.localIP().toString().c_str());
        Serial.printf("Signal   : %d dBm\n", WiFi.RSSI());
    }
    Serial.printf("MQTT     : %s\n",
        _mqttConnected ? "Connecté" : "Déconnecté");
    if (_mqttTemporarilyDisabled) {
        const unsigned long remaining =
            (_mqttResumeTime > millis())
            ? (_mqttResumeTime - millis()) / 60000UL
            : 0;
        Serial.printf("MQTT suspendu : encore %lu min\n", remaining);
    }
    Serial.printf("Broker   : %s:%d\n",
        Config::MQTT::SERVER, Config::MQTT::PORT);
    Serial.printf("Heap     : %u bytes\n",
        static_cast<unsigned>(ESP.getFreeHeap()));
    Serial.println("==========================\n");
}

// ═══════════════════════════════════════════════════════
//  WiFi
// ═══════════════════════════════════════════════════════

bool NetworkManager::connectWiFi() {
    if (!hasWiFiCredentials()) {
        LOG_WARNING_CODE(ErrorCode::NETWORK_WIFI_FAILED,
                         "WiFi", "Identifiants absents");
        return false;
    }

    // ── Connexion en cours ────────────────────────────
    if (_wifiConnectTime != 0) {
        const wl_status_t   status = WiFi.status();
        const unsigned long now    = millis();

        if (status == WL_CONNECTED) {
            _wifiConnected   = true;
            _wifiRetryCount  = 0;
            _wifiConnectTime = 0;
            _lastWiFiAttempt = 0;

            LOG_INFO_CODE(ErrorCode::NONE, "WiFi",
                "✓ Connecté — IP: %s (Signal: %d dBm)",
                WiFi.localIP().toString().c_str(),
                WiFi.RSSI());
            return true;
        }

        if (now - _wifiConnectTime >= Config::Network::WIFI_TIMEOUT_MS) {
            _wifiConnectTime = 0;
            _wifiRetryCount++;
            _lastWiFiAttempt = now;
            LOG_WARNING_CODE(ErrorCode::NETWORK_WIFI_FAILED, "WiFi",
                "Timeout (tentative %d, status=%d)",
                _wifiRetryCount,
                static_cast<int>(status));
            WiFi.disconnect(false);
        }
        return false;
    }

    // ── Backoff ───────────────────────────────────────
    const unsigned long now = millis();
    if (now - _lastWiFiAttempt < _getBackoffDelay(_wifiRetryCount))
        return false;

    _wifiConnected = false;
    LOG_INFO_CODE(ErrorCode::NONE, "WiFi",
                  "Connexion à '%s' (tentative %d)...",
                  _wifiSSID, _wifiRetryCount + 1);

    if (WiFi.getMode() == WIFI_MODE_NULL) WiFi.mode(WIFI_STA);
    WiFi.begin(_wifiSSID, _wifiPassword);

    _wifiConnectTime = now;
    _lastWiFiAttempt = now;
    return false;
}

void NetworkManager::disconnectWiFi() {
    if (_wifiConnected) {
        WiFi.disconnect(true);
        _wifiConnected   = false;
        _wifiConnectTime = 0;
        LOG_INFO_CODE(ErrorCode::NONE, "WiFi", "Déconnecté");
    }
}

bool NetworkManager::hasWiFiCredentials() const {
    return _wifiSSID[0] != '\0';
}

int NetworkManager::getWiFiSignalStrength() const {
    return _wifiConnected ? WiFi.RSSI() : -100;
}

String NetworkManager::getWiFiSSID() const {
    return _wifiConnected ? WiFi.SSID() : String(_wifiSSID);
}

String NetworkManager::getWiFiIP() const {
    return _wifiConnected
           ? WiFi.localIP().toString()
           : String("");
}

void NetworkManager::setWiFiCredentials(const char* ssid,
                                         const char* password) {
    if (ssid) {
        strncpy(_wifiSSID, ssid, sizeof(_wifiSSID) - 1);
        _wifiSSID[sizeof(_wifiSSID) - 1] = '\0';
    }
    if (password) {
        strncpy(_wifiPassword, password, sizeof(_wifiPassword) - 1);
        _wifiPassword[sizeof(_wifiPassword) - 1] = '\0';
    }
    _resetWiFiRetry();
    _wifiConnectTime = 0;
}

// ═══════════════════════════════════════════════════════
//  MQTT
// ═══════════════════════════════════════════════════════

bool NetworkManager::connectMQTT() {
    if (!_wifiConnected || WiFi.status() != WL_CONNECTED)
        return false;

    // ✅ Vérification blocage temporaire MQTT
    if (_mqttTemporarilyDisabled) {
        if (millis() < _mqttResumeTime) {
            return false;   // encore suspendu → on ne tente rien
        }
        // Suspension terminée → réactiver
        _mqttTemporarilyDisabled = false;
        _resetMQTTRetry();
        LOG_INFO_CODE(ErrorCode::NONE, "MQTT",
            "✓ Reprise tentatives MQTT après suspension");
    }

    if (_mqttConnected && _mqttClient.connected())
        return true;

    const unsigned long now = millis();
    if (now - _lastMqttAttempt < _getBackoffDelay(_mqttRetryCount))
        return false;

    // ── Test Internet cache 5 s ───────────────────────
    if (now - _lastInternetCheck >= 5000UL) {
        _internetOK        = testInternetConnection();
        _lastInternetCheck = now;
    }

    if (!_internetOK) {
        LOG_WARNING_CODE(ErrorCode::NETWORK_WIFI_FAILED,
                         "MQTT", "Pas d'accès Internet — annulé");
        if (_mqttRetryCount < UINT8_MAX) {
            ++_mqttRetryCount;
        }
        _lastMqttAttempt = now;
        return false;
    }

    // ── DNS broker ────────────────────────────────────
    if (!resolveMQTTBroker()) {
        LOG_WARNING_CODE(ErrorCode::NETWORK_DNS_FAILED,
                         "MQTT", "DNS échoué — annulé");
        if (_mqttRetryCount < UINT8_MAX) {
            ++_mqttRetryCount;
        }
        _lastMqttAttempt = now;
        return false;
    }

    // ── Heap minimum ─────────────────────────────────
    if (ESP.getFreeHeap() < 45000) {
        LOG_WARNING_CODE(ErrorCode::NONE, "MQTT",
                         "Heap insuffisant (%u bytes)",
                         static_cast<unsigned>(ESP.getFreeHeap()));
        if (_mqttRetryCount < UINT8_MAX) {
            ++_mqttRetryCount;
        }
        _lastMqttAttempt = now;
        return false;
    }

    _lastMqttAttempt = now;

    // ── Réappliquer TLS avant chaque tentative ────────
    _applyTLSConfig();

    LOG_INFO_CODE(ErrorCode::NONE, "MQTT",
        "Connexion TLS → %s:%d (tentative %d)...",
        Config::MQTT::SERVER,
        Config::MQTT::PORT,
        _mqttRetryCount + 1);

    char clientId[32];
    snprintf(clientId, sizeof(clientId), "ESP32_%08X",
             static_cast<unsigned int>(
                 ESP.getEfuseMac() & 0xFFFFFFFF));

    const bool connected = _mqttClient.connect(
        clientId,
        Config::MQTT::MQTT_USERS,
        Config::MQTT::MQTT_PASSWORD,
        Config::MQTT::TOPIC_STATUS,
        0,
        true,
        "{\"status\":\"offline\"}"
    );

    if (connected) {
        _mqttConnected   = true;
        _mqttRetryCount  = 0;
        _mqttConnectTime = now;

        LOG_INFO_CODE(ErrorCode::NONE, "MQTT",
                      "✓ Connecté à HiveMQ Cloud");

        subscribeTopic(Config::MQTT::TOPIC_COMMAND);
        _mqttPublish(Config::MQTT::TOPIC_STATUS,
                     "{\"status\":\"online\"}", true);
                        

        return true;
    }

    // ── Échec ─────────────────────────────────────────
    _mqttConnected = false;
    _mqttRetryCount++;

    const int state = _mqttClient.state();
    const char* reason = "Inconnu";
    switch (state) {
        case -4: reason = "CONNECTION_TIMEOUT";  break;
        case -3: reason = "CONNECTION_LOST";     break;
        case -2: reason = "CONNECT_FAILED";      break;
        case -1: reason = "DISCONNECTED";        break;
        case  1: reason = "BAD_PROTOCOL";        break;
        case  2: reason = "BAD_CLIENT_ID";       break;
        case  3: reason = "SERVER_UNAVAILABLE";  break;
        case  4: reason = "BAD_CREDENTIALS";     break;
        case  5: reason = "UNAUTHORIZED";        break;
    }

    LOG_WARNING_CODE(ErrorCode::NETWORK_MQTT_FAILED, "MQTT",
        "Échec (code=%d → %s, tentative=%d, heap=%u)",
        state, reason, _mqttRetryCount,
        static_cast<unsigned>(ESP.getFreeHeap()));

    return false;
}

void NetworkManager::disconnectMQTT() {
    if (_mqttConnected) {
        _mqttPublish(Config::MQTT::TOPIC_STATUS,
                     "{\"status\":\"offline\"}", true);
        _mqttClient.disconnect();
        _mqttConnected = false;
        LOG_INFO_CODE(ErrorCode::NONE, "MQTT", "Déconnecté");
    }
}

// ═══════════════════════════════════════════════════════
//  loop()
// ═══════════════════════════════════════════════════════

void NetworkManager::loop() {
    static unsigned long lastWiFiCheck = 0;
    const unsigned long  now           = millis();

    if (now - lastWiFiCheck >= 5000UL) {
        lastWiFiCheck = now;

        if (!_wifiConnected || WiFi.status() != WL_CONNECTED) {
            if (_wifiConnected) {
                _wifiConnected   = false;
                _wifiConnectTime = 0;
                _mqttConnected   = false;
                _internetOK      = false;
                LOG_WARNING_CODE(ErrorCode::NETWORK_WIFI_FAILED,
                                 "WiFi", "Connexion perdue");
            }
            connectWiFi();
        }
    }

    if (_wifiConnected && WiFi.status() == WL_CONNECTED) {
        if (!_mqttConnected || !_mqttClient.connected()) {
            if (_mqttConnected) {
                _mqttConnected = false;
                LOG_WARNING_CODE(ErrorCode::NETWORK_MQTT_FAILED,
                                 "MQTT", "Connexion perdue");
            }
            connectMQTT();
        } else {
            _mqttClient.loop();
        }
    }
}

// ═══════════════════════════════════════════════════════
//  Publication interne
// ═══════════════════════════════════════════════════════

bool NetworkManager::_mqttPublish(const char* topic,
                                   const char* json,
                                   bool retain) {
    if (!_mqttConnected || !_mqttClient.connected())
        return false;

    const bool ok = _mqttClient.publish(topic, json, retain);
    if (!ok) {
        LOG_WARNING_CODE(ErrorCode::NETWORK_MQTT_FAILED,
                         "MQTT", "Publication échouée: %s", topic);
    }
    return ok;
}

// ═══════════════════════════════════════════════════════
//  Publications
// ═══════════════════════════════════════════════════════

bool NetworkManager::publishWeatherData(const WeatherData_t& data) {
    StaticJsonDocument<256> doc;
    doc["temperature"] = data.temperature;
    doc["humidity"]    = data.humidity;
    doc["pressure"]    = data.pressure;
    doc["light_lux"]   = data.light_lux;
    doc["timestamp_ms"] = data.timestamp;

    char json[256];
    if (serializeJson(doc, json, sizeof(json)) == 0) {
        LOG_ERROR_CODE(ErrorCode::NETWORK_JSON_FAILED,
                       "MQTT", "Sérialisation échouée: data");
        return false;
    }

    const bool ok = _mqttPublish(
        Config::MQTT::TOPIC_DATA, json, true);
    if (ok) LOG_DEBUG_CODE(ErrorCode::NONE, "MQTT",
                            "Données brutes publiées");
    return ok;
}

bool NetworkManager::publishAdvancedData(const AdvancedData_t& data) {
    StaticJsonDocument<512> doc;
    doc["valid"]             = data.valid;
    doc["dew_point"]         = data.dew_point;
    doc["heat_index"]        = data.heat_index;
    doc["humidex"]           = data.humidex;
    doc["altitude"]          = data.altitude;
    doc["abs_humidity"]      = data.abs_humidity;
    doc["air_density"]       = data.air_density;
    doc["sea_level_pressure"] = data.sea_level_pressure;
    doc["dli"]               = data.dli;
    doc["uv_index"]          = data.uv_index;
    doc["comfort_index"]     = data.comfort_index;
    doc["comfort_thermal"]   = data.comfort_thermal;
    doc["comfort_humidity"]  = data.comfort_humidity;
    doc["comfort_light"]     = data.comfort_light;
    doc["rain_probability"]  = data.rain_probability;
    doc["weather_score"]     = data.weather_score;
    doc["pressure_trend"]    = data.pressure_trend;
    doc["condensation_risk"] = data.condensation_risk;

    char json[512];
    if (serializeJson(doc, json, sizeof(json)) == 0) {
        LOG_ERROR_CODE(ErrorCode::NETWORK_JSON_FAILED,
                       "MQTT", "Sérialisation échouée: advanced");
        return false;
    }

    const bool ok = _mqttPublish(
        Config::MQTT::TOPIC_ADVANCED, json, true);
    if (ok) LOG_DEBUG_CODE(ErrorCode::NONE, "MQTT",
                            "Données avancées publiées");
    return ok;
}

bool NetworkManager::publishForecast(const Forecast_t& forecast) {
    StaticJsonDocument<256> doc;
    doc["valid"]             = forecast.valid;
    doc["trend"]             = static_cast<int>(forecast.trend);
    doc["delta_pressure_1h"] = forecast.delta_pressure_1h;
    doc["delta_pressure_3h"] = forecast.delta_pressure_3h;
    doc["forecast_score"]    = forecast.forecast_score;
    doc["score"]             = forecast.forecast_score;
    doc["confidence"]        = forecast.confidence;
    doc["icon"]              = forecastIconToKey(forecast.icon);
    doc["text"]              = forecast.text;

    char json[256];
    if (serializeJson(doc, json, sizeof(json)) == 0) return false;

    return _mqttPublish(Config::MQTT::TOPIC_FORECAST, json, true);
}

bool NetworkManager::publishAlert(const Alert_t& alert) {
    StaticJsonDocument<256> doc;
    doc["type"]         = static_cast<int>(alert.type);
    doc["severity"]     = static_cast<int>(alert.severity);
    doc["message"]      = alert.message;
    doc["active"]       = alert.active;
    doc["timestamp_ms"] = alert.timestamp;

    char json[256];
    if (serializeJson(doc, json, sizeof(json)) == 0) return false;

    return _mqttPublish(Config::MQTT::TOPIC_ALERT, json, false);
}

bool NetworkManager::publishSystemStatus(const SystemStatus_t& status) {
    StaticJsonDocument<256> doc;
    doc["wifi_connected"] = status.wifi_connected;
    doc["mqtt_connected"] = status.mqtt_connected;
    doc["free_heap"]      = status.free_heap;
    doc["uptime_sec"]     = status.uptime_sec;
    doc["sensor_errors"]  = status.sensor_errors;
    doc["ip_address"]     = status.ip_address;
    doc["wifi_rssi"]      = status.wifi_rssi;

    char json[256];
    if (serializeJson(doc, json, sizeof(json)) == 0) return false;

    return _mqttPublish(Config::MQTT::TOPIC_STATUS, json, true);
}

// ═══════════════════════════════════════════════════════
//  Souscriptions / Callbacks
// ═══════════════════════════════════════════════════════

bool NetworkManager::subscribeTopic(const char* topic) {
    if (!_mqttConnected || !_mqttClient.connected())
        return false;

    const bool ok = _mqttClient.subscribe(topic);
    if (ok) LOG_DEBUG_CODE(ErrorCode::NONE, "MQTT",
                            "Souscription: %s", topic);
    return ok;
}

void NetworkManager::setCommandCallback(
    void (*callback)(const char*, const char*)) {
    _commandCallback = callback;
}

void NetworkManager::_onMqttMessage(char* topic,
                                     byte* payload,
                                     unsigned int length) {
    constexpr unsigned int MAX_MSG = 255;
    char message[MAX_MSG + 1];
    const unsigned int copyLen =
        (length < MAX_MSG) ? length : MAX_MSG;
    memcpy(message, payload, copyLen);
    message[copyLen] = '\0';

    LOG_DEBUG_CODE(ErrorCode::NONE, "MQTT",
                   "Message reçu: %s = %s", topic, message);

    if (_commandCallback)
        _commandCallback(topic, message);
}

// ═══════════════════════════════════════════════════════
//  NTP
// ═══════════════════════════════════════════════════════

bool NetworkManager::syncTimeWithNTP() {
    if (!_wifiConnected || WiFi.status() != WL_CONNECTED) {
        LOG_WARNING_CODE(ErrorCode::NETWORK_NTP_FAILED,
                         "NTP", "WiFi non connecté");
        return false;
    }

    LOG_INFO_CODE(ErrorCode::NONE, "NTP", "Synchronisation...");
    configTime(Config::Time::GMT_OFFSET_SEC,
               Config::Time::DST_OFFSET_SEC,
               Config::Time::NTP_SERVER,
               "time.nist.gov",
               "time.google.com");

    int    retry = 0;
    time_t now   = time(nullptr);
    while (now < 24 * 3600 && retry < 30) {
        delay(500);
        now = time(nullptr);
        ++retry;
    }

    if (now > 24 * 3600) {
        LOG_INFO_CODE(ErrorCode::NONE, "NTP", "✓ Synchronisé");
        return true;
    }

    LOG_WARNING_CODE(ErrorCode::NETWORK_NTP_FAILED, "NTP", "Timeout");
    return false;
}

time_t NetworkManager::getNetworkTime() {
    return time(nullptr);
}

// ═══════════════════════════════════════════════════════
//  Utilitaires privés
// ═══════════════════════════════════════════════════════

unsigned long NetworkManager::_getBackoffDelay(
    uint8_t retryCount) const
{
    if (retryCount == 0) return 0UL;
    const unsigned long d =
        Config::Network::MQTT_RECONNECT_INTERVAL_MS *
        (1UL << std::min<unsigned int>(retryCount - 1, 4U));
    return std::min(d, Config::MQTT::MQTT_MAX_RETRY_DELAY_MS);
}

void NetworkManager::_resetWiFiRetry() {
    _wifiRetryCount  = 0;
    _lastWiFiAttempt = 0;
}

void NetworkManager::_resetMQTTRetry() {
    _mqttRetryCount  = 0;
    _lastMqttAttempt = 0;
}
