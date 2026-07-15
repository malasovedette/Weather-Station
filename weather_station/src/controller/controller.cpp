#include "controller.hpp"
#include <esp_heap_caps.h>

// ═══════════════════════════════════════════════════════
//  SINGLETON
// ═══════════════════════════════════════════════════════

WeatherController* WeatherController::_instance = nullptr;

// ═══════════════════════════════════════════════════════
//  CONSTRUCTEURS
// ═══════════════════════════════════════════════════════


WeatherController::WeatherController()
    : _networkManager(nullptr),
      _webServer(nullptr),
      _storageManager(nullptr),
      _currentPage(0),
      _brightness(Config::UI::BRIGHTNESS_DEFAULT),
      _prevBrightness(Config::UI::BRIGHTNESS_DEFAULT),
      _backlightOn(true),
      _editingBrightness(false),
      _lastSensorUpdate(0),
      _lastComputeUpdate(0),
      _lastCloudSend(0),
      _lastForecastHistorySave(0),
    
      _webServerState(WebServerState::IDLE),
      _webServerStateTs(0),
      _mqttAttemptsForWS(0),
      _webServerStarted(false),
      _webServerToastPending(false),
      _webServerStartRequested(false)
{
    _instance = this;
    memset(&_notifications, 0, sizeof(_notifications));
    memset(&_chartHistory,  0, sizeof(_chartHistory));
}
WeatherController::WeatherController(NetworkManager&   networkManager,
                                     WebServerManager& webServer,
                                     StorageManager&   storageManager)
    : _networkManager(&networkManager),
      _webServer(&webServer),
      _storageManager(&storageManager),
      _currentPage(0),
      _brightness(Config::UI::BRIGHTNESS_DEFAULT),
      _prevBrightness(Config::UI::BRIGHTNESS_DEFAULT),
      _backlightOn(true),
      _editingBrightness(false),
      _lastSensorUpdate(0),
      _lastComputeUpdate(0),
      _lastCloudSend(0),
      _lastForecastHistorySave(0),
      _webServerState(WebServerState::IDLE),
      _webServerStateTs(0),
      _mqttAttemptsForWS(0),
      _webServerStarted(false),
      _webServerToastPending(false),
      _webServerStartRequested(false)
{
    _instance = this;
    memset(&_notifications, 0, sizeof(_notifications));
    memset(&_chartHistory,  0, sizeof(_chartHistory));
}

WeatherController::WeatherController(WeatherModel&     model,
                                     ButtonManager&    buttons,
                                     NetworkManager&   networkManager,
                                     WebServerManager& webServer,
                                     StorageManager&   storageManager)
    : _model(model),
      _buttons(buttons),
      _networkManager(&networkManager),
      _webServer(&webServer),
      _storageManager(&storageManager),
      _currentPage(0),
      _brightness(Config::UI::BRIGHTNESS_DEFAULT),
      _prevBrightness(Config::UI::BRIGHTNESS_DEFAULT),
      _backlightOn(true),
      _editingBrightness(false),
      _lastSensorUpdate(0),
      _lastComputeUpdate(0),
      _lastCloudSend(0),
      _lastForecastHistorySave(0),
    
      _webServerState(WebServerState::IDLE),
      _webServerStateTs(0),
      _mqttAttemptsForWS(0),
      _webServerStarted(false),
      _webServerToastPending(false),
      _webServerStartRequested(false)
{
    _instance = this;
    memset(&_notifications, 0, sizeof(_notifications));
    memset(&_chartHistory,  0, sizeof(_chartHistory));
}
WeatherController::~WeatherController() {
    _instance = nullptr;
}

// ═══════════════════════════════════════════════════════
//  INITIALISATION
// ═══════════════════════════════════════════════════════

bool WeatherController::begin() {
    LOG_INFO_CODE(ErrorCode::NONE, "WeatherController", "Initialisation...");

    // ════════ ÉTAPE 1 : SPIBusLock ════════
    if (!SPIBusLock::begin()) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                       "Échec init SPIBusLock");
        return false;
    }

    // Forcer CS à HIGH avant initialisation TFT
    pinMode(Config::Pins::UI_CS, OUTPUT);
    digitalWrite(Config::Pins::UI_CS, HIGH);
    pinMode(Config::Pins::SD_CS, OUTPUT);
    digitalWrite(Config::Pins::SD_CS, HIGH);
    delay(50);

    // ════════ ÉTAPE 2 : TFT EN PREMIER ════════
    {
        SPIBusLock::Guard lock;
        if (!lock.locked()) {
            LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                           "Impossible de verrouiller SPI pour TFT");
            return false;
        }

        if (!_view.begin()) {
            LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                           "Échec View/LVGL");
            return false;
        }

        _view.setNetworkManager(_networkManager);
        _view.renderLoading(0, "Initialisation modules...");
    }

    // Attendre stabilisation bus SPI après init TFT
    delay(300);

    // ════════ ÉTAPE 3 : Modèle de données ════════
    if (!_model.begin()) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                       "Échec Model");
        return false;
    }

    // ════════ ÉTAPE 4 : Storage SD (APRÈS TFT) ════════
    if (_storageManager && !_storageManager->begin()) {
        LOG_WARNING_CODE(ErrorCode::STORAGE_SD_FAILED, "WeatherController",
                         "Storage indisponible — continuant sans SD");
        // Non bloquant
    }

    _view.renderLoading(40, "Initialisation capteurs...");

    // ════════ ÉTAPE 5 : Capteurs I2C ════════
    if (!_sensors.begin()) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                       "Échec Capteurs");
        // Non bloquant — on continue
    }

    _view.renderLoading(55, "Finalisation...");

    // ════════ ÉTAPE 6 : RTC ════════
    if (!_rtc.begin()) {
        LOG_WARNING_CODE(ErrorCode::RTC_FAIL, "WeatherController",
                         "RTC indisponible");
    }

    // ════════ ÉTAPE 7 : Boutons ════════
    if (!_buttons.begin()) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                       "Échec Buttons");
        return false;
    }

    _buttons.setDebounceTime(80);
    _buttons.setCallback([](button_id_t id, button_event_t event) {
        if (_instance) _instance->onButtonEvent(id, event);
    });

    if (!(_storageManager && _storageManager->isSDAvailable())) {
        LOG_WARNING_CODE(ErrorCode::SD_CARD_FAIL, "WeatherController",
                         "Archivage SD indisponible");
    }

    _alerts.setThresholds(_model.getAlertThresholds());

    // ════════ ÉTAPE 8 : Réseau ════════
    if (_networkManager && !_networkManager->begin()) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED, "WeatherController",
                       "Échec Network");
        return false;
    }
if (_webServer) {
    _webServerState   = WebServerState::WAITING_MQTT;
    _webServerStateTs = 0;
    _mqttAttemptsForWS = 0;
    LOG_INFO_CODE(ErrorCode::NONE, "WeatherController",
                  "WebServer en attente connexion MQTT...");
}

// Callback commandes MQTT
if (_networkManager) {
    _networkManager->setCommandCallback(
        [](const char* topic, const char* payload) {
            LOG_INFO_CODE(ErrorCode::NONE, "Network",
                          "Commande reçue → %s : %s", topic, payload);
            if (_instance) _instance->_handleCommand(topic, payload);
        }
    );
}


    _view.renderLoading(80, "Demarrage services...");
    _view.renderLoading(100, "Pret !");
    delay(500);

    LOG_INFO_CODE(ErrorCode::NONE, "WeatherController", "✓ Contrôleur prêt");
    return true;
}

// ═══════════════════════════════════════════════════════
//  BOUTONS
// ═══════════════════════════════════════════════════════

void WeatherController::updateButtons() {
    _buttons.update();
}

void WeatherController::onButtonEvent(button_id_t id, button_event_t event) {
    if (event != BTN_EVENT_CLICK && event != BTN_EVENT_LONG_PRESS) return;

    const ViewManager::ScreenId currentScreen = _view.getCurrentScreen();

    // ── Écran Prévision ──────────────────────────────
    if (currentScreen == ViewManager::ScreenId::PREVISION) {
        if (id == BTN_CANCEL && event == BTN_EVENT_CLICK) {
            _view.goBack();
            return;
        }
    }

    // ── Écran Alertes ────────────────────────────────
    if (currentScreen == ViewManager::ScreenId::ALERTS &&
        !_editingBrightness) {
        switch (id) {
            case BTN_UP:
                if (event == BTN_EVENT_CLICK)
                    _view.scrollNotificationsUp();
                return;
            case BTN_DOWN:
                if (event == BTN_EVENT_CLICK)
                    _view.scrollNotificationsDown();
                return;
            case BTN_OK:
                if (event == BTN_EVENT_CLICK) {
                    _executeViewCommand(_view.activateSelection());
                }
                return;
            case BTN_CANCEL:
                if (event == BTN_EVENT_CLICK)
                    _view.goBack();
                return;
            default:
                break;
        }
    }

    // ── Mode édition luminosité ───────────────────────
    if (_editingBrightness) {
        switch (id) {
            case BTN_UP:
                _brightness = static_cast<uint8_t>(
                    (event == BTN_EVENT_LONG_PRESS)
                        ? min(255, (int)_brightness + 50)
                        : min(255, (int)_brightness + 15));
                _view.updateBrightnessBar(_brightness);
                return;
            case BTN_DOWN:
                _brightness = static_cast<uint8_t>(
                    (event == BTN_EVENT_LONG_PRESS)
                        ? max(0, (int)_brightness - 50)
                        : max(0, (int)_brightness - 15));
                _view.updateBrightnessBar(_brightness);
                return;
            case BTN_OK:
                if (event == BTN_EVENT_CLICK) {
                    _editingBrightness = false;
                    _view.setBrightnessEditing(false);
                    if (_storageManager)
                        _storageManager->saveBrightness(_brightness);
                    _view.previousSelection();
                }
                return;
            case BTN_CANCEL:
                if (event == BTN_EVENT_CLICK) {
                    _brightness        = _prevBrightness;
                    _editingBrightness = false;
                    _view.setBrightnessEditing(false);
                    _view.updateBrightnessBar(_brightness);
                }
                return;
            default:
                return;
        }
    }

    // ── Navigation générale ───────────────────────────
    switch (id) {
        case BTN_UP:
            (event == BTN_EVENT_LONG_PRESS)
                ? setBrightness(
                      static_cast<uint8_t>(
                          min(255, (int)_brightness + 50)))
                : _view.previousSelection();
            break;

        case BTN_DOWN:
            (event == BTN_EVENT_LONG_PRESS)
                ? setBrightness(
                      static_cast<uint8_t>(
                          max(0, (int)_brightness - 50)))
                : _view.nextSelection();
            break;

        case BTN_OK:
            if (event == BTN_EVENT_CLICK) {
                _executeViewCommand(_view.activateSelection());
            }
            break;

        case BTN_CANCEL:
            (event == BTN_EVENT_LONG_PRESS)
                ? setBacklight(!_backlightOn)
                : _view.goBack();
            break;

        default:
            break;
    }
}

void WeatherController::_executeViewCommand(ViewManager::Command command) {
    switch (command) {
        case ViewManager::Command::ACKNOWLEDGE_ALERT:
            _alerts.clearCurrent();
            _model.setCurrentAlert(_alerts.getCurrentAlert());
            break;

        case ViewManager::Command::CLEAR_ALERTS:
            _alerts.clearAll();
            _model.setCurrentAlert(_alerts.getCurrentAlert());
            break;

        case ViewManager::Command::TOGGLE_WIFI:
            if (_networkManager) {
                if (_networkManager->isWiFiConnected()) {
                    _networkManager->disconnectMQTT();
                    _networkManager->disconnectWiFi();
                    _view._showToast("WiFi desactive", 5000);
                } else {
                    _view._showToast("Connexion WiFi...", 5000);
                    _networkManager->connectWiFi();
                }
                _view._refreshSelectionVisuals();
            }
            break;

        case ViewManager::Command::SYNC_RTC:
            if (_networkManager && _networkManager->isWiFiConnected()) {
                if (_rtc.syncFromWiFi()) {
                    LOG_INFO_CODE(ErrorCode::RTC_SYNC,
                        "Controller",
                        "✓ RTC synchronisé avec succès");
                    WeatherData_t data = _model.getWeatherData();
                    _rtc.readRTC(data);
                    _model.setWeatherData(data);
                } else {
                    LOG_ERROR_CODE(ErrorCode::RTC_SYNC_ERROR,
                        "Controller",
                        "✗ Échec synchronisation RTC");
                }
            } else {
                LOG_WARNING_CODE(
                    ErrorCode::NETWORK_WIFI_FAILED,
                    "Controller",
                    "WiFi non connecté — sync RTC impossible");
            }
            break;

        case ViewManager::Command::ENTER_BRIGHTNESS_EDIT:
            _editingBrightness = true;
            _prevBrightness    = _brightness;
            _view.setBrightnessEditing(true);
            break;

        case ViewManager::Command::ERASE_DATA:
            if (_storageManager) {
                if (_storageManager->eraseAllData()) {
                    LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                        "✓ Données SD effacées");
                    memset(&_chartHistory, 0, sizeof(_chartHistory));
                } else {
                    LOG_ERROR_CODE(
                        ErrorCode::STORAGE_FILE_ERROR,
                        "Controller",
                        "✗ Échec effacement SD");
                }
            }
            break;

        case ViewManager::Command::NONE:
        default:
            break;
    }
}

// ═══════════════════════════════════════════════════════
//  CLOUD SNAPSHOT
//  Capture atomique — appelé SOUS mutex par _cloudTask
// ═══════════════════════════════════════════════════════

WeatherController::CloudSnapshot
WeatherController::getCloudSnapshot() const {
    CloudSnapshot snap;
    snap.weather  = _model.getWeatherData();
    snap.advanced = _model.getAdvancedData();
    snap.forecast = _model.getForecast();
    snap.status   = getSystemStatus();
    snap.valid    = (snap.weather.timestamp != 0);
    return snap;
}


void WeatherController::publishCloudSnapshot(
    const CloudSnapshot& snap)
{
    if (!_networkManager) return;
    if (!snap.valid)       return;

    if (!_networkManager->isWiFiConnected() ||
        !_networkManager->isMQTTConnected()) return;

    // ── Throttle ──────────────────────────────────────
    const unsigned long now = millis();
    if (_lastCloudSend != 0 &&
        now - _lastCloudSend < Config::Timing::CLOUD_SEND_MS) {
        return;  // Trop tôt → on ne publie pas
    }
    _lastCloudSend = now;

    // ── Publication ───────────────────────────────────
    _networkManager->publishWeatherData(snap.weather);
    _networkManager->publishAdvancedData(snap.advanced);
    _networkManager->publishForecast(snap.forecast);
    _networkManager->publishSystemStatus(snap.status);
}

void WeatherController::updateCloud() {
    if (!_networkManager) return;

    // ── Loop réseau (WiFi + MQTT keepalive) ──────────
    _networkManager->loop();

    // ── Machine à états WebServer différé ────────────
    _updateWebServerState();

    // ── Synchronisation RTC périodique ───────────────
    static unsigned long lastRTCSync = 0;
    const unsigned long  now         = millis();

    if ((now - lastRTCSync >= Config::Time::RTC_SYNC_INTERVAL_MS) ||
        lastRTCSync == 0) {
        if (_rtc.isRTCOK() && _networkManager->isWiFiConnected()) {
            if (_rtc.syncFromWiFi()) {
                LOG_INFO_CODE(ErrorCode::RTC_SYNC, "Controller",
                              "✓ RTC synchronisé automatiquement");
                lastRTCSync = now;
            }
        }
    }
}

// ═══════════════════════════════════════════════════════
//  UPDATE SENSORS
// ═══════════════════════════════════════════════════════

void WeatherController::updateSensors() {
    _sensors.update();

    WeatherData_t data = _sensors.getWeatherData();
    if (_rtc.isRTCOK()) _rtc.readRTC(data);

    // Ajout point pression pour prévisions
    if (data.bme280_ok && data.timestamp != 0 &&
        (data.timestamp - _lastForecastHistorySave >=
             Config::Timing::HISTORY_SAVE_MS ||
         _lastForecastHistorySave == 0)) {
        _forecast.addPressurePoint(data.pressure, data.timestamp);
        _lastForecastHistorySave = data.timestamp;
    }

    _model.setWeatherData(data);

    // Historique graphique (fenêtre glissante 15 points)
    static unsigned long lastChartPointMs        = 0;
    constexpr unsigned long CHART_POINT_INTERVAL = 10000UL;
    const unsigned long now                      = millis();

    if (data.bme280_ok && data.timestamp != 0 &&
        (now - lastChartPointMs >= CHART_POINT_INTERVAL ||
         lastChartPointMs == 0)) {

        // Décalage du buffer
        for (uint8_t i = 0; i < 14; i++) {
            _chartHistory.temperature[i]    = _chartHistory.temperature[i + 1];
            _chartHistory.humidity[i]       = _chartHistory.humidity[i + 1];
            _chartHistory.pressure[i]       = _chartHistory.pressure[i + 1];
            _chartHistory.light_lux[i]      = _chartHistory.light_lux[i + 1];
            _chartHistory.timestamp_unix[i] = _chartHistory.timestamp_unix[i + 1];
        }

        // Nouveau point
        _chartHistory.temperature[14]    = data.temperature;
        _chartHistory.humidity[14]       = data.humidity;
        _chartHistory.pressure[14]       = data.pressure;
        _chartHistory.light_lux[14]      = data.light_lux;
        _chartHistory.timestamp_unix[14] = data.timestamp;

        if (_chartHistory.dataPoints < 15) _chartHistory.dataPoints++;

        lastChartPointMs = now;
    }
}

// ═══════════════════════════════════════════════════════
//  PROCESS LOGGING
//  Appelé UNIQUEMENT par _logicTask() (hors mutex)
// ═══════════════════════════════════════════════════════

void WeatherController::processLogging() {
    if (!_storageManager || !_storageManager->isSDAvailable()) return;

    const unsigned long now = millis();
    if (_lastSensorUpdate != 0 &&
        now - _lastSensorUpdate < Config::Storage::DATA_SAVE_INTERVAL_MS)
        return;

    const WeatherData_t weather = _model.getWeatherData();
    if (weather.timestamp == 0 ||
        (!weather.bme280_ok && !weather.bh1750_ok))
        return;

    const bool weatherSaved  =
        _storageManager->archiveDataPoint(weather);
    const bool advancedSaved =
        _storageManager->archiveAdvancedData(_model.getAdvancedData());

    if (weatherSaved) {
        _lastSensorUpdate = now;
        _storageManager->rotateLogFiles();
        LOG_DEBUG_CODE(ErrorCode::NONE, "Controller",
                       "Archivage: meteo=%s avance=%s",
                       weatherSaved  ? "OK" : "KO",
                       advancedSaved ? "OK" : "KO");
    }
}

// ═══════════════════════════════════════════════════════
//  UPDATE COMPUTE
// ═══════════════════════════════════════════════════════

void WeatherController::updateCompute() {
    WeatherData_t weather = _model.getWeatherData();
    if (weather.timestamp == 0) return;

    // Calculs avancés (point de rosée, humidex, etc.)
    AdvancedData_t advanced;
    _calculator.calculateAll(weather, advanced);
    if (advanced.valid) _model.setAdvancedData(advanced);

    // Prévisions (cadence lente)
    const unsigned long now = millis();
    if (now - _lastComputeUpdate >= Config::Timing::FORECAST_CALC_MS ||
        _lastComputeUpdate == 0) {
        Forecast_t forecast;
        _forecast.calculate(weather, forecast);
        if (forecast.valid) _model.setForecast(forecast);
        _lastComputeUpdate = now;
    }

    // Alertes
    _alerts.check(weather, _model.getAdvancedData(), _model.getForecast());
    Alert_t currentAlert = _alerts.getCurrentAlert();
    _model.setCurrentAlert(currentAlert);
    if (currentAlert.active)
        _addNotification(currentAlert, _model.getForecast());
}

// ═══════════════════════════════════════════════════════
//  UPDATE VIEW
// ═══════════════════════════════════════════════════════

void WeatherController::updateView() {
    static bool loadingCompleted   = false;
    static bool chartScreenActive  = false;
    static bool alertsScreenActive = false;
    const auto flushPendingUi = [this]() {
        if (_webServerToastPending) {
            _view._showToast("Serveur web actif", 4000);
            _webServerToastPending = false;
        }
    };

    const WeatherData_t weather = _model.getWeatherData();

    // Pas encore de données capteurs
    if (weather.timestamp == 0) {
        loadingCompleted   = false;
        chartScreenActive  = false;
        alertsScreenActive = false;
        _view.renderLoading(50, "Attente capteurs...");
        flushPendingUi();
        _view.update();
        return;
    }

    // Écran de chargement en cours
    if (_view.isLoadingScreenActive()) {
        if (!loadingCompleted) {
            _view.renderLoading(100, "Capteurs prets");
            flushPendingUi();
            _view.update();
            loadingCompleted = true;
            return;
        }
        _view.showHomeScreen();
        loadingCompleted   = false;
        chartScreenActive  = false;
        alertsScreenActive = false;
        return;
    }

    const ViewManager::ScreenId screen = _view.getCurrentScreen();

    // Écran Alertes
    if (screen == ViewManager::ScreenId::ALERTS) {
        if (!alertsScreenActive) {
            _view.renderNotifications(_notifications);
            alertsScreenActive = true;
        }
        flushPendingUi();
        _view.update();
        return;
    }
    alertsScreenActive = false;

    // Écran Graphiques
    if (screen == ViewManager::ScreenId::CHARTS) {
        if (!chartScreenActive) {
            LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                          "Affichage graphique");
            chartScreenActive = true;
        }
        _view.renderCharts(getChartData());
        flushPendingUi();
        _view.update();
        return;
    }
    chartScreenActive = false;

    // Écran Prévision
    if (screen == ViewManager::ScreenId::PREVISION) {
        _view.renderWeatherPrevision(_model.getForecast(), _forecast);
        flushPendingUi();
        _view.update();
        return;
    }

    // Écran Configuration
    if (screen == ViewManager::ScreenId::CONFIGURATION) {
        _view._refreshSelectionVisuals();
        flushPendingUi();
        _view.update();
        return;
    }

    // Écran Paramètres
    if (screen == ViewManager::ScreenId::PARAMETERS) {
        _view.updateBrightnessBar(_brightness);
        flushPendingUi();
        _view.update();
        return;
    }

    // Écran Accueil (défaut)
    _view.renderHome(weather,
                     _model.getForecast(),
                     _model.getCurrentAlert(),
                     getSystemStatus(),
                     _brightness);
    flushPendingUi();
    _view.update();
}

// ═══════════════════════════════════════════════════════
//  CONTRÔLES
// ═══════════════════════════════════════════════════════

void WeatherController::setBacklight(bool on) {
    _backlightOn = on;
}

void WeatherController::setBrightness(uint8_t level) {
    _brightness = static_cast<uint8_t>(constrain(level, 0, 255));
}

// ═══════════════════════════════════════════════════════
//  GETTERS
// ═══════════════════════════════════════════════════════

WeatherData_t  WeatherController::getCurrentWeather() const {
    return _model.getWeatherData();
}
AdvancedData_t WeatherController::getAdvancedData() const {
    return _model.getAdvancedData();
}
Forecast_t     WeatherController::getForecast() const {
    return _model.getForecast();
}
Alert_t        WeatherController::getCurrentAlert() const {
    return _model.getCurrentAlert();
}

SystemStatus_t WeatherController::getSystemStatus() const {
    SystemStatus_t s = _model.getSystemStatus();

    s.wifi_connected = _networkManager
                       ? _networkManager->isWiFiConnected()       : false;
    s.mqtt_connected = _networkManager
                       ? _networkManager->isMQTTConnected()       : false;
    s.wifi_rssi      = _networkManager
                       ? _networkManager->getWiFiSignalStrength() : -100;
    s.sensor_errors  = _sensors.getErrorCount();
    s.free_heap      = ESP.getFreeHeap();
    s.uptime_sec     = millis() / 1000UL;

    if (_networkManager) {
        const String ip = _networkManager->getWiFiIP();
        strncpy(s.ip_address, ip.c_str(), sizeof(s.ip_address) - 1);
        s.ip_address[sizeof(s.ip_address) - 1] = '\0';
    } else {
        s.ip_address[0] = '\0';
    }

    return s;
}

NotificationBuffer_t WeatherController::getNotifications() const {
    return _notifications;
}

uint32_t WeatherController::getSensorCycles()  const {
    return _model.getSensorCycles();
}
uint32_t WeatherController::getComputeCycles() const {
    return _model.getComputeCycles();
}

ChartData_t WeatherController::getChartData() const {
    ChartData_t chartData;
    memset(&chartData, 0, sizeof(ChartData_t));

    // Essai lecture SD
    if (_storageManager && _storageManager->isSDAvailable()) {
        SPIBusLock::Guard lock(0);
        if (lock.locked()) {
            SPIBusLock::selectSD();
            HistoryPoint_t history[Config::Storage::RECENT_HISTORY_POINTS];
            uint8_t count = 0;

            if (_storageManager->readLast24Hours(history, count) &&
                count > 0) {
                chartData.dataPoints = min(
                    count,
                    static_cast<uint8_t>(
                        Config::Storage::RECENT_HISTORY_POINTS));

                for (uint8_t i = 0; i < chartData.dataPoints; i++) {
                    chartData.temperature[i]    = history[i].temperature;
                    chartData.humidity[i]        = history[i].humidity;
                    chartData.pressure[i]        = history[i].pressure;
                    chartData.light_lux[i]       = history[i].light_lux;
                    chartData.timestamp_unix[i]  = history[i].timestamp_unix;
                }
                SPIBusLock::deselectAll();
                return chartData;
            }
            SPIBusLock::deselectAll();
        } else {
            LOG_DEBUG_CODE(ErrorCode::NONE, "Controller",
                           "SD occupée — utilisation cache mémoire");
        }
    }

    // Fallback : cache mémoire
    if (_chartHistory.dataPoints > 0) {
        chartData.dataPoints = min(_chartHistory.dataPoints,
                                   static_cast<uint8_t>(15));
        memcpy(chartData.temperature,
               _chartHistory.temperature,
               sizeof(chartData.temperature));
        memcpy(chartData.humidity,
               _chartHistory.humidity,
               sizeof(chartData.humidity));
        memcpy(chartData.pressure,
               _chartHistory.pressure,
               sizeof(chartData.pressure));
        memcpy(chartData.light_lux,
               _chartHistory.light_lux,
               sizeof(chartData.light_lux));
        memcpy(chartData.timestamp_unix,
               _chartHistory.timestamp_unix,
               sizeof(chartData.timestamp_unix));
        return chartData;
    }

    return chartData;
}

// ═══════════════════════════════════════════════════════
//  CONFIG PERSISTANTE
// ═══════════════════════════════════════════════════════

bool WeatherController::loadStoredConfig(EEPROMConfig_t& config) const {
    return _storageManager && _storageManager->loadConfig(config);
}

void WeatherController::_applyStoredConfig(const EEPROMConfig_t& config,
                                            bool reconnectWiFi) {
    _brightness = static_cast<uint8_t>(constrain(config.brightness, 0, 255));

    _sensors.setCalibrationOffsets(
        config.calibration_temp_offset,
        config.calibration_humidity_offset,
        config.calibration_pressure_offset);

    AlertThresholds_t thresholds    = {};
    thresholds.temp_high            = config.alert_temp_high;
    thresholds.temp_low             = config.alert_temp_low;
    thresholds.temp_frost           = config.alert_temp_frost;
    thresholds.humidity_high        = config.alert_humidity_high;
    thresholds.humidity_low         = config.alert_humidity_low;
    thresholds.pressure_low         = config.alert_pressure_low;
    thresholds.pressure_drop_1h     = config.alert_pressure_drop_1h;
    thresholds.heat_index_high      = config.alert_heat_index_high;
    thresholds.lux_high             = config.alert_lux_high;
    _model.setAlertThresholds(thresholds);
    _alerts.setThresholds(thresholds);

    if (_networkManager) {
        _networkManager->setWiFiCredentials(config.ssid, config.password);
        if (reconnectWiFi) {
            _networkManager->disconnectMQTT();
            _networkManager->disconnectWiFi();
            _networkManager->connectWiFi();
        }
    }

}

bool WeatherController::saveStoredConfig(const EEPROMConfig_t& config,
                                          bool reconnectWiFi) {
    if (!_storageManager)                    return false;
    if (!_storageManager->saveConfig(config)) return false;
    _applyStoredConfig(config, reconnectWiFi);
    return true;
}

// ═══════════════════════════════════════════════════════
//  COMMANDES WEB
// ═══════════════════════════════════════════════════════

bool WeatherController::executeWebCommand(const char* action) {
    if (!action) return false;

    if (strcmp(action, "toggle_wifi") == 0 && _networkManager) {
        if (_networkManager->isWiFiConnected()) {
            _networkManager->disconnectMQTT();
            _networkManager->disconnectWiFi();
        } else {
            _networkManager->connectWiFi();
        }
        return true;
    }

    if (strcmp(action, "sync_rtc") == 0) {
        return _networkManager &&
               _networkManager->isWiFiConnected() &&
               _rtc.syncFromWiFi();
    }

    if (strcmp(action, "erase_data") == 0) {
        return _storageManager && _storageManager->eraseAllData();
    }

    return false;
}

// ═══════════════════════════════════════════════════════
//  COMMANDES MQTT
// ═══════════════════════════════════════════════════════

void WeatherController::_handleCommand(const char* topic,
                                        const char* payload) {
    LOG_DEBUG_CODE(ErrorCode::NONE, "Controller",
                   "Commande: %s = %s", topic, payload);

    if (strstr(topic, "brightness")) {
        setBrightness(
            static_cast<uint8_t>(constrain(atoi(payload), 0, 255)));
    }
}

// ═══════════════════════════════════════════════════════
//  NOTIFICATIONS
// ═══════════════════════════════════════════════════════

void WeatherController::_addNotification(const Alert_t&   alert,
                                          const Forecast_t& forecast) {
    // Anti-doublon : même type + même message dans la dernière minute
    if (_notifications.count > 0) {
        const NotificationItem_t& last =
            _notifications.items[_notifications.count - 1];
        if (last.type == alert.type &&
            strcmp(last.message, alert.message) == 0 &&
            (millis() - last.timestamp) < 60000UL) {
            return;
        }
    }

    // Buffer circulaire
    if (_notifications.count >= MAX_NOTIFICATIONS) {
        for (uint8_t i = 0; i < MAX_NOTIFICATIONS - 1; i++) {
            _notifications.items[i] = _notifications.items[i + 1];
        }
        _notifications.count = MAX_NOTIFICATIONS - 1;
    }

    NotificationItem_t& notif = _notifications.items[_notifications.count];
    notif.active              = alert.active;
    notif.type                = alert.type;
    notif.severity            = alert.severity;
    strncpy(notif.message, alert.message, sizeof(notif.message) - 1);
    notif.message[sizeof(notif.message) - 1] = '\0';
    notif.timestamp                           = millis();
    notif.icon                                = forecast.icon;

    _notifications.count++;
    _notifications.currentIndex = _notifications.count - 1;

    LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                  "Notification → type=%d : %s",
                  static_cast<int>(alert.type), alert.message);
}

// ═══════════════════════════════════════════════════════
//  WEBSERVER — Machine à états
//  Appelée par updateCloud() depuis _cloudTask (Core 0)
//  NE démarre PAS directement le WebServer.
//  Pose uniquement le flag _webServerStartRequested.
// ═══════════════════════════════════════════════════════

void WeatherController::_updateWebServerState() {

    // Déjà démarré ou flag déjà posé → rien à faire
    if (_webServerStarted || _webServerStartRequested || !_webServer)
        return;

    const unsigned long now = millis();

    switch (_webServerState) {

        // ── IDLE : pas encore initialisé ─────────────
        case WebServerState::IDLE:
            break;

        // ── WAITING_MQTT : surveillance MQTT ─────────
        case WebServerState::WAITING_MQTT: {

            // Pas de NetworkManager → démarrage immédiat
            if (!_networkManager) {
                _webServerStartRequested = true;
                _webServerState = WebServerState::STARTING;
                break;
            }

            // Tant que le WiFi n'est pas connecté, on ne déclenche pas
            // le délai de repli vers le WebServer local.
            if (!_networkManager->isWiFiConnected()) {
                _webServerStateTs = 0;
                break;
            }

            if (_webServerStateTs == 0) {
                _webServerStateTs = now;
                LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                    "WiFi OK — attente MQTT jusqu'a %lus avant repli WebServer",
                    WS_FALLBACK_DELAY_MS / 1000UL);
            }

            // MQTT connecté → phase stabilisation
            if (_networkManager->isMQTTConnected()) {
                LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                    "MQTT connecté — stabilisation %lus avant WebServer",
                    WS_STABILIZE_DELAY_MS / 1000UL);
                _webServerState   = WebServerState::WAITING_STABILIZE;
                _webServerStateTs = now;
                break;
            }

            // 3 échecs MQTT → WebServer local + pause MQTT
            if (_networkManager->getMQTTRetryCount() >=
                    WS_MAX_MQTT_ATTEMPTS) {
                LOG_WARNING_CODE(ErrorCode::NETWORK_MQTT_FAILED,
                    "Controller",
                    "%u échecs MQTT — WebServer local immédiat, "
                    "MQTT pause %lu min",
                    WS_MAX_MQTT_ATTEMPTS,
                    WS_MQTT_PAUSE_MS / 60000UL);

                _networkManager->disableMQTTFor(WS_MQTT_PAUSE_MS);
                _webServerStartRequested = true;
                _webServerState = WebServerState::STARTING;
                break;
            }

            // MQTT toujours indisponible mais WiFi OK → on ne bloque pas
            // l'acces local au serveur web plus longtemps.
            if (now - _webServerStateTs >= WS_FALLBACK_DELAY_MS) {
                LOG_WARNING_CODE(ErrorCode::NETWORK_MQTT_FAILED,
                    "Controller",
                    "MQTT indisponible apres %lus — demarrage WebServer local",
                    WS_FALLBACK_DELAY_MS / 1000UL);
                _webServerStartRequested = true;
                _webServerState = WebServerState::STARTING;
            }
            break;
        }

        // ── WAITING_STABILIZE : MQTT OK, on attend ───
        case WebServerState::WAITING_STABILIZE: {

            // MQTT perdu → retour en attente
            if (_networkManager && !_networkManager->isMQTTConnected()) {
                LOG_WARNING_CODE(ErrorCode::NONE, "Controller",
                    "MQTT perdu pendant stabilisation — reset");
                _webServerState   = WebServerState::WAITING_MQTT;
                _webServerStateTs = 0;
                break;
            }

            // Délai écoulé → poser le flag
            if (now - _webServerStateTs >= WS_STABILIZE_DELAY_MS) {
                LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                    "Stabilisation OK — signal démarrage WebServer");
                _webServerStartRequested = true;
                _webServerState = WebServerState::STARTING;
            }
            break;
        }

        // ── STARTING : flag posé, attente Core 1 ─────
        case WebServerState::STARTING:
            // Rien à faire ici
            // handleWebServerStart() sera appelé par _logicTask
            break;

        // ── RUNNING : opérationnel ───────────────────
        case WebServerState::RUNNING:
            break;
    }
}

// ═══════════════════════════════════════════════════════
//  isWebServerStartRequested()
//  Appelé par _logicTask (Core 1) à chaque itération
// ═══════════════════════════════════════════════════════

bool WeatherController::isWebServerStartRequested() const {
    return _webServerStartRequested && !_webServerStarted;
}

// ═══════════════════════════════════════════════════════
//  handleWebServerStart()
//  Appelé EXCLUSIVEMENT depuis _logicTask (Core 1)
//  LVGL reste piloté par la display task.
// ═══════════════════════════════════════════════════════

void WeatherController::handleWebServerStart() {
    if (!_webServerStartRequested || _webServerStarted)
        return;

    if (_startWebServerNow()) {
        _webServerState = WebServerState::RUNNING;
        _webServerToastPending = true;
    }
}

// ═══════════════════════════════════════════════════════
//  _startWebServerNow()
//  Appelé depuis handleWebServerStart() — Core 1
// ═══════════════════════════════════════════════════════


bool WeatherController::_startWebServerNow() {
    if (!_webServer)        return false;
    if (_webServerStarted)  return true;

    vTaskDelay(pdMS_TO_TICKS(2000));

    // ── Diagnostic mémoire complet ────────────────────
    const uint32_t freeHeap     = ESP.getFreeHeap();
    const uint32_t freeInternal =
        heap_caps_get_free_size(
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const uint32_t largestBlock =
        heap_caps_get_largest_free_block(
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    LOG_INFO_CODE(ErrorCode::NONE, "Controller",
        "Mémoire avant WebServer: "
        "freeHeap=%u, freeInternal=%u, largestBlock=%u",
        static_cast<unsigned>(freeHeap),
        static_cast<unsigned>(freeInternal),
        static_cast<unsigned>(largestBlock));
#ifdef CONFIG_ASYNC_TCP_STACK_SIZE
    constexpr uint32_t asyncTcpStack = CONFIG_ASYNC_TCP_STACK_SIZE;
#else
    constexpr uint32_t asyncTcpStack = 8192U * 2U;
#endif
#ifdef CONFIG_ASYNC_TCP_RUNNING_CORE
    constexpr int asyncTcpCore = CONFIG_ASYNC_TCP_RUNNING_CORE;
#else
    constexpr int asyncTcpCore = -1;
#endif
    constexpr uint32_t minBlockForAsyncTcp = asyncTcpStack + 2048U;

    LOG_INFO_CODE(ErrorCode::NONE, "Controller",
        "AsyncTCP config: core=%d, stack=%u",
        asyncTcpCore,
        static_cast<unsigned>(asyncTcpStack));

    if (largestBlock < minBlockForAsyncTcp) {
        LOG_WARNING_CODE(ErrorCode::NONE, "Controller",
            "Bloc contigu insuffisant (%u < %u bytes)",
            static_cast<unsigned>(largestBlock),
            static_cast<unsigned>(minBlockForAsyncTcp));
        return false;
    }

    if (freeHeap < 50000) {
        LOG_WARNING_CODE(ErrorCode::NONE, "Controller",
            "Heap total insuffisant (%u bytes)", 
            static_cast<unsigned>(freeHeap));
        return false;
    }

    LOG_INFO_CODE(ErrorCode::NONE, "Controller",
                  "Démarrage WebServer depuis Core 1...");

    if (!_webServer->begin(*this)) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED,
                       "Controller", "Échec WebServer::begin()");
        _webServerStartRequested = false;
        return false;
    }

    if (!_webServer->start()) {
        LOG_ERROR_CODE(ErrorCode::SENSOR_INIT_FAILED,
                       "Controller", "Échec WebServer::start()");
        _webServerStartRequested = false;
        return false;
    }

    _webServerStarted        = true;
    _webServerStartRequested = false;

    // ── Diagnostic post-démarrage ─────────────────────
    LOG_INFO_CODE(ErrorCode::NONE, "Controller",
        "✓ WebServer démarré (heap=%u, largestBlock=%u)",
        static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(
            heap_caps_get_largest_free_block(
                MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));

    return true;
} 
