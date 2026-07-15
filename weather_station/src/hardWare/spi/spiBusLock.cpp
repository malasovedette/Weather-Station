#include "../src/hardWare/spi/spiBusLock.hpp"
#include "../include/config.h"

SemaphoreHandle_t SPIBusLock::_mutex = nullptr;

SPIBusLock::Guard::Guard(TickType_t timeoutTicks)
    : _locked(SPIBusLock::take(timeoutTicks)) {
    if (_locked) {
        // ⚠️ Désélectionner SD uniquement (TFT géré par TFT_eSPI)
        digitalWrite(Config::Pins::SD_CS, HIGH);
        delayMicroseconds(5);
    }
}

SPIBusLock::Guard::~Guard() {
    if (_locked) {
        // ⚠️ Désélectionner SD uniquement
        digitalWrite(Config::Pins::SD_CS, HIGH);
        delayMicroseconds(5);
        SPIBusLock::give();
    }
}

bool SPIBusLock::begin() {
    if (_mutex) {
        return true;
    }

    _mutex = xSemaphoreCreateRecursiveMutex();
    
    if (_mutex) {
        // ⚠️ Configurer UNIQUEMENT SD_CS
        pinMode(Config::Pins::SD_CS, OUTPUT);
        digitalWrite(Config::Pins::SD_CS, HIGH);
    }
    
    return _mutex != nullptr;
}

bool SPIBusLock::take(TickType_t timeoutTicks) {
    if (!begin()) {
        return false;
    }

    return xSemaphoreTakeRecursive(_mutex, timeoutTicks) == pdTRUE;
}

void SPIBusLock::give() {
    if (_mutex) {
        xSemaphoreGiveRecursive(_mutex);
    }
}

void SPIBusLock::selectTFT() {
    digitalWrite(Config::Pins::SD_CS, HIGH);   // Désélectionner SD
    delayMicroseconds(10);
    // ⚠️ NE PAS manipuler UI_CS - TFT_eSPI le fait automatiquement
}

void SPIBusLock::selectSD() {
    // ⚠️ TFT_eSPI gère UI_CS, on doit le forcer à HIGH manuellement
    digitalWrite(Config::Pins::UI_CS, HIGH);   
    delayMicroseconds(10);
    digitalWrite(Config::Pins::SD_CS, LOW);    
}

void SPIBusLock::deselectAll() {
    digitalWrite(Config::Pins::UI_CS, HIGH);
    digitalWrite(Config::Pins::SD_CS, HIGH);
    delayMicroseconds(5);
}