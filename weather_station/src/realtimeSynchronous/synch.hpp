#ifndef __REALTIME_SYNCH_HPP__
#define __REALTIME_SYNCH_HPP__

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "config.h"
#include "../src/controller/controller.hpp"

class RealtimeSynchronizer {
public:
    RealtimeSynchronizer();
    ~RealtimeSynchronizer();

    bool begin(WeatherController& controller);
    void idle() const;

private:
    static constexpr uint16_t kLogicStack =
        Config::RTOS::SENSOR_STACK;

    WeatherController* _controller;
    SemaphoreHandle_t  _sharedStateMutex;
    TaskHandle_t       _logicTaskHandle;
    TaskHandle_t       _displayTaskHandle;
    TaskHandle_t       _cloudTaskHandle;
    bool               _started;

    static void _logicTaskEntry(void* context);
    static void _displayTaskEntry(void* context);
    static void _cloudTaskEntry(void* context);

    void _logicTask();
    void _displayTask();
    void _cloudTask();

    bool _lockSharedState(TickType_t timeoutTicks) const;
    void _unlockSharedState() const;
};

#endif // __REALTIME_SYNCH_HPP__