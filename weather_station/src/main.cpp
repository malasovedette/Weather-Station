#include <Arduino.h>
#include "../src/controller/controller.hpp"
#include "../src/network/networkManager.hpp"
#include "../src/network/webServer.hpp"
#include "../src/realtimeSynchronous/synch.hpp"
#include "../src/storage/storageManager.hpp"

NetworkManager networkManager;
WebServerManager webServer;
StorageManager storageManager;
WeatherController controller(networkManager, webServer, storageManager);
RealtimeSynchronizer realtimeSynchronizer;

void setup() {
    Serial.begin(115200);
    Serial.println("Starting Weather Station MVC...");
    
    if (!controller.begin()) {
        Serial.println("Weather Station init failed");
        return;
    }

    if (!realtimeSynchronizer.begin(controller)) {
        Serial.println("RTOS synchronizer init failed");
    }
    
    // Surveillance mémoire RTOS
    xTaskCreate([](void*) {
        for (;;) {
            Serial.printf("[RTOS] Free heap: %d bytes, Min free heap: %d bytes\n", 
                         ESP.getFreeHeap(), ESP.getMinFreeHeap());
            vTaskDelay(pdMS_TO_TICKS(10000));  // Toutes les 10s
        }
    }, "watchdog", 2048, nullptr, 0, nullptr);
}

void loop() {
  realtimeSynchronizer.idle();
}
