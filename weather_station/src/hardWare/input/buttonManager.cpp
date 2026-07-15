#include "../src/hardWare/input/buttonManager.hpp"


// ═══════════════════════════════════════════════════════
//  CONSTRUCTEUR / DESTRUCTEUR
// ═══════════════════════════════════════════════════════

ButtonManager::ButtonManager()
    : _callback(nullptr),
      _debounceTime(50),           // 50ms anti-rebond
      _longPressTime(1000),        // 1s pour appui long
      _doubleClickTime(300),       // 300ms pour double-clic
      _totalEvents(0) {
    
    memset(_buttons, 0, sizeof(_buttons));
}

ButtonManager::~ButtonManager() {
    // Rien à libérer
}

// ═══════════════════════════════════════════════════════
//  INITIALISATION
// ═══════════════════════════════════════════════════════

bool ButtonManager::begin() {
    LOG_INFO_CODE(ErrorCode::NONE, "ButtonManager", "Initialisation...");

    if (Config::Pins::BTN_OK >= 34 || Config::Pins::BTN_CANCELED >= 34) {
        LOG_WARNING_CODE(ErrorCode::NONE, "ButtonManager",
                         "GPIO 34/35 sans pull-up interne: pull-up externe requis");
    }

    _initButton(BTN_UP,     Config::Pins::BTN_UP);
    _initButton(BTN_DOWN,   Config::Pins::BTN_DOWN);
    _initButton(BTN_OK,     Config::Pins::BTN_OK);
    _initButton(BTN_CANCEL, Config::Pins::BTN_CANCELED);

    LOG_INFO_CODE(ErrorCode::NONE, "ButtonManager", "✓ %d boutons initialisés", BTN_COUNT - 1);
    return true;
}

void ButtonManager::_initButton(button_id_t id, uint8_t pin) {
    if (id >= BTN_COUNT) return;

    _buttons[id].pin = pin;
    _buttons[id].state = BTN_STATE_RELEASED;
    _buttons[id].armed = false;
    _buttons[id].lastReading = false;
    _buttons[id].lastDebounceTime = 0;
    _buttons[id].pressStartTime = 0;
    _buttons[id].lastClickTime = 0;
    _buttons[id].clickCount = 0;
    _buttons[id].totalClicks = 0;

    // Les GPIO 34-39 sur ESP32 n'ont pas de pull-up interne.
    pinMode(pin, pin >= 34 ? INPUT : INPUT_PULLUP);
}

// ═══════════════════════════════════════════════════════
//  LECTURE D'UN BOUTON
// ═══════════════════════════════════════════════════════

bool ButtonManager::_readPin(button_id_t id) {
    if (id >= BTN_COUNT) return false;

    // ✅ Boutons actifs à LOW (pull-up)
    return (digitalRead(_buttons[id].pin) == LOW);
}

// ═══════════════════════════════════════════════════════
//  MISE À JOUR (À APPELER RÉGULIÈREMENT)
// ═══════════════════════════════════════════════════════

void ButtonManager::update() {
    for (int i = 1; i < BTN_COUNT; i++) {  // Ignorer BTN_NONE (index 0)
        _updateButton((button_id_t)i);
    }
}

void ButtonManager::_updateButton(button_id_t id) {
    Button &btn = _buttons[id];
    unsigned long now = millis();

    bool currentReading = _readPin(id);

    // Ignore les faux appuis au démarrage tant qu'on n'a pas observé un relâchement stable.
    if (!btn.armed) {
        btn.lastReading = currentReading;
        if (!currentReading) {
            btn.armed = true;
        }
        return;
    }

    // ─── Anti-rebond ───
    if (currentReading != btn.lastReading) {
        btn.lastDebounceTime = now;
    }

    if ((now - btn.lastDebounceTime) > _debounceTime) {
        // ─── État stable ───

        // ──────────────────────────────────────────────────
        // TRANSITION : RELEASED → PRESSED
        // ──────────────────────────────────────────────────
        if (btn.state == BTN_STATE_RELEASED && currentReading) {
            btn.state = BTN_STATE_PRESSED;
            btn.pressStartTime = now;
            btn.clickCount++;

        }

        // ──────────────────────────────────────────────────
        // TRANSITION : PRESSED → HELD
        // ──────────────────────────────────────────────────
        else if (btn.state == BTN_STATE_PRESSED && currentReading) {
            unsigned long pressDuration = now - btn.pressStartTime;

            if (pressDuration >= _longPressTime) {
                btn.state = BTN_STATE_HELD;
                _emitEvent(id, BTN_EVENT_LONG_PRESS);
            }
        }

        // ──────────────────────────────────────────────────
        // TRANSITION : PRESSED/HELD → RELEASED
        // ──────────────────────────────────────────────────
        else if ((btn.state == BTN_STATE_PRESSED || btn.state == BTN_STATE_HELD) 
                 && !currentReading) {
            
            unsigned long pressDuration = now - btn.pressStartTime;

            // ─── Appui Court (Click) ───
            if (btn.state == BTN_STATE_PRESSED && pressDuration < _longPressTime) {
                
                // ─── Vérifier Double-Clic ───
                if (btn.clickCount == 2 && 
                    (now - btn.lastClickTime) < _doubleClickTime) {
                    
                    _emitEvent(id, BTN_EVENT_DOUBLE_CLICK);
                    btn.clickCount = 0;  // Reset compteur
                    
                } else {
                    // ─── Simple Click ───
                    _emitEvent(id, BTN_EVENT_CLICK);
                    btn.lastClickTime = now;
                }
            }

            // ─── Release (toujours émis) ───
            _emitEvent(id, BTN_EVENT_RELEASE);

            btn.state = BTN_STATE_RELEASED;
            btn.totalClicks++;
        }

        // ──────────────────────────────────────────────────
        // TIMEOUT DOUBLE-CLIC
        // ──────────────────────────────────────────────────
        if (btn.clickCount == 1 && 
            (now - btn.lastClickTime) > _doubleClickTime) {
            btn.clickCount = 0;  // Reset si délai dépassé
        }
    }

    btn.lastReading = currentReading;
}

// ═══════════════════════════════════════════════════════
//  ÉMISSION D'ÉVÉNEMENT
// ═══════════════════════════════════════════════════════

void ButtonManager::_emitEvent(button_id_t id, button_event_t event) {
    _totalEvents++;

    if (_callback) {
        _callback(id, event);
    }
}

// ═══════════════════════════════════════════════════════
//  CONFIGURATION
// ═══════════════════════════════════════════════════════

void ButtonManager::setCallback(ButtonCallback callback) {
    _callback = callback;
}

void ButtonManager::setDebounceTime(uint16_t ms) {
    _debounceTime = ms;
}

void ButtonManager::setLongPressTime(uint16_t ms) {
    _longPressTime = ms;
}

void ButtonManager::setDoubleClickTime(uint16_t ms) {
    _doubleClickTime = ms;
}

// ═══════════════════════════════════════════════════════
//  ACCESSEURS
// ═══════════════════════════════════════════════════════

bool ButtonManager::isPressed(button_id_t id) const {
    if (id >= BTN_COUNT) return false;
    return (_buttons[id].state == BTN_STATE_PRESSED || 
            _buttons[id].state == BTN_STATE_HELD);
}

bool ButtonManager::isReleased(button_id_t id) const {
    if (id >= BTN_COUNT) return false;
    return (_buttons[id].state == BTN_STATE_RELEASED);
}

button_state_t ButtonManager::getState(button_id_t id) const {
    if (id >= BTN_COUNT) return BTN_STATE_RELEASED;
    return _buttons[id].state;
}

uint32_t ButtonManager::getClickCount(button_id_t id) const {
    if (id >= BTN_COUNT) return 0;
    return _buttons[id].totalClicks;
}
