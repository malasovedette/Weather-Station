#ifndef __WEATHER_CONTROLLER_HPP__
#define __WEATHER_CONTROLLER_HPP__

#include <Arduino.h>
#include "config.h"
#include "../src/model/model.hpp"
#include "../src/hardWare/input/buttonManager.hpp"
#include "../src/network/networkManager.hpp"
#include "../src/storage/storageManager.hpp"
#include "../src/hardWare/sensorManager/sensorManager.hpp"
#include "../src/hardWare/rtcTime/rtcTime.hpp"
#include "../src/algorithm/weather_prevision/weather_calc.hpp"
#include "../src/algorithm/prevision/forecast.hpp"
#include "../src/notification/alertManager.hpp"
#include "../src/debug/dataLogger/dataLogger.hpp"
#include "../src/network/webServer.hpp"
#include "../src/debug/errorManager/errorManager.hpp"
#include "../src/view/viewManager.hpp"
#include "../src/algorithm/data_type.h"

class WeatherController {
public:
    // ─── Snapshot thread-safe pour la cloud task ─────
    struct CloudSnapshot {
        WeatherData_t  weather;
        AdvancedData_t advanced;
        Forecast_t     forecast;
        SystemStatus_t status;
        bool           valid;
    };

    // ─── Constructeurs ───────────────────────────────
    WeatherController();
    WeatherController(NetworkManager& networkManager,
                      WebServerManager& webServer,
                      StorageManager& storageManager);
    WeatherController(WeatherModel& model,
                      ButtonManager& buttons,
                      NetworkManager& networkManager,
                      WebServerManager& webServer,
                      StorageManager& storageManager);
    ~WeatherController();

    // ─── Cycle de vie ────────────────────────────────
    bool begin();

    // ─── Mises à jour (appelées par RTOS) ────────────
    void updateSensors();
    void updateCompute();
    void updateView();
    void updateButtons();
    void updateCloud();
    void processLogging();

    // ─── Cloud snapshot ──────────────────────────────
    CloudSnapshot getCloudSnapshot() const;
    void publishCloudSnapshot(const CloudSnapshot& snap);

    // ─── Événements boutons ──────────────────────────
    void onButtonEvent(button_id_t id, button_event_t event);

    // ─── Contrôles ───────────────────────────────────
    void setBacklight(bool on);
    void setBrightness(uint8_t level);

    // ─── Config persistante ──────────────────────────
    bool loadStoredConfig(EEPROMConfig_t& config) const;
    bool saveStoredConfig(const EEPROMConfig_t& config,
                          bool reconnectWiFi = true);

    // ─── Commandes web ───────────────────────────────
    bool executeWebCommand(const char* action);

    // ─── Getters ─────────────────────────────────────
    uint32_t       getSensorCycles()   const;
    uint32_t       getComputeCycles()  const;
    WeatherData_t  getCurrentWeather() const;
    AdvancedData_t getAdvancedData()   const;
    Forecast_t     getForecast()       const;
    Alert_t        getCurrentAlert()   const;
    SystemStatus_t getSystemStatus()   const;
    ChartData_t    getChartData()      const;
    NotificationBuffer_t getNotifications() const;

    // ─── WebServer inter-tâches ──────────────────────
    // Appelé depuis _logicTask (Core 1)
    // Flag posé par _cloudTask (Core 0)
    bool isWebServerRunning()          const { return _webServerStarted; }
    bool isWebServerStartRequested()   const;
    void handleWebServerStart();

private:
    // ─── Singleton ───────────────────────────────────
    static WeatherController* _instance;

    // ─── Modèle & Vue ────────────────────────────────
    WeatherModel  _model;
    ViewManager   _view;

    // ─── Gestionnaires matériels ─────────────────────
    ButtonManager     _buttons;
    SensorManager     _sensors;
    RTCManager        _rtc;
    WeatherCalculator _calculator;
    ForecastEngine    _forecast;
    AlertManager      _alerts;
    DataLogger        _logger;

    // ─── Gestionnaires réseau / stockage ─────────────
    NetworkManager*   _networkManager;
    WebServerManager* _webServer;
    StorageManager*   _storageManager;

    // ─── État UI ─────────────────────────────────────
    uint8_t _currentPage;
    uint8_t _brightness;
    uint8_t _prevBrightness;
    bool    _backlightOn;
    bool    _editingBrightness;

    // ─── Historique graphique ────────────────────────
    ChartData_t _chartHistory;

    // ─── Timers ──────────────────────────────────────
    unsigned long _lastSensorUpdate;
    unsigned long _lastComputeUpdate;
    unsigned long _lastCloudSend;
    unsigned long _lastForecastHistorySave;

    // ─── Notifications ───────────────────────────────
    NotificationBuffer_t _notifications;

    // ─── WebServer différé — machine à états ─────────
    //
    //  Flux inter-tâches :
    //  _cloudTask  (Core 0) → pose _webServerStartRequested
    //  _logicTask  (Core 1) → lit le flag et démarre le WS
    //
    //  Le démarrage est différé hors tâche cloud.
    //  La tâche AsyncTCP est épinglée par les build_flags et LVGL reste
    //  piloté par la display task.

    enum class WebServerState : uint8_t {
        IDLE,              // Pas encore activé
        WAITING_MQTT,      // Attente résultat MQTT (max 3 tentatives)
        WAITING_STABILIZE, // MQTT OK → attente 5 s stabilisation
        STARTING,          // Flag posé — en attente Core 1
        RUNNING            // WebServer opérationnel
    };

    WebServerState  _webServerState;
    unsigned long   _webServerStateTs;
    uint8_t         _mqttAttemptsForWS;
    bool            _webServerStarted;
    bool            _webServerToastPending;

    // ✅ volatile : écrit par Core 0, lu par Core 1
    volatile bool   _webServerStartRequested;

    // Constantes
    static constexpr unsigned long WS_STABILIZE_DELAY_MS  = 5000UL;
    static constexpr unsigned long WS_FALLBACK_DELAY_MS   = 15000UL;
    static constexpr unsigned long WS_MQTT_PAUSE_MS        = 1800000UL; // 30 min
    static constexpr uint8_t      WS_MAX_MQTT_ATTEMPTS     = 3;

    // ─── Méthodes privées ────────────────────────────
    void _applyStoredConfig(const EEPROMConfig_t& config,
                             bool reconnectWiFi);
    void _addNotification(const Alert_t& alert,
                           const Forecast_t& forecast);
    void _handleCommand(const char* topic, const char* payload);
    void _executeViewCommand(ViewManager::Command command);

    // WebServer différé
    void _updateWebServerState();   // appelé par updateCloud() — Core 0
    bool _startWebServerNow();      // appelé par handleWebServerStart() — Core 1
};

#endif // __WEATHER_CONTROLLER_HPP__
