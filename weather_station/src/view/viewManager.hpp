#ifndef __VIEW_MANAGER_HPP__
#define __VIEW_MANAGER_HPP__

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <lvgl.h>

#include "config.h"
#include "../src/algorithm/data_type.h"
#include "../src/algorithm/prevision/forecast.hpp"
#include "../src/hardWare/spi/spiBusLock.hpp"

#include "../src/network/networkManager.hpp"


class ViewManager {
public:

    enum class Command : uint8_t {
        NONE = 0,
        ACKNOWLEDGE_ALERT,
        CLEAR_ALERTS,
        ENTER_BRIGHTNESS_EDIT,
        TOGGLE_WIFI,
        SYNC_RTC,
        ERASE_DATA
    };

    enum class ScreenId : uint8_t {
        LOADING = 0,
        HOME,
        ALERTS,
        CONFIGURATION,
        PARAMETERS,
        CHARTS,
        PREVISION
    };

    ViewManager();

    bool begin();
    void update();

    bool isLoadingScreenActive() const;
    ScreenId getCurrentScreen() const;

    void renderLoading(uint8_t progress, const char* message);
    void renderHome(const WeatherData_t& weather,
                    const Forecast_t& forecast,
                    const Alert_t& alert,
                    const SystemStatus_t& status,
                    uint8_t brightness);
    void renderCharts(const ChartData_t& chartData);
    void setBrightnessEditing(bool editing);
    void updateBrightnessBar(uint8_t brightness);

    void nextSelection();
    void previousSelection();
    Command activateSelection();
    void goBack();

    void showLoadingScreen();
    void showHomeScreen();
    void showAlertsScreen();
    void showConfigurationScreen();
    void showParametersScreen();
    void showChartsScreen();
    void setNetworkManager(NetworkManager* nm);

    void _showToast(const char* message, uint32_t duration_ms = 10000);
    void _refreshSelectionVisuals();
    void renderNotifications(const NotificationBuffer_t& notifications);
void scrollNotificationsUp();
void scrollNotificationsDown();

    void showWeatherPrevisionScreen();
   void renderWeatherPrevision(const Forecast_t& forecast, const ForecastEngine& engine);

   
private:

    static constexpr uint32_t kDrawBufferPixels =
        Config::UI::SCREEN_WIDTH * Config::UI::BUFFER_ROWS;

    enum class HomeSelection : uint8_t {
        CONFIGURATION = 0,
        ALERTS,
        PREVISION,
        DATA_PANEL
    };

    enum class AlertsSelection : uint8_t {
       
        BUTTON_CLEAR,
        BUTTON_OK
    };

    enum class ConfigurationSelection : uint8_t {
        WIFI_LABEL = 0,
        WIFI_SWITCH=1,
        WIFI_SYNC_LABEL=2,
        SETTINGS_ICON=3
    };

    enum class ParametersSelection : uint8_t {
        LUMINOSITY_LABEL = 0,
        ERASE_DATA_BUTTON = 1
    };

    // ════════════════════════════════════════════════
    // Membres de la classe
    // ════════════════════════════════════════════════
    TFT_eSPI _tft;
     class NetworkManager* _networkManager;
    lv_disp_draw_buf_t _drawBuffer;
    lv_color_t _drawBufferMemory[kDrawBufferPixels];
    lv_disp_drv_t _displayDriver;
    lv_obj_t* _navigationFrame;
    lv_obj_t* _confirmDialog;
    
    // Graphique
    lv_chart_series_t* _chartSeriesTemp;
    lv_chart_series_t* _chartSeriesHumidity;
    lv_chart_series_t* _chartSeriesPressure;
    lv_chart_series_t* _chartSeriesLight;
    lv_chart_cursor_t* _chartCursor; 
    uint8_t _chartCursorIndex;
    ChartData_t _lastChartData;  
    uint32_t _lastChartUpdateMs;
    uint32_t _chartUpdateIntervalMs;
    
    // États
    bool _initialized;
    bool _inConfigurationSubMenu;
    bool _inParametersSubMenu;
    bool _loadingAnimationRunning;
    bool _notificationAnimationRunning;
    bool _brightnessEditing;
    bool _useNavigationFrame;
    bool _brightnessBarFocused;
    bool _showingConfirmDialog;
     // Variables notifications
    NotificationBuffer_t _notificationBuffer;
    uint8_t _visibleNotificationStart;
    static constexpr uint8_t MAX_VISIBLE_CARDS = 2;
    
    // Sélections
    ScreenId _currentScreen;
    HomeSelection _homeSelection;
    AlertsSelection _alertsSelection;
    ConfigurationSelection _configurationSelection;
    ParametersSelection _parametersSelection;
    
    // Données conservées
    Forecast_t _lastForecast;
    Alert_t _lastAlert;
    // ──────────────────────────────────────────────────────────────
    WeatherData_t  _lastWeather;     // ← AJOUTE
    AdvancedData_t _lastAdvanced;    // ← AJOUTE
    // ════════════════════════════════════════════════
    // Méthodes privées
    // ════════════════════════════════════════════════
    static void _flushDisplay(lv_disp_drv_t* disp,
                              const lv_area_t* area,
                              lv_color_t* color_p);
    static void _setLoadingFrame(void* obj, int32_t value);
    static void _setImageAngle(void* obj, int32_t value);

    const lv_img_dsc_t* _mapForecastIcon(WeatherIcon_t icon) const;
    const char* _weekdayLabel(uint16_t year, uint8_t month, uint8_t day) const;
    const char* _monthLabel(uint8_t month) const;
    
    lv_obj_t* _getCurrentScreenObject() const;
    lv_obj_t* _getFocusedNavigationObject() const;
    lv_obj_t* _toastMessage;    
     lv_obj_t* _createNotificationCard(lv_obj_t* parent, 
                                      const NotificationItem_t& notif);
 
    const lv_img_dsc_t* _mapNotificationIcon(AlertType_t type, 
                                              WeatherIcon_t icon) const;
    
    void _hideToast();
    
    void _showScreen(ScreenId screen);
    void _applyScreenLayout(ScreenId screen);
    void _configureStaticLayout();
    
    void _applyHomeSelectionVisual();
    void _applyAlertsSelectionVisual();
    void _applyConfigurationSelectionVisual();
    void _applyParametersSelectionVisual();
    void _applyChartsSelectionVisual();
   
    
    void _ensureNavigationFrame(lv_obj_t* parent);
    void _updateNavigationFrame();
    void _setSelectionStyle(lv_obj_t* object, bool selected);
    void _setSelectionStyleBlack(lv_obj_t* object, bool selected);
    
    void _startLoadingAnimation();
    void _stopLoadingAnimation();
    void _startNotificationAnimation();
    void _stopNotificationAnimation();
    
    void _updateChartData(const ChartData_t& chartData);
    void _moveCursorLeft();
    void _moveCursorRight();
    void _updateCursorLabel(const ChartData_t& chartData);
    
    void _showConfirmDialog(const char* message);
    void _hideConfirmDialog();
       void _updateNotificationCards();
    void _updateAlertCard(lv_obj_t* cardPanel, 
                          lv_obj_t* imageCard, 
                          lv_obj_t* labelCard, 
                          lv_obj_t* timeLabel,
                          const Alert_t& alert,
                          const Forecast_t& forecast);
    void _updatePrevisionData(const Forecast_t& forecast, const ForecastEngine& engine);
};
 
#endif
