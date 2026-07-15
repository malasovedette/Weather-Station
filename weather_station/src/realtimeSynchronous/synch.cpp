#include "../src/realtimeSynchronous/synch.hpp"

// ═══════════════════════════════════════════════════════
//  Constructeur / Destructeur
// ═══════════════════════════════════════════════════════

RealtimeSynchronizer::RealtimeSynchronizer()
    : _controller(nullptr),
      _sharedStateMutex(nullptr),
      _logicTaskHandle(nullptr),
      _displayTaskHandle(nullptr),
      _cloudTaskHandle(nullptr),
      _started(false) {}

RealtimeSynchronizer::~RealtimeSynchronizer() {
    if (_logicTaskHandle) {
        vTaskDelete(_logicTaskHandle);
        _logicTaskHandle = nullptr;
    }
    if (_displayTaskHandle) {
        vTaskDelete(_displayTaskHandle);
        _displayTaskHandle = nullptr;
    }
    if (_cloudTaskHandle) {
        vTaskDelete(_cloudTaskHandle);
        _cloudTaskHandle = nullptr;
    }
    if (_sharedStateMutex) {
        vSemaphoreDelete(_sharedStateMutex);
        _sharedStateMutex = nullptr;
    }
}

// ═══════════════════════════════════════════════════════
//  begin()
// ═══════════════════════════════════════════════════════

bool RealtimeSynchronizer::begin(WeatherController& controller) {
    if (_started) return true;

    _controller = &controller;

    _sharedStateMutex = xSemaphoreCreateMutex();
    if (!_sharedStateMutex) {
        Serial.println("[RTOS] ✗ Echec création mutex");
        return false;
    }

    // ── Logic — Core 1, priorité 4 ───────────────────
    const BaseType_t logicOk = xTaskCreatePinnedToCore(
        _logicTaskEntry,
        "ws_logic",
        kLogicStack,
        this,
        4,
        &_logicTaskHandle,
        Config::RTOS::SENSOR_CORE       // Core 1
    );

    // ── Display — Core 1, priorité 3 ─────────────────
    const BaseType_t displayOk = xTaskCreatePinnedToCore(
        _displayTaskEntry,
        "ws_display",
        Config::RTOS::DISPLAY_STACK,
        this,
        3,
        &_displayTaskHandle,
        Config::RTOS::DISPLAY_CORE      // Core 1
    );

    // ── Cloud — Core 0, priorité 1 ───────────────────
    const BaseType_t cloudOk = xTaskCreatePinnedToCore(
        _cloudTaskEntry,
        "ws_cloud",
        Config::RTOS::CLOUD_STACK,
        this,
        Config::RTOS::CLOUD_PRIORITY,
        &_cloudTaskHandle,
        Config::RTOS::CLOUD_CORE        // Core 0
    );

    if (logicOk != pdPASS || displayOk != pdPASS || cloudOk != pdPASS) {
        Serial.printf(
            "[RTOS] ✗ Echec création tâches "
            "(logic=%d display=%d cloud=%d)\n",
            logicOk, displayOk, cloudOk);

        if (_logicTaskHandle)   { vTaskDelete(_logicTaskHandle);   _logicTaskHandle   = nullptr; }
        if (_displayTaskHandle) { vTaskDelete(_displayTaskHandle); _displayTaskHandle = nullptr; }
        if (_cloudTaskHandle)   { vTaskDelete(_cloudTaskHandle);   _cloudTaskHandle   = nullptr; }
        vSemaphoreDelete(_sharedStateMutex);
        _sharedStateMutex = nullptr;
        return false;
    }

    _started = true;
    Serial.println("[RTOS] ✓ Tâches temps réel démarrées");
    return true;
}

void RealtimeSynchronizer::idle() const {
    vTaskDelay(pdMS_TO_TICKS(1000));
}

// ═══════════════════════════════════════════════════════
//  Points d'entrée statiques
// ═══════════════════════════════════════════════════════

void RealtimeSynchronizer::_logicTaskEntry(void* ctx) {
    static_cast<RealtimeSynchronizer*>(ctx)->_logicTask();
}
void RealtimeSynchronizer::_displayTaskEntry(void* ctx) {
    static_cast<RealtimeSynchronizer*>(ctx)->_displayTask();
}
void RealtimeSynchronizer::_cloudTaskEntry(void* ctx) {
    static_cast<RealtimeSynchronizer*>(ctx)->_cloudTask();
}

// ═══════════════════════════════════════════════════════
//  _logicTask()
//  Cadence : 1000 ms — Core 1 — priorité 4
//
//  ✅ Responsable du démarrage WebServer
//  Le flag _webServerStartRequested est posé par
//  _cloudTask (Core 0) et traité ici (Core 1)
//  pour que AsyncTCP crée sa tâche sur Core 1.
// ═══════════════════════════════════════════════════════

void RealtimeSynchronizer::_logicTask() {
    TickType_t lastWakeTime   = xTaskGetTickCount();
    uint32_t   iterationCount = 0;

    for (;;) {
        ++iterationCount;

        if (iterationCount % 30 == 0) {
            Serial.printf("[RTOS] Logic alive — iter=%u heap=%u\n",
                          iterationCount,
                          static_cast<unsigned>(ESP.getFreeHeap()));
        }

        if (_controller) {
            // ── SD Logging HORS mutex ─────────────────
            _controller->processLogging();

            // ── Sensors + Compute SOUS mutex ──────────
            if (_lockSharedState(pdMS_TO_TICKS(200))) {
                _controller->updateSensors();
                _controller->updateCompute();
                _unlockSharedState();
            } else {
                Serial.printf(
                    "[RTOS] ⚠ Logic mutex timeout (iter=%u)\n",
                    iterationCount);
            }

            // ── WebServer démarrage depuis Core 1 ─────
            // Flag posé par _cloudTask (Core 0) via
            // _updateWebServerState()
            // Traité ici pour que AsyncTCP + LVGL
            // s'exécutent sur Core 1
            if (_controller->isWebServerStartRequested()) {
                _controller->handleWebServerStart();
            }
        }

        vTaskDelayUntil(&lastWakeTime,
            pdMS_TO_TICKS(Config::RTOS::LOGIC_TASK_PERIOD_MS));
    }
}

// ═══════════════════════════════════════════════════════
//  _displayTask()
//  Cadence : 20 ms — Core 1 — priorité 3
// ═══════════════════════════════════════════════════════

void RealtimeSynchronizer::_displayTask() {
    TickType_t lastWakeTime = xTaskGetTickCount();

    for (;;) {
        if (_controller) {
            // ── Boutons SOUS mutex ────────────────────
            if (_lockSharedState(pdMS_TO_TICKS(20))) {
                _controller->updateButtons();
                _unlockSharedState();
            }

            // ── Rendu HORS mutex ──────────────────────
            _controller->updateView();
        }

        vTaskDelayUntil(&lastWakeTime,
            pdMS_TO_TICKS(Config::RTOS::DISPLAY_TASK_PERIOD_MS));
    }
}

// ═══════════════════════════════════════════════════════
//  _cloudTask()
//  Cadence : 250 ms — Core 0 — priorité 1
//
//  ✅ Pose le flag _webServerStartRequested
//  mais NE démarre PAS le WebServer directement
//  (AsyncTCP doit être créé sur Core 1)
// ═══════════════════════════════════════════════════════

void RealtimeSynchronizer::_cloudTask() {
    TickType_t lastWakeTime   = xTaskGetTickCount();
    uint32_t   cloudSendCount = 0;

    for (;;) {
        if (!_controller) {
            vTaskDelayUntil(&lastWakeTime,
                pdMS_TO_TICKS(Config::RTOS::CLOUD_TASK_PERIOD_MS));
            continue;
        }

        // ── Étape 1 : loop réseau HORS mutex ──────────
        // Gère WiFi + MQTT + machine à états WebServer
        // _updateWebServerState() pose le flag si besoin
        _controller->updateCloud();

        // ── Étape 2 : snapshot SOUS mutex ─────────────
        WeatherController::CloudSnapshot snap;
        snap.valid = false;

        if (_lockSharedState(
                pdMS_TO_TICKS(Config::RTOS::CLOUD_SNAPSHOT_TIMEOUT_MS))) {
            snap = _controller->getCloudSnapshot();
            _unlockSharedState();
        } else {
            vTaskDelayUntil(&lastWakeTime,
                pdMS_TO_TICKS(Config::RTOS::CLOUD_TASK_PERIOD_MS));
            continue;
        }

        // ── Étape 3 : publication HORS mutex ──────────
        if (snap.valid) {
            _controller->publishCloudSnapshot(snap);
            ++cloudSendCount;
        }

        vTaskDelayUntil(&lastWakeTime,
            pdMS_TO_TICKS(Config::RTOS::CLOUD_TASK_PERIOD_MS));
    }
}

// ═══════════════════════════════════════════════════════
//  Helpers mutex
// ═══════════════════════════════════════════════════════

bool RealtimeSynchronizer::_lockSharedState(
    TickType_t timeoutTicks) const
{
    return _sharedStateMutex &&
           xSemaphoreTake(_sharedStateMutex, timeoutTicks) == pdTRUE;
}

void RealtimeSynchronizer::_unlockSharedState() const {
    if (_sharedStateMutex) {
        xSemaphoreGive(_sharedStateMutex);
    }
}