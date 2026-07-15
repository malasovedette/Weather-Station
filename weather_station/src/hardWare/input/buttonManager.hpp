#ifndef __BUTTON_MANAGER_HPP__
#define __BUTTON_MANAGER_HPP__

#include <Arduino.h>
#include "config.h"
#include "../src/debug/errorManager/errorManager.hpp"
// ═══════════════════════════════════════════════════════
//  ÉNUMÉRATIONS
// ═══════════════════════════════════════════════════════

typedef enum {
    BTN_NONE = 0,
    BTN_UP,
    BTN_DOWN,
    BTN_OK,
    BTN_CANCEL,
    BTN_COUNT
  
} button_id_t;

typedef enum {
    BTN_STATE_RELEASED = 0,
    BTN_STATE_PRESSED,
    BTN_STATE_HELD
} button_state_t;

typedef enum {
    BTN_EVENT_NONE = 0,
    BTN_EVENT_CLICK,        // Appui court
    BTN_EVENT_LONG_PRESS,   // Appui long (> 1s)
    BTN_EVENT_DOUBLE_CLICK, // Double-clic rapide
    BTN_EVENT_RELEASE       // Relâchement
} button_event_t;

// ═══════════════════════════════════════════════════════
//  CALLBACK TYPE
// ═══════════════════════════════════════════════════════

typedef void (*ButtonCallback)(button_id_t id, button_event_t event);

// ═══════════════════════════════════════════════════════
//  CLASSE BUTTONMANAGER
// ═══════════════════════════════════════════════════════

class ButtonManager {
public:
    ButtonManager();
    ~ButtonManager();

    bool begin();
    void update(); 

    // ─── Enregistrement des Callbacks ───
    void setCallback(ButtonCallback callback);

    // ─── État des Boutons ───
    bool isPressed(button_id_t id) const;
    bool isReleased(button_id_t id) const;
    button_state_t getState(button_id_t id) const;

    // ─── Configuration ───
    void setDebounceTime(uint16_t ms);
    void setLongPressTime(uint16_t ms);
    void setDoubleClickTime(uint16_t ms);

    // ─── Statistiques ───
    uint32_t getClickCount(button_id_t id) const;
    uint32_t getTotalEvents() const { return _totalEvents; }

private:
    // ─── Structure d'un Bouton ───
    struct Button {
        uint8_t pin;
        button_state_t state;
        bool armed;
        bool lastReading;
        unsigned long lastDebounceTime;
        unsigned long pressStartTime;
        unsigned long lastClickTime;
        uint8_t clickCount;
        uint32_t totalClicks;
    };

    Button _buttons[BTN_COUNT];
    ButtonCallback _callback;

    // ─── Configuration ───
    uint16_t _debounceTime;
    uint16_t _longPressTime;
    uint16_t _doubleClickTime;

    // ─── Statistiques ───
    uint32_t _totalEvents;

    // ─── Méthodes Privées ───
    void _initButton(button_id_t id, uint8_t pin);
    void _updateButton(button_id_t id);
    bool _readPin(button_id_t id);
    void _emitEvent(button_id_t id, button_event_t event);
};

#endif // __BUTTON_MANAGER_HPP__
