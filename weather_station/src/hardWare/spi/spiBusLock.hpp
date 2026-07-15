#ifndef __SPI_BUS_LOCK_HPP__
#define __SPI_BUS_LOCK_HPP__

#include <Arduino.h>

class SPIBusLock {
public:
    class Guard {
    public:
        explicit Guard(TickType_t timeoutTicks = pdMS_TO_TICKS(100));
        ~Guard();

        bool locked() const { return _locked; }
        
        // Désactiver la copie
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;

    private:
        bool _locked;
    };

    static bool begin();
    static bool take(TickType_t timeoutTicks = pdMS_TO_TICKS(100));
    static void give();

    // Sélection manuelle des périphériques
    static void selectTFT();
    static void selectSD();
    static void deselectAll();

private:
    static SemaphoreHandle_t _mutex;
};

#endif