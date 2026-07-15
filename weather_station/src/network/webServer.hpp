#ifndef __WEB_SERVER_HPP__
#define __WEB_SERVER_HPP__

#include <Arduino.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>

#include "../src/model/model.hpp"

class WeatherController;

class WebServerManager {
public:
    explicit WebServerManager(uint16_t port = 80);
    ~WebServerManager();

    bool begin(WeatherController& controller);
    bool start();
    bool stop();
    bool isRunning() const { return _running; }

private:
    AsyncWebServer* _server;
    uint16_t _port;
    bool _running;
    WeatherController* _controller;

    void _setupRoutes();
   
    bool _handleSettingsBody(AsyncWebServerRequest* request, const String& body);
    bool _handleCommandBody(AsyncWebServerRequest* request, const String& body);
};

#endif
