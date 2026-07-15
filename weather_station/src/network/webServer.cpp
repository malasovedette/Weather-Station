#include "webServer.hpp"

#include <ArduinoJson.h>
#include <SPIFFS.h>

#include "../src/controller/controller.hpp"
#include "../src/debug/errorManager/errorManager.hpp"

namespace {

String formatClock(const WeatherData_t& weather) {
    char buffer[24];
    if (weather.rtc_ok) {
        snprintf(buffer, sizeof(buffer), "%02u:%02u:%02u", weather.hour, weather.minute, weather.second);
        return String(buffer);
    }

    const unsigned long uptime = millis() / 1000UL;
    snprintf(buffer, sizeof(buffer), "%02lu:%02lu:%02lu", uptime / 3600UL, (uptime / 60UL) % 60UL, uptime % 60UL);
    return String(buffer);
}

String formatDate(const WeatherData_t& weather) {
    if (!weather.rtc_ok) {
        return "--/--/----";
    }

    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%02u/%02u/%04u", weather.day, weather.month, weather.year);
    return String(buffer);
}

const char* iconToKey(WeatherIcon_t icon) {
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

const char* severityToKey(AlertSeverity_t severity) {
    switch (severity) {
        case SEVERITY_INFO: return "info";
        case SEVERITY_WARNING: return "warning";
        case SEVERITY_CRITICAL: return "critical";
        default: return "info";
    }
}

void sendJsonError(AsyncWebServerRequest* request, int code, const char* message) {
    StaticJsonDocument<128> doc;
    doc["ok"] = false;
    doc["error"] = message;
    String json;
    serializeJson(doc, json);
    request->send(code, "application/json", json);
}

void appendSettings(JsonObject settings, const EEPROMConfig_t& config) {
    settings["ssid"] = config.ssid;
    settings["brightness"] = config.brightness;

    JsonObject calibration = settings.createNestedObject("calibration");
    calibration["temperature"] = config.calibration_temp_offset;
    calibration["humidity"] = config.calibration_humidity_offset;
    calibration["pressure"] = config.calibration_pressure_offset;

    JsonObject alerts = settings.createNestedObject("alerts");
    alerts["temp_high"] = config.alert_temp_high;
    alerts["temp_low"] = config.alert_temp_low;
    alerts["temp_frost"] = config.alert_temp_frost;
    alerts["humidity_high"] = config.alert_humidity_high;
    alerts["humidity_low"] = config.alert_humidity_low;
    alerts["pressure_low"] = config.alert_pressure_low;
    alerts["pressure_drop_1h"] = config.alert_pressure_drop_1h;
    alerts["heat_index_high"] = config.alert_heat_index_high;
    alerts["lux_high"] = config.alert_lux_high;
}

}  // namespace

WebServerManager::WebServerManager(uint16_t port)
    : _server(nullptr),
      _port(port),
      _running(false),
      _controller(nullptr) {}

WebServerManager::~WebServerManager() {
    stop();
    if (_server) {
        delete _server;
    }
}

bool WebServerManager::begin(WeatherController& controller) {
    LOG_INFO_CODE(ErrorCode::NONE, "WebServer", "Initialisation sur port %d...", _port);

    _controller = &controller;

    DefaultHeaders::Instance().addHeader(
        "Cache-Control",
        "no-store, no-cache, must-revalidate, max-age=0"
    );
    DefaultHeaders::Instance().addHeader("Pragma", "no-cache");
    DefaultHeaders::Instance().addHeader("Expires", "0");

    if (!SPIFFS.begin(true)) {
        LOG_ERROR_CODE(ErrorCode::STORAGE_FILE_ERROR, "WebServer", "Echec montage SPIFFS");
        return false;
    }

    _server = new AsyncWebServer(_port);
    if (!_server) {
        LOG_ERROR_CODE(ErrorCode::MEMORY_ALLOCATION_FAIL, "WebServer", "Allocation serveur echouee");
        return false;
    }

    _setupRoutes();
   
    LOG_INFO_CODE(ErrorCode::NONE, "WebServer", "Pret");
    return true;
}

bool WebServerManager::start() {
    if (!_server) {
        return false;
    }

    if (_running) {
        return true;
    }

    _server->begin();
    _running = true;
    LOG_INFO_CODE(ErrorCode::NONE, "WebServer", "Demarre sur http://0.0.0.0:%d", _port);
    return true;
}

bool WebServerManager::stop() {
    if (_server && _running) {
        _server->end();
        _running = false;
        LOG_INFO_CODE(ErrorCode::NONE, "WebServer", "Arrete");
        return true;
    }

    return false;
}

void WebServerManager::_setupRoutes() {
    if (!_server) {
        return;
    }

    _server->on("/api/summary", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (!_controller) {
            sendJsonError(request, 500, "controller_unavailable");
            return;
        }

        const WeatherData_t weather = _controller->getCurrentWeather();
        const AdvancedData_t advanced = _controller->getAdvancedData();
        const Forecast_t forecast = _controller->getForecast();
        const Alert_t alert = _controller->getCurrentAlert();
        const SystemStatus_t status = _controller->getSystemStatus();
        const ChartData_t chart = _controller->getChartData();
        const NotificationBuffer_t notifications = _controller->getNotifications();

        DynamicJsonDocument doc(8192);
        doc["ok"] = true;

        JsonObject weatherObj = doc.createNestedObject("weather");
        weatherObj["temperature"] = weather.temperature;
        weatherObj["humidity"] = weather.humidity;
        weatherObj["pressure"] = weather.pressure;
        weatherObj["light_lux"] = weather.light_lux;
        weatherObj["timestamp_ms"] = weather.timestamp;
        weatherObj["clock"] = formatClock(weather);
        weatherObj["date"] = formatDate(weather);
        weatherObj["rtc_ok"] = weather.rtc_ok;
        weatherObj["bme280_ok"] = weather.bme280_ok;
        weatherObj["bh1750_ok"] = weather.bh1750_ok;

        JsonObject advancedObj = doc.createNestedObject("advanced");
        advancedObj["valid"] = advanced.valid;
        advancedObj["dew_point"] = advanced.dew_point;
        advancedObj["heat_index"] = advanced.heat_index;
        advancedObj["humidex"] = advanced.humidex;
        advancedObj["altitude"] = advanced.altitude;
        advancedObj["abs_humidity"] = advanced.abs_humidity;
        advancedObj["air_density"] = advanced.air_density;
        advancedObj["comfort_index"] = advanced.comfort_index;
        advancedObj["comfort_thermal"] = advanced.comfort_thermal;
        advancedObj["comfort_humidity"] = advanced.comfort_humidity;
        advancedObj["comfort_light"] = advanced.comfort_light;
        advancedObj["weather_score"] = advanced.weather_score;
        advancedObj["rain_probability"] = advanced.rain_probability;
        advancedObj["sea_level_pressure"] = advanced.sea_level_pressure;
        advancedObj["uv_index"] = advanced.uv_index;
        advancedObj["dli"] = advanced.dli;
        advancedObj["condensation_risk"] = advanced.condensation_risk;
        advancedObj["pressure_trend"] = advanced.pressure_trend;

        JsonObject forecastObj = doc.createNestedObject("forecast");
        forecastObj["valid"] = forecast.valid;
        forecastObj["trend"] = static_cast<int>(forecast.trend);
        forecastObj["text"] = forecast.text;
        forecastObj["confidence"] = forecast.confidence;
        forecastObj["forecast_score"] = forecast.forecast_score;
        forecastObj["score"] = forecast.forecast_score;
        forecastObj["delta_pressure_1h"] = forecast.delta_pressure_1h;
        forecastObj["delta_pressure_3h"] = forecast.delta_pressure_3h;
        forecastObj["rain_probability"] = advanced.rain_probability;
        forecastObj["icon"] = iconToKey(forecast.icon);

        JsonObject alertObj = doc.createNestedObject("alert");
        alertObj["active"] = alert.active;
        alertObj["severity"] = alert.severity;
        alertObj["type"] = alert.type;
        alertObj["message"] = alert.message;
        alertObj["timestamp_ms"] = alert.timestamp;

        JsonObject statusObj = doc.createNestedObject("status");
        statusObj["wifi_connected"] = status.wifi_connected;
        statusObj["mqtt_connected"] = status.mqtt_connected;
        statusObj["wifi_rssi"] = status.wifi_rssi;
        statusObj["free_heap"] = status.free_heap;
        statusObj["uptime_sec"] = status.uptime_sec;
        statusObj["ip_address"] = status.ip_address;
        statusObj["sensor_errors"] = status.sensor_errors;
        statusObj["sensor_cycles"] = _controller->getSensorCycles();
        statusObj["compute_cycles"] = _controller->getComputeCycles();

        JsonArray history = doc.createNestedArray("history");
        for (uint8_t i = 0; i < chart.dataPoints; ++i) {
            JsonObject point = history.createNestedObject();
            point["ts"] = chart.timestamp_unix[i];
            point["temperature"] = chart.temperature[i];
            point["humidity"] = chart.humidity[i];
            point["pressure"] = chart.pressure[i];
            point["light_lux"] = chart.light_lux[i];
        }

        JsonArray notificationsArray = doc.createNestedArray("notifications");
        const unsigned long nowMs = millis();
        for (uint8_t i = 0; i < notifications.count; ++i) {
            const NotificationItem_t& notif = notifications.items[i];
            JsonObject item = notificationsArray.createNestedObject();
            item["active"] = notif.active;
            item["type"] = static_cast<int>(notif.type);
            item["severity"] = static_cast<int>(notif.severity);
            item["severity_key"] = severityToKey(notif.severity);
            item["message"] = notif.message;
            item["timestamp_ms"] = notif.timestamp;
            item["age_sec"] = (nowMs >= notif.timestamp)
                ? ((nowMs - notif.timestamp) / 1000UL)
                : 0UL;
            item["icon"] = iconToKey(notif.icon);
            item["selected"] = (i == notifications.currentIndex);
        }

        EEPROMConfig_t config = {};
        if (_controller->loadStoredConfig(config)) {
            JsonObject settings = doc.createNestedObject("settings");
            appendSettings(settings, config);
        }

        String json;
        serializeJson(doc, json);
        request->send(200, "application/json", json);
    });

    _server->on("/api/settings", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (!_controller) {
            sendJsonError(request, 500, "controller_unavailable");
            return;
        }

        EEPROMConfig_t config = {};
        if (!_controller->loadStoredConfig(config)) {
            sendJsonError(request, 500, "settings_unavailable");
            return;
        }

        DynamicJsonDocument doc(1024);
        doc["ok"] = true;
        appendSettings(doc.createNestedObject("settings"), config);

        String json;
        serializeJson(doc, json);
        request->send(200, "application/json", json);
    });

    _server->on(
        "/api/settings",
        HTTP_POST,
        [](AsyncWebServerRequest* request) {
            (void)request;
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            String* body = index == 0 ? new String() : reinterpret_cast<String*>(request->_tempObject);
            if (!body) {
                sendJsonError(request, 500, "body_allocation_failed");
                return;
            }

            if (index == 0) {
                body->reserve(total);
                request->_tempObject = body;
            }

            body->concat(reinterpret_cast<const char*>(data), len);

            if (index + len != total) {
                return;
            }

            const bool ok = _handleSettingsBody(request, *body);
            delete body;
            request->_tempObject = nullptr;

            if (!ok) {
                sendJsonError(request, 400, "invalid_settings_payload");
            }
        }
    );

    _server->on(
        "/api/command",
        HTTP_POST,
        [](AsyncWebServerRequest* request) {
            (void)request;
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            String* body = index == 0 ? new String() : reinterpret_cast<String*>(request->_tempObject);
            if (!body) {
                sendJsonError(request, 500, "body_allocation_failed");
                return;
            }

            if (index == 0) {
                body->reserve(total);
                request->_tempObject = body;
            }

            body->concat(reinterpret_cast<const char*>(data), len);

            if (index + len != total) {
                return;
            }

            const bool ok = _handleCommandBody(request, *body);
            delete body;
            request->_tempObject = nullptr;

            if (!ok) {
                sendJsonError(request, 400, "invalid_command_payload");
            }
        }
    );

    _server->serveStatic(
        "/",
        SPIFFS,
        "/",
        "no-store, no-cache, must-revalidate, max-age=0"
    ).setDefaultFile("index.html");
    _server->onNotFound([](AsyncWebServerRequest* request) {
        if (request->url().startsWith("/api/")) {
            sendJsonError(request, 404, "not_found");
            return;
        }

        request->redirect("/");
    });

    LOG_DEBUG_CODE(ErrorCode::NONE, "WebServer", "Routes initialisees");
}

bool WebServerManager::_handleSettingsBody(AsyncWebServerRequest* request, const String& body) {
    if (!_controller) {
        sendJsonError(request, 500, "controller_unavailable");
        return true;
    }

    DynamicJsonDocument doc(1536);
    if (deserializeJson(doc, body) != DeserializationError::Ok) {
        return false;
    }

    EEPROMConfig_t config = {};
    if (!_controller->loadStoredConfig(config)) {
        sendJsonError(request, 500, "settings_unavailable");
        return true;
    }

    if (doc.containsKey("ssid")) {
        const char* ssid = doc["ssid"] | "";
        strncpy(config.ssid, ssid, sizeof(config.ssid) - 1);
        config.ssid[sizeof(config.ssid) - 1] = '\0';
    }

    if (doc.containsKey("password")) {
        const char* password = doc["password"] | "";
        if (password[0] != '\0') {
            strncpy(config.password, password, sizeof(config.password) - 1);
            config.password[sizeof(config.password) - 1] = '\0';
        }
    }

    if (doc.containsKey("brightness")) {
        config.brightness = constrain(static_cast<int>(doc["brightness"]), 0, 255);
    }

    if (doc["calibration"].is<JsonObjectConst>()) {
        JsonObjectConst calibration = doc["calibration"].as<JsonObjectConst>();
        config.calibration_temp_offset = calibration["temperature"] | config.calibration_temp_offset;
        config.calibration_humidity_offset = calibration["humidity"] | config.calibration_humidity_offset;
        config.calibration_pressure_offset = calibration["pressure"] | config.calibration_pressure_offset;
    }

    if (doc["alerts"].is<JsonObjectConst>()) {
        JsonObjectConst alerts = doc["alerts"].as<JsonObjectConst>();
        config.alert_temp_high = alerts["temp_high"] | config.alert_temp_high;
        config.alert_temp_low = alerts["temp_low"] | config.alert_temp_low;
        config.alert_temp_frost = alerts["temp_frost"] | config.alert_temp_frost;
        config.alert_humidity_high = alerts["humidity_high"] | config.alert_humidity_high;
        config.alert_humidity_low = alerts["humidity_low"] | config.alert_humidity_low;
        config.alert_pressure_low = alerts["pressure_low"] | config.alert_pressure_low;
        config.alert_pressure_drop_1h = alerts["pressure_drop_1h"] | config.alert_pressure_drop_1h;
        config.alert_heat_index_high = alerts["heat_index_high"] | config.alert_heat_index_high;
        config.alert_lux_high = alerts["lux_high"] | config.alert_lux_high;
    }

    const bool reconnectWiFi = doc["reconnect_wifi"] | true;
    const bool saved = _controller->saveStoredConfig(config, reconnectWiFi);

    StaticJsonDocument<256> response;
    response["ok"] = saved;
    response["message"] = saved ? "settings_saved" : "settings_save_failed";

    String json;
    serializeJson(response, json);
    request->send(saved ? 200 : 500, "application/json", json);
    return true;
}

bool WebServerManager::_handleCommandBody(AsyncWebServerRequest* request, const String& body) {
    if (!_controller) {
        sendJsonError(request, 500, "controller_unavailable");
        return true;
    }

    DynamicJsonDocument doc(256);
    if (deserializeJson(doc, body) != DeserializationError::Ok) {
        return false;
    }

    const char* action = doc["action"] | "";
    if (action[0] == '\0') {
        return false;
    }

    const bool ok = _controller->executeWebCommand(action);

    StaticJsonDocument<192> response;
    response["ok"] = ok;
    response["action"] = action;

    String json;
    serializeJson(response, json);
    request->send(ok ? 200 : 500, "application/json", json);
    return true;
}
