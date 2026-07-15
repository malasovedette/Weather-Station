#include "../src/view/viewManager.hpp"
#include "../src/network/networkManager.hpp"

extern "C" {
#include "../src/ui/ui.h"
}

ViewManager::ViewManager()
    : _tft(),
      _networkManager(nullptr),
      _chartSeriesTemp(nullptr),
      _chartSeriesHumidity(nullptr),
      _chartSeriesPressure(nullptr),
      _chartSeriesLight(nullptr),
      _chartCursor(nullptr),
      _chartCursorIndex(0),
      _lastChartUpdateMs(0),
      _chartUpdateIntervalMs(250),
      _navigationFrame(nullptr),
      _confirmDialog(nullptr),
      _toastMessage(nullptr),
      _visibleNotificationStart(0),
      _initialized(false),
      _inConfigurationSubMenu(false),
      _inParametersSubMenu(false),
      _loadingAnimationRunning(false),
      _notificationAnimationRunning(false),
      _brightnessEditing(false),
      _useNavigationFrame(false),
      _brightnessBarFocused(false),
      _showingConfirmDialog(false),
      _currentScreen(ScreenId::LOADING),
      _homeSelection(HomeSelection::CONFIGURATION),
      _alertsSelection(AlertsSelection::BUTTON_OK),
      _configurationSelection(ConfigurationSelection::WIFI_LABEL),
      _parametersSelection(ParametersSelection::LUMINOSITY_LABEL),
      _lastForecast{},
      _lastAlert{},
      _lastWeather{},
      _lastAdvanced{} {
    memset(&_drawBuffer, 0, sizeof(_drawBuffer));
    memset(&_displayDriver, 0, sizeof(_displayDriver));
    memset(&_notificationBuffer, 0, sizeof(_notificationBuffer));
}

bool ViewManager::begin() {
    if (_initialized) {
        return true;
    }

    lv_init();

    SPIBusLock::Guard lock(pdMS_TO_TICKS(50));
    if (!lock.locked()) {
        return false;
    }

    _tft.init();
    _tft.setRotation(1);
    _tft.fillScreen(TFT_BLACK);

    lv_disp_draw_buf_init(
        &_drawBuffer,
        _drawBufferMemory,
        nullptr,
        kDrawBufferPixels
    );

    lv_disp_drv_init(&_displayDriver);
    _displayDriver.hor_res = Config::UI::SCREEN_WIDTH;
    _displayDriver.ver_res = Config::UI::SCREEN_HEIGHT;
    _displayDriver.flush_cb = _flushDisplay;
    _displayDriver.draw_buf = &_drawBuffer;
    _displayDriver.user_data = this;
    lv_disp_drv_register(&_displayDriver);

    ui_init();
  
    _initialized = true;
    renderLoading(0, "Initialisation interface...");
    return true;
}

void ViewManager::update() {
    if (!_initialized) {
        return;
    }

    lv_timer_handler();
}

void ViewManager::renderLoading(uint8_t progress, const char* message) {
    if (!_initialized) {
        return;
    }

    showLoadingScreen();
    if (ui_Bar1) {
        lv_bar_set_value(ui_Bar1, progress, LV_ANIM_OFF);
    }
    if (ui_labelLoading && message) {
        lv_label_set_text(ui_labelLoading, message);
    }
    
    if (!_loadingAnimationRunning) {
        _startLoadingAnimation();
    }
}

void ViewManager::renderHome(const WeatherData_t& weather,
                             const Forecast_t& forecast,
                             const Alert_t& alert,
                             const SystemStatus_t& status,
                             uint8_t brightness) {
    if (!_initialized) {
        return;
    }

    // Garder une copie locale des dernières données pour écrans d'alertes
    _lastForecast = forecast;
    _lastAlert = alert;

    char buffer[48];

    if (ui_labelTime) {
        snprintf(buffer, sizeof(buffer), "%02u:%02u", weather.hour, weather.minute);
        lv_label_set_text(ui_labelTime, buffer);
    }

    if (ui_labeldate) {
        snprintf(buffer, sizeof(buffer), "%02u/%02u/%02u",
                 weather.day,
                 weather.month,
                 static_cast<uint8_t>(weather.year % 100));
        lv_label_set_text(ui_labeldate, buffer);
    }

    if (ui_labelTemp) {
        snprintf(buffer, sizeof(buffer), ": %.1f C", weather.temperature);
        lv_label_set_text(ui_labelTemp, buffer);
    }

    if (ui_Labelhumidity) {
        snprintf(buffer, sizeof(buffer), ": %.0f %%", weather.humidity);
        lv_label_set_text(ui_Labelhumidity, buffer);
    }

    if (ui_labelPressure) {
        snprintf(buffer, sizeof(buffer), ": %.0f hPa", weather.pressure);
        lv_label_set_text(ui_labelPressure, buffer);
    }

    if (ui_ligthLabel) {
        snprintf(buffer, sizeof(buffer), "%.0f lux", weather.light_lux);
        lv_label_set_text(ui_ligthLabel, buffer);
    }

    if (ui_LabelDay) {
        lv_label_set_text(ui_LabelDay,
                          weather.timestamp ? _weekdayLabel(weather.year, weather.month, weather.day) : "--");
    }

    if (ui_previsionImage) {
        lv_img_set_src(ui_previsionImage, _mapForecastIcon(forecast.icon));
    }

    if (ui_Imgnotification) {
        lv_obj_set_style_img_recolor_opa(ui_Imgnotification, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    if (ui_imgWiFi) {
        lv_obj_set_style_img_recolor_opa(
            ui_imgWiFi,
            status.wifi_connected ? LV_OPA_TRANSP : LV_OPA_70,
            LV_PART_MAIN | LV_STATE_DEFAULT
        );
        lv_obj_set_style_img_recolor(
            ui_imgWiFi,
            status.wifi_connected ? lv_color_black() : lv_palette_main(LV_PALETTE_RED),
            LV_PART_MAIN | LV_STATE_DEFAULT
        );
    }
    
    if (alert.active) {
        _startNotificationAnimation();
    } else {
        _stopNotificationAnimation();
    }

    (void)brightness;
}

bool ViewManager::isLoadingScreenActive() const {
    return _currentScreen == ScreenId::LOADING;
}

ViewManager::ScreenId ViewManager::getCurrentScreen() const {
    return _currentScreen;
}

void ViewManager::nextSelection() {
    if (!_initialized || _currentScreen == ScreenId::LOADING) {
        return;
    }

    switch (_currentScreen) {
        case ScreenId::HOME:
            _homeSelection = static_cast<HomeSelection>((static_cast<uint8_t>(_homeSelection) + 1) % 4);
            break;
        case ScreenId::ALERTS:
    _alertsSelection = (_alertsSelection == AlertsSelection::BUTTON_CLEAR) 
        ? AlertsSelection::BUTTON_OK 
        : AlertsSelection::BUTTON_CLEAR;
    break;
        case ScreenId::CONFIGURATION:
            _configurationSelection = static_cast<ConfigurationSelection>((static_cast<uint8_t>(_configurationSelection) + 1) % 4);
            break;
              case ScreenId::CHARTS:
            _moveCursorRight();  
            break;
        case ScreenId::PARAMETERS:
            if (_brightnessBarFocused) {
                return; // Navigation bloquée si focus sur barre
            }
            // Boucle uniquement entre Label et Bouton Erase
            _parametersSelection = (_parametersSelection == ParametersSelection::LUMINOSITY_LABEL) 
                ? ParametersSelection::ERASE_DATA_BUTTON 
                : ParametersSelection::LUMINOSITY_LABEL;
            break;
        default:
            break;
    }
    _refreshSelectionVisuals();
}

void ViewManager::previousSelection() {
    if (!_initialized || _currentScreen == ScreenId::LOADING) {
        return;
    }

    switch (_currentScreen) {
        case ScreenId::HOME:
            _homeSelection = static_cast<HomeSelection>((static_cast<uint8_t>(_homeSelection) + 3) % 4);
            break;
       case ScreenId::ALERTS:
         _alertsSelection = (_alertsSelection == AlertsSelection::BUTTON_CLEAR) 
        ? AlertsSelection::BUTTON_OK 
        : AlertsSelection::BUTTON_CLEAR;
    break;
        case ScreenId::CONFIGURATION:
            _configurationSelection = static_cast<ConfigurationSelection>((static_cast<uint8_t>(_configurationSelection) + 3) % 4);
            break;
        case ScreenId::PARAMETERS:
            if (_brightnessBarFocused) {
                return;
            }
            _parametersSelection = (_parametersSelection == ParametersSelection::LUMINOSITY_LABEL) 
                ? ParametersSelection::ERASE_DATA_BUTTON 
                : ParametersSelection::LUMINOSITY_LABEL;
            break;
             case ScreenId::CHARTS:
            _moveCursorLeft(); 
            break;
        default:
            break;
    }
    _refreshSelectionVisuals();
}

ViewManager::Command ViewManager:: activateSelection() {
    if (!_initialized) {
        return Command::NONE;
    }
    
    // ════════════════════════════════════════════════
    // Si dialogue confirmation affiché, gérer réponse
    // ════════════════════════════════════════════════
    if (_showingConfirmDialog) {
        lv_obj_t* btnm = lv_msgbox_get_btns(_confirmDialog);
        uint16_t btn_id = lv_btnmatrix_get_selected_btn(btnm);
        _hideConfirmDialog();
        
        if (btn_id == 0) return Command::ERASE_DATA; // Bouton "Oui"
        return Command::NONE;
    }

    switch (_currentScreen) {
        case ScreenId::HOME:
            if (_homeSelection == HomeSelection::CONFIGURATION) {
                showConfigurationScreen();
            } else if (_homeSelection == HomeSelection::ALERTS) {
                showAlertsScreen();
            } else if (_homeSelection == HomeSelection::PREVISION) {
                showWeatherPrevisionScreen();
                return Command::NONE;
            } else if (_homeSelection == HomeSelection::DATA_PANEL) {
                showChartsScreen();
            }
            return Command::NONE;
            
        case ScreenId::ALERTS:
        
            if (_alertsSelection == AlertsSelection::BUTTON_OK) {
                showHomeScreen();
                return Command::ACKNOWLEDGE_ALERT;
            } else if (_alertsSelection == AlertsSelection::BUTTON_CLEAR) {
                return Command::CLEAR_ALERTS;
            }
            nextSelection();
            return Command::NONE;
            
        case ScreenId::CONFIGURATION:
            if (_configurationSelection == ConfigurationSelection::WIFI_SWITCH) {
                return Command::TOGGLE_WIFI;
            } else if (_configurationSelection == ConfigurationSelection::WIFI_SYNC_LABEL) {
                return Command::SYNC_RTC;
            } else if (_configurationSelection == ConfigurationSelection::SETTINGS_ICON) {
                showParametersScreen();
            }
            _refreshSelectionVisuals();
            return Command::NONE;
            
        case ScreenId::PARAMETERS:
            if (_brightnessBarFocused) {
                // Déjà sur la barre -> Entrer en mode édition
                return Command::ENTER_BRIGHTNESS_EDIT;
            }

            if (_parametersSelection == ParametersSelection::LUMINOSITY_LABEL) {
                // OK sur Label -> Donne le focus à la barre
                _brightnessBarFocused = true;
                Serial.println("[Nav] Focus sur barre luminosité");
                _refreshSelectionVisuals();
                return Command::NONE;
            } else if (_parametersSelection == ParametersSelection::ERASE_DATA_BUTTON) {
                _showConfirmDialog("Effacer toutes les\ndonnees ?");
            }
            _refreshSelectionVisuals();
            return Command::NONE;
            
        case ScreenId::CHARTS:
            showHomeScreen();
            return Command::NONE;
            
        default:
            return Command::NONE;
    }
}
void ViewManager::goBack() {
    if (!_initialized) {
        return;
    }
    if (_showingConfirmDialog) {
        _hideConfirmDialog();
        return;
    }
    switch (_currentScreen) {
        case ScreenId::CONFIGURATION:
            showHomeScreen();
            break;
        case ScreenId::PARAMETERS:
            if (_brightnessBarFocused) {
                _brightnessBarFocused = false;
                Serial.println("[Nav] Retour sur label luminosité");
                _refreshSelectionVisuals();
                return;
            }
            showConfigurationScreen();
            break;
        case ScreenId::ALERTS:
        case ScreenId::CHARTS:
            showHomeScreen();
            break;
        case ScreenId::HOME:
        case ScreenId::LOADING:
        case ScreenId::PREVISION:
        showHomeScreen();
    break;
        default:
            break;
    }
    _refreshSelectionVisuals();
}

void ViewManager::showLoadingScreen() {
    if (!_initialized || !ui_loadingscreen) {
        return;
    }
    _currentScreen = ScreenId::LOADING;
    _stopNotificationAnimation();
    if (_navigationFrame) {
        lv_obj_add_flag(_navigationFrame, LV_OBJ_FLAG_HIDDEN);
    }
    lv_scr_load(ui_loadingscreen);
}

void ViewManager::showHomeScreen() {
    if (!_initialized || !ui_homeScreen) {
        return;
    }
    _currentScreen = ScreenId::HOME;
    _stopLoadingAnimation();
    lv_scr_load(ui_homeScreen);
    _applyScreenLayout(ScreenId::HOME);
    _refreshSelectionVisuals();
}

void ViewManager::showAlertsScreen() {
    if (!_initialized || !ui_alertScreen) {
        return;
    }
    _currentScreen = ScreenId::ALERTS;
    _alertsSelection = AlertsSelection::BUTTON_OK;
    _stopLoadingAnimation();
    lv_scr_load(ui_alertScreen);
    _visibleNotificationStart = 0;
    _updateNotificationCards();
    _applyScreenLayout(ScreenId::ALERTS);
    _refreshSelectionVisuals();

}
void ViewManager::showConfigurationScreen() {
    if (!_initialized || !ui_configurationScreen) {
        return;
    }
    _currentScreen = ScreenId::CONFIGURATION;
    _inConfigurationSubMenu = true;
    _configurationSelection = ConfigurationSelection::WIFI_LABEL;
    _stopLoadingAnimation();
    lv_scr_load(ui_configurationScreen);
    _applyScreenLayout(ScreenId::CONFIGURATION);
    _refreshSelectionVisuals();
}

void ViewManager::showParametersScreen() {
    if (!_initialized || !ui_parametrescreen) {
        return;
    }
    _currentScreen = ScreenId::PARAMETERS;
    _inParametersSubMenu = true;
    _brightnessBarFocused = false;
    _parametersSelection = ParametersSelection::LUMINOSITY_LABEL;
    _stopLoadingAnimation();
    lv_scr_load(ui_parametrescreen);
    _applyScreenLayout(ScreenId::PARAMETERS);
    _refreshSelectionVisuals();
}


void ViewManager::_flushDisplay(lv_disp_drv_t* disp,
                                const lv_area_t* area,
                                lv_color_t* color_p) {
    auto* self = static_cast<ViewManager*>(disp->user_data);
    if (!self) {
        lv_disp_flush_ready(disp);
        return;
    }

    const uint16_t width = static_cast<uint16_t>(area->x2 - area->x1 + 1);
    const uint16_t height = static_cast<uint16_t>(area->y2 - area->y1 + 1);

    SPIBusLock::Guard lock(pdMS_TO_TICKS(50));
    if (!lock.locked()) {
        lv_disp_flush_ready(disp);
        return;
    }

    self->_tft.startWrite();
    self->_tft.setAddrWindow(area->x1, area->y1, width, height);
    self->_tft.pushColors(reinterpret_cast<uint16_t*>(&color_p->full), width * height, true);
    self->_tft.endWrite();

    lv_disp_flush_ready(disp);
}

void ViewManager::_showScreen(ScreenId screen) {
    _currentScreen = screen;
    _applyScreenLayout(screen);
    _refreshSelectionVisuals();
}

void ViewManager::_applyScreenLayout(ScreenId screen) {
    switch (screen) {
        case ScreenId::HOME:
            _configureStaticLayout();
            break;
        case ScreenId::ALERTS:
        case ScreenId::CONFIGURATION:
        case ScreenId::PARAMETERS:
        case ScreenId::CHARTS:
        case ScreenId::LOADING:
        default:
            break;
    }
}

void ViewManager::_configureStaticLayout() {
    if (ui_PrevisionPanel) {
        lv_obj_set_style_pad_all(ui_PrevisionPanel, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    }

  
       if (ui_labelPressure && ui_pressureimage) {
        lv_obj_align_to(ui_labelPressure, ui_pressureimage, LV_ALIGN_OUT_RIGHT_MID, 2, 0);
    }
}

void ViewManager::_refreshSelectionVisuals() {
    switch (_currentScreen) {
        case ScreenId::HOME:
            _applyHomeSelectionVisual();
            break;
        case ScreenId::ALERTS:
            _applyAlertsSelectionVisual();
            break;
        case ScreenId::CONFIGURATION:
            _applyConfigurationSelectionVisual();
            break;
        case ScreenId::PARAMETERS:
            _applyParametersSelectionVisual();
            break;
        case ScreenId::CHARTS:
            _applyChartsSelectionVisual();
            break;
        default:
            break;
    }

    _updateNavigationFrame();
}

void ViewManager::_applyHomeSelectionVisual() {
    if (ui_imgWiFi) _setSelectionStyle(ui_imgWiFi, _homeSelection == HomeSelection::CONFIGURATION);
    if (ui_Imgnotification) _setSelectionStyle(ui_Imgnotification, _homeSelection == HomeSelection::ALERTS);
    if (ui_PrevisionPanel) _setSelectionStyle(ui_PrevisionPanel, _homeSelection == HomeSelection::PREVISION);
    if (ui_DataPanel) _setSelectionStyle(ui_DataPanel, _homeSelection == HomeSelection::DATA_PANEL);
  
}

void ViewManager::_applyAlertsSelectionVisual() {
 
    if (ui_buttonClear) {
        _setSelectionStyle(ui_buttonClear, _alertsSelection == AlertsSelection::BUTTON_CLEAR);
    }
    if (ui_buttonOk) {
        _setSelectionStyle(ui_buttonOk, _alertsSelection == AlertsSelection::BUTTON_OK);
    }
}

void ViewManager::  _applyConfigurationSelectionVisual() {
    Serial.printf("[Visual] CONFIG - Selection:%d\n", static_cast<int>(_configurationSelection));
      if (ui_Panel6) _setSelectionStyle(ui_Panel6, false);
      
      if (ui_switchWifi && _networkManager) {
        bool wifiOn = _networkManager->isWiFiConnected() || _networkManager->isWiFiConnecting();
        if (wifiOn) {
            lv_obj_add_state(ui_switchWifi, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(ui_switchWifi, LV_STATE_CHECKED);
        }
        
        Serial.printf("  → Switch WiFi état: %s\n", wifiOn ? "ON" : "OFF");
    }
    
    if (ui_wifiConfiguration) _setSelectionStyle(ui_wifiConfiguration, _configurationSelection == ConfigurationSelection::WIFI_LABEL);
    if (ui_switchWifi) _setSelectionStyle(ui_switchWifi, _configurationSelection == ConfigurationSelection::WIFI_SWITCH);
    if (ui_Label13) _setSelectionStyle(ui_Label13, _configurationSelection == ConfigurationSelection::WIFI_SYNC_LABEL);
    if (ui_settingIcon) _setSelectionStyle(ui_settingIcon, _configurationSelection == ConfigurationSelection::SETTINGS_ICON);
  
}

void ViewManager::_applyParametersSelectionVisual() {
    Serial.printf("[Visual] PARAMS - Selection:%d BarFocused:%d Editing:%d\n", 
                  static_cast<int>(_parametersSelection), 
                  _brightnessBarFocused,
                  _brightnessEditing);

    if (ui_Panel10) {
        _setSelectionStyle(ui_Panel10, false);
    }
    
    if (ui_luminosityLabel) {
        _setSelectionStyle(ui_luminosityLabel, 
            !_brightnessBarFocused && _parametersSelection == ParametersSelection::LUMINOSITY_LABEL);
    }
    
    if (ui_ligthBar) {
        if (_brightnessEditing) {
            // Mode édition : outline ORANGE géré par setBrightnessEditing
            _setSelectionStyle(ui_ligthBar, false);
        } else if (_brightnessBarFocused) {
            _setSelectionStyle(ui_ligthBar, true); // Focus barre : BLEU
        } else {
            _setSelectionStyle(ui_ligthBar, false);
        }
    }

    if (ui_buttonOk2) {
        _setSelectionStyle(ui_buttonOk2, 
            !_brightnessBarFocused && _parametersSelection == ParametersSelection::ERASE_DATA_BUTTON);
    }
}

void ViewManager::_applyChartsSelectionVisual() {
    if (ui_courbe) {
        _setSelectionStyle(ui_courbe, _currentScreen == ScreenId::CHARTS);
    }
}

void ViewManager::_setSelectionStyle(lv_obj_t* object, bool selected) {
    if (!object) {
        return;
    }

    const lv_color_t focusColor = lv_palette_main(LV_PALETTE_BLUE);
    lv_obj_set_style_outline_width(object, selected ? 2 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(object, focusColor, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(object, selected ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_pad(object, selected ? 2 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(object, selected ? 10 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(object, focusColor, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(object, selected ? LV_OPA_30 : LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void ViewManager::_setSelectionStyleBlack(lv_obj_t* object, bool selected) {
    if (!object) {
        return;
    }

    const lv_color_t focusColor = lv_color_black();
    lv_obj_set_style_outline_width(object, selected ? 2 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(object, focusColor, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(object, selected ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_pad(object, selected ? 2 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(object, selected ? 10 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(object, focusColor, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(object, selected ? LV_OPA_30 : LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void ViewManager::setBrightnessEditing(bool editing) {
    _brightnessEditing = editing;
    if (ui_ligthBar) {
        if (editing) {
            lv_obj_set_style_outline_width(ui_ligthBar, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_outline_color(ui_ligthBar, lv_palette_main(LV_PALETTE_ORANGE), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_outline_opa(ui_ligthBar, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        } else {
            lv_obj_set_style_outline_width(ui_ligthBar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }
    _refreshSelectionVisuals();
}

void ViewManager::updateBrightnessBar(uint8_t brightness) {
    if (ui_ligthBar) {
        uint16_t val = static_cast<uint16_t>((static_cast<uint32_t>(brightness) * 100) / 255);
        lv_bar_set_value(ui_ligthBar, val, LV_ANIM_OFF);
    }
}

lv_obj_t* ViewManager::_getCurrentScreenObject() const {
    switch (_currentScreen) {
        case ScreenId::HOME:
            return ui_homeScreen;
        case ScreenId::ALERTS:
            return ui_alertScreen;
        case ScreenId::CONFIGURATION:
            return ui_configurationScreen;
        case ScreenId::PARAMETERS:
            return ui_parametrescreen;
        case ScreenId::CHARTS:
            return ui_chartscreen;
        case ScreenId::PREVISION:
            return ui_weatherPrevisionScreen;
        case ScreenId::LOADING:
        default:
            return ui_loadingscreen;
    }
}

lv_obj_t* ViewManager::_getFocusedNavigationObject() const {
    switch (_currentScreen) {
        case ScreenId::HOME:
            switch (_homeSelection) {
                case HomeSelection::CONFIGURATION:
                    return ui_imgWiFi;
                case HomeSelection::ALERTS:
                    return ui_Imgnotification;
                case HomeSelection::PREVISION:
                    return ui_PrevisionPanel;
                case HomeSelection::DATA_PANEL:
                    return ui_DataPanel;
            
                default:
                    return nullptr;
            }
        case ScreenId::ALERTS:
            switch (_alertsSelection) {
               
                case AlertsSelection::BUTTON_CLEAR:
                    return ui_buttonClear;
                case AlertsSelection::BUTTON_OK:
                    return ui_buttonOk;
                default:
                    return nullptr;
            }
        case ScreenId::CONFIGURATION:
            switch (_configurationSelection) {
                case ConfigurationSelection::WIFI_LABEL: return ui_wifiConfiguration;
                case ConfigurationSelection::WIFI_SWITCH: return ui_switchWifi;
                case ConfigurationSelection::WIFI_SYNC_LABEL: return ui_Label13;
                case ConfigurationSelection::SETTINGS_ICON: return ui_settingIcon;
                default: return nullptr;
            }
        case ScreenId::PARAMETERS:
            switch (_parametersSelection) {
                case ParametersSelection::LUMINOSITY_LABEL: 
                    return _brightnessBarFocused ? ui_ligthBar : ui_luminosityLabel;
                case ParametersSelection::ERASE_DATA_BUTTON: return ui_buttonOk2;
                default: return nullptr;
            }
        case ScreenId::CHARTS:
            return ui_courbe;
        case ScreenId::LOADING:
        default:
            return nullptr;
    }
}

void ViewManager::_ensureNavigationFrame(lv_obj_t* parent) {
    if (!parent) {
        return;
    }

    if (_navigationFrame && lv_obj_get_parent(_navigationFrame) != parent) {
        lv_obj_del(_navigationFrame);
        _navigationFrame = nullptr;
    }

    if (_navigationFrame) {
        return;
    }

    _navigationFrame = lv_obj_create(parent);
    lv_obj_remove_style_all(_navigationFrame);
    lv_obj_clear_flag(_navigationFrame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(_navigationFrame, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_style_bg_opa(_navigationFrame, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(_navigationFrame, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(_navigationFrame, lv_palette_main(LV_PALETTE_ORANGE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(_navigationFrame, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(_navigationFrame, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(_navigationFrame, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(_navigationFrame, lv_color_white(), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(_navigationFrame, LV_OPA_70, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(_navigationFrame, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_color(_navigationFrame, lv_palette_main(LV_PALETTE_ORANGE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(_navigationFrame, LV_OPA_30, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(_navigationFrame, LV_OBJ_FLAG_HIDDEN);
}

void ViewManager::_updateNavigationFrame() {
    lv_obj_t* screen = _getCurrentScreenObject();
    lv_obj_t* focusedObject = _getFocusedNavigationObject();

    if (!screen || !focusedObject || _currentScreen == ScreenId::LOADING) {
        if (_navigationFrame) {
            lv_obj_add_flag(_navigationFrame, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    _ensureNavigationFrame(screen);
    if (!_navigationFrame) {
        return;
    }

    lv_area_t targetArea;
    lv_area_t screenArea;
    lv_obj_get_coords(focusedObject, &targetArea);
    lv_obj_get_coords(screen, &screenArea);

    const lv_coord_t framePadding = 4;
    const lv_coord_t frameX = targetArea.x1 - screenArea.x1 - framePadding;
    const lv_coord_t frameY = targetArea.y1 - screenArea.y1 - framePadding;
    const lv_coord_t frameW = (targetArea.x2 - targetArea.x1 + 1) + (framePadding * 2);
    const lv_coord_t frameH = (targetArea.y2 - targetArea.y1 + 1) + (framePadding * 2);

    lv_obj_set_pos(_navigationFrame, frameX, frameY);
    lv_obj_set_size(_navigationFrame, frameW, frameH);
    lv_obj_clear_flag(_navigationFrame, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(_navigationFrame);
}

void ViewManager::_startLoadingAnimation() {
    if (_loadingAnimationRunning || !ui_loadingimg) {
        return;
    }

    loadingAnimation_Animation(ui_loadingimg, 0);
    _loadingAnimationRunning = true;
}

void ViewManager::_stopLoadingAnimation() {
    if (!ui_loadingimg) {
        return;
    }

    lv_anim_del(ui_loadingimg, NULL);
    lv_img_set_angle(ui_loadingimg, 0);
    lv_img_set_src(ui_loadingimg, &ui_img_meteo_1_png);
    _loadingAnimationRunning = false;
}

void ViewManager::_startNotificationAnimation() {
    if (_notificationAnimationRunning || !ui_Imgnotification) {
        return;
    }

    notificationAnimation_Animation(ui_Imgnotification, 0);
    _notificationAnimationRunning = true;
}

void ViewManager::_stopNotificationAnimation() {
    if (!ui_Imgnotification) {
        return;
    }

    lv_anim_del(ui_Imgnotification, NULL);
    lv_img_set_angle(ui_Imgnotification, 0);
    _notificationAnimationRunning = false;
}

void ViewManager::_setImageAngle(void* obj, int32_t value) {
    if (!obj) return;
    lv_img_set_angle(static_cast<lv_obj_t*>(obj), value);
}

const char* ViewManager::_weekdayLabel(uint16_t year, uint8_t month, uint8_t day) const {
    static const char* dayNames[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
    
    // Vérification des valeurs
    if (year < 1900 || month < 1 || month > 12 || day < 1 || day > 31) {
        return "---";
    }
    
    // Algorithme de Zeller
    uint16_t y = year;
    uint16_t m = month;
    
    // Janvier et Février sont comptés comme mois 13 et 14 de l'année précédente
    if (m < 3) {
        m += 12;
        y--;
    }
    
    uint16_t q = day;
    uint16_t k = y % 100;      // année du siècle
    uint16_t j = y / 100;      // siècle
    
    // Formule de Zeller ( calendrier grégorien)
    int h = (q + ((13 * (m + 1)) / 5) + k + (k / 4) + (j / 4) - (2 * j)) % 7;
    
 
    // Conversion correcte
    uint8_t dayOfWeek = (h + 6) % 7;
    
    return dayNames[dayOfWeek];
}
const char* ViewManager::_monthLabel(uint8_t month) const {
    static const char* monthNames[] = {
        "Janvier", "Février", "Mars", "Avril", "Mai", "Juin",
        "Juillet", "Août", "Septembre", "Octobre", "Novembre", "Décembre"
    };
    if (month < 1 || month > 12) return "???";
    return monthNames[month - 1];
}

/*
void* ViewManager::_getHomeSelectionObject() const {
    switch (_homeSelection) {
        case HomeSelection::ALERTS:
            return static_cast<void*>(ui_Imgnotification);
        case HomeSelection::FORECAST:
            return static_cast<void*>(ui_previsionImage);
        case HomeSelection::CONFIGURATION:
            return static_cast<void*>(ui_imgWiFi);
        default:
            return nullptr;
    }
}
*/


void ViewManager::showChartsScreen() {
    if (!_initialized || !ui_chartscreen) {
        return;
    }
    _currentScreen = ScreenId::CHARTS;
    _stopLoadingAnimation();
    lv_scr_load(ui_chartscreen);
    _applyScreenLayout(ScreenId::CHARTS);
    
    // ════════════════════════════════════════════════
    // Récupérer les séries depuis ui.c (UNE SEULE FOIS)
    // ════════════════════════════════════════════════
    if (!_chartSeriesTemp && ui_courbe) {
        Serial.println("[ViewManager] Récupération des séries depuis ui.c");
        
        _chartSeriesTemp = ui_courbe_series_temp;
        _chartSeriesHumidity = ui_courbe_series_humidity;
        _chartSeriesPressure = ui_courbe_series_pressure;
        _chartSeriesLight = ui_courbe_series_light;
        
        if (!_chartSeriesTemp || !_chartSeriesHumidity || !_chartSeriesPressure || !_chartSeriesLight) {
            Serial.println("[ViewManager] ❌ ERREUR: séries NULL !");
            return;
        }
        
        Serial.println("[ViewManager] ✓ 4 séries récupérées avec succès");
        
        // Créer le curseur
        _chartCursor = lv_chart_add_cursor(ui_courbe, lv_palette_main(LV_PALETTE_GREY), LV_DIR_BOTTOM);
        if (_chartCursor) {
            Serial.println("[ViewManager] ✓ Curseur créé");
        }
    }
    
    _chartCursorIndex = 0; 
    _refreshSelectionVisuals();
}
void ViewManager::_updateChartData(const ChartData_t& chartData) {
    if (!ui_courbe) {
        Serial.println("[ViewManager] ❌ ui_courbe NULL");
        return;
    }
    
    // Vérifie que les séries sont valides
    if (!_chartSeriesTemp || !_chartSeriesHumidity || !_chartSeriesPressure || !_chartSeriesLight) {
  
        return;
    }
    
    if (chartData.dataPoints == 0) {

        return;
    }
    
    uint8_t points = (chartData.dataPoints > 15) ? 15 : chartData.dataPoints;
    
    Serial.printf("[Chart] ══════════ Mise à jour: %d points ══════════\n", points);
    
    // ════════════════════════════════════════════════
    // AXE Y GAUCHE (PRIMARY) : Température en °C
    // ════════════════════════════════════════════════
    float tempMin = chartData.temperature[0];
    float tempMax = chartData.temperature[0];
    for (uint8_t i = 1; i < points; i++) {
        if (chartData.temperature[i] < tempMin) tempMin = chartData.temperature[i];
        if (chartData.temperature[i] > tempMax) tempMax = chartData.temperature[i];
    }
    
    float margin = (tempMax - tempMin < 4.0f) ? 3.0f : 2.0f;
    lv_chart_set_range(ui_courbe, LV_CHART_AXIS_PRIMARY_Y,
                       static_cast<lv_coord_t>(tempMin - margin),
                       static_cast<lv_coord_t>(tempMax + margin));
    
    Serial.printf("[Chart] Temp: %.1f°C - %.1f°C\n", tempMin, tempMax);

    // ════════════════════════════════════════════════
    // AXE Y DROITE (SECONDARY) : 0-100%
    // ════════════════════════════════════════════════
    lv_chart_set_range(ui_courbe, LV_CHART_AXIS_SECONDARY_Y, 0, 100);

    // Calculer plages pour normalisation
    float pressMin = chartData.pressure[0], pressMax = chartData.pressure[0];
    float lightMin = chartData.light_lux[0], lightMax = chartData.light_lux[0];
    
    for (uint8_t i = 1; i < points; i++) {
        if (chartData.pressure[i] < pressMin) pressMin = chartData.pressure[i];
        if (chartData.pressure[i] > pressMax) pressMax = chartData.pressure[i];
        if (chartData.light_lux[i] < lightMin) lightMin = chartData.light_lux[i];
        if (chartData.light_lux[i] > lightMax) lightMax = chartData.light_lux[i];
    }
    
    float pressRange = (pressMax - pressMin < 0.5f) ? 10.0f : (pressMax - pressMin);
    float lightRange = (lightMax - lightMin < 1.0f)  ? 100.0f : (lightMax - lightMin);
    
    Serial.printf("[Chart] Pression: %.0f - %.0f hPa\n", pressMin, pressMax);
    Serial.printf("[Chart] Lumière: %.0f - %.0f lux\n", lightMin, lightMax);

    // ════════════════════════════════════════════════
    // Remplir les séries
    // ════════════════════════════════════════════════
    for (uint8_t i = 0; i < points; i++) {
        // Température (axe gauche, valeur directe)
        lv_coord_t tempVal = static_cast<lv_coord_t>(chartData.temperature[i]);
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesTemp, i, tempVal);

        // Humidité (axe droite, déjà en %)
        lv_coord_t humVal = static_cast<lv_coord_t>(
            constrain(chartData.humidity[i], 0.0f, 100.0f));
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesHumidity, i, humVal);

        // Pression (normalisée 10-90%)
        float pressNorm = ((chartData.pressure[i] - pressMin) / pressRange) * 80.0f + 10.0f;
        lv_coord_t pressVal = static_cast<lv_coord_t>(constrain(pressNorm, 0.0f, 100.0f));
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesPressure, i, pressVal);

        // Luminosité (normalisée 10-90%)
        float lightNorm = ((chartData.light_lux[i] - lightMin) / lightRange) * 80.0f + 10.0f;
        lv_coord_t lightVal = static_cast<lv_coord_t>(constrain(lightNorm, 0.0f, 100.0f));
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesLight, i, lightVal);
        
     
    }

    // Masquer les points non utilisés
    for (uint8_t i = points; i < 15; i++) {
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesTemp, i, LV_CHART_POINT_NONE);
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesHumidity, i, LV_CHART_POINT_NONE);
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesPressure, i, LV_CHART_POINT_NONE);
        lv_chart_set_value_by_id(ui_courbe, _chartSeriesLight, i, LV_CHART_POINT_NONE);
    }

    lv_chart_refresh(ui_courbe);
     _updateCursorLabel(chartData);
    Serial.println("[Chart] ✓ Graphique mis à jour");
}
void ViewManager::_moveCursorLeft() {
    if (_chartCursorIndex > 0) {
        _chartCursorIndex--;
    }
}

void ViewManager::_moveCursorRight() {
    if (_chartCursorIndex < 14) {
        _chartCursorIndex++;
    }
}

void ViewManager::_updateCursorLabel(const ChartData_t& chartData) {
    // Mettre à jour les labels en haut avec les valeurs du point sélectionné
    if (_chartCursorIndex >= chartData.dataPoints) return;
    
    char buf[16];
    
    if (ui_tempLabel) {
        snprintf(buf, sizeof(buf), "T:%.1f", chartData.temperature[_chartCursorIndex]);
        lv_label_set_text(ui_tempLabel, buf);
    }
    if (ui_HumLabel) {
        snprintf(buf, sizeof(buf), "H:%.0f%%", chartData.humidity[_chartCursorIndex]);
        lv_label_set_text(ui_HumLabel, buf);
    }
    if (ui_PressureLabel) {
        snprintf(buf, sizeof(buf), "P:%.0f", chartData.pressure[_chartCursorIndex]);
        lv_label_set_text(ui_PressureLabel, buf);
    }
    if (ui_LuminositLabel) {
        snprintf(buf, sizeof(buf), "L:%.0f", chartData.light_lux[_chartCursorIndex]);
        lv_label_set_text(ui_LuminositLabel, buf);
    }
    

    if (ui_courbe && _chartCursor && _chartSeriesTemp) {
        lv_chart_set_cursor_point(ui_courbe, _chartCursor, _chartSeriesTemp, _chartCursorIndex);
    }
}


void ViewManager::renderCharts(const ChartData_t& chartData) {
    if (!_initialized) {
        Serial.println("[ViewManager] Non initialisé");
        return;
    }
    
    if (!ui_courbe) {
        Serial.println("[ViewManager] ui_courbe non disponible");
        return;
    }
    
    unsigned long now = millis();
    if (now - _lastChartUpdateMs < _chartUpdateIntervalMs) {
        // Skip frequent updates to reduce LVGL render pressure on small TFT
        return;
    }
    _lastChartUpdateMs = now;

    Serial.printf("[ViewManager] renderCharts: %d points\n", chartData.dataPoints);
    _updateChartData(chartData);
     _updateCursorLabel(chartData); 
}
void ViewManager::_showConfirmDialog(const char* message) {
    if (!_initialized || !_getCurrentScreenObject()) {
        return;
    }
    
    static const char * btns[] = {"Oui", "Non", ""};
    _confirmDialog = lv_msgbox_create(NULL, "Confirmation", message, btns, true);
    lv_obj_center(_confirmDialog);
    lv_obj_set_style_text_font(_confirmDialog, &lv_font_montserrat_10, LV_PART_MAIN | LV_STATE_DEFAULT);
    
    // Pré-sélectionner le premier bouton (Oui)
    lv_obj_t* btnm = lv_msgbox_get_btns(_confirmDialog);
    if (btnm) lv_btnmatrix_set_selected_btn(btnm, 0);

    _showingConfirmDialog = true;
    
    Serial.println("[View] ✓ Dialogue confirmation affiché");
}

void ViewManager::_hideConfirmDialog() {
    if (_confirmDialog) {
        lv_msgbox_close(_confirmDialog);
        _confirmDialog = nullptr;
    }
    _showingConfirmDialog = false;
    
    Serial.println("[View] ✓ Dialogue confirmation fermé");
}
void ViewManager::_updateAlertCard(lv_obj_t* cardPanel, 
                                   lv_obj_t* imageCard, 
                                   lv_obj_t* labelCard, 
                                   lv_obj_t* timeLabel,
                                   const Alert_t& alert,
                                   const Forecast_t& forecast) {
    if (!cardPanel || !imageCard || !labelCard || !timeLabel) {
        return;
    }
    
    // ════════════════════════════════════════════════
    // Image : Alerte active > Icône météo prévision
    // ════════════════════════════════════════════════
    if (alert.active) {
        // Icône selon type d'alerte
        switch (alert.type) {
            case ALERT_TEMPERATURE_HIGH:
            case ALERT_TEMPERATURE_LOW:
                lv_img_set_src(imageCard, &ui_img_thermometre_png);
                break;
            case ALERT_HUMIDITY_HIGH:
            case ALERT_HUMIDITY_LOW:
                lv_img_set_src(imageCard, &ui_img_humidite_png);
                break;
            case ALERT_PRESSURE_RAPID_CHANGE:
                lv_img_set_src(imageCard, &ui_img_vent_png);
                break;
            case ALERT_FORECAST_CHANGE: 
            default:
                lv_img_set_src(imageCard, _mapForecastIcon(forecast.icon));
                break;
        }
    } else {
        // Pas d'alerte → icône prévision
        lv_img_set_src(imageCard, _mapForecastIcon(forecast.icon));
    }
    
    // ════════════════════════════════════════════════
    // Label : Message alerte ou prévision
    // ════════════════════════════════════════════════
    if (alert.active && strlen(alert.message) > 0) {
        lv_label_set_text(labelCard, alert.message);
    } else if (forecast.valid && strlen(forecast.text) > 0) {
        lv_label_set_text(labelCard, forecast.text);
    } else {
        lv_label_set_text(labelCard, "Aucune notification");
    }
    
    // ════════════════════════════════════════════════
    // Temps : "il y a Xmin" si alerte, sinon "maintenant"
    // ════════════════════════════════════════════════
    char timeBuf[32];
    if (alert.active && alert.timestamp > 0) {
        unsigned long deltaMs = millis() - alert.timestamp;
        unsigned long deltaSec = deltaMs / 1000;
        
        if (deltaSec < 60) {
            snprintf(timeBuf, sizeof(timeBuf), "il y a %lus", deltaSec);
        } else if (deltaSec < 3600) {
            snprintf(timeBuf, sizeof(timeBuf), "il y a %lumin", deltaSec / 60);
        } else if (deltaSec < 86400) {
            snprintf(timeBuf, sizeof(timeBuf), "il y a %luh", deltaSec / 3600);
        } else {
            snprintf(timeBuf, sizeof(timeBuf), "il y a %luj", deltaSec / 86400);
        }
    } else {
        snprintf(timeBuf, sizeof(timeBuf), "maintenant");
    }
    lv_label_set_text(timeLabel, timeBuf);
}
void ViewManager::_showToast(const char* message, uint32_t duration_ms) {
    if (!_initialized || !_getCurrentScreenObject()) {
        return;
    }
    
    // Supprimer toast précédent si existe
    if (_toastMessage) {
        lv_obj_del(_toastMessage);
        _toastMessage = nullptr;
    }
    
    // Créer le toast
    _toastMessage = lv_obj_create(_getCurrentScreenObject());
    lv_obj_set_size(_toastMessage, 180, 40);
    lv_obj_align(_toastMessage, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_color(_toastMessage, lv_color_hex(0x333333), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_toastMessage, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_border_width(_toastMessage, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(_toastMessage, 8, LV_PART_MAIN);
    lv_obj_clear_flag(_toastMessage, LV_OBJ_FLAG_SCROLLABLE);
    
    // Label du message
    lv_obj_t* label = lv_label_create(_toastMessage);
    lv_label_set_text(label, message);
    lv_obj_set_style_text_color(label, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(label);
    
    // Animation d'apparition
    lv_obj_set_style_opa(_toastMessage, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_anim_t anim_in;
    lv_anim_init(&anim_in);
    lv_anim_set_var(&anim_in, _toastMessage);
    lv_anim_set_values(&anim_in, LV_OPA_TRANSP, LV_OPA_90);
    lv_anim_set_time(&anim_in, 200);
    lv_anim_set_exec_cb(&anim_in, [](void* obj, int32_t v) {
        lv_obj_set_style_opa((lv_obj_t*)obj, v, LV_PART_MAIN);
    });
    lv_anim_start(&anim_in);
    
    // Auto-destruction après durée
    lv_timer_t* timer = lv_timer_create([](lv_timer_t* t) {
        ViewManager* vm = (ViewManager*)t->user_data;
        if (vm) vm->_hideToast();
        lv_timer_del(t);
    }, duration_ms, this);
    
    Serial.printf("[Toast] Affiché: %s (%lums)\n", message, duration_ms);
}

void ViewManager::_hideToast() {
    if (_toastMessage) {
        lv_obj_del(_toastMessage);
        _toastMessage = nullptr;
    }
}
 void ViewManager::setNetworkManager(NetworkManager* nm) { 
    _networkManager = nm; }
   void ViewManager::renderNotifications(const NotificationBuffer_t& notifications) {
    if (!_initialized || _currentScreen != ScreenId::ALERTS) {
        return;
    }
    
    _notificationBuffer = notifications;
    _updateNotificationCards();
}

void ViewManager::_updateNotificationCards() {
    if (!ui_notifContainerPannel) {
        Serial.println("[View] Container notifications NULL");
        return;
    }
    
    // ════════════════════════════════════════════════
    // 1. VIDER LE CONTAINER
    // ════════════════════════════════════════════════
    lv_obj_clean(ui_notifContainerPannel);
    
    if (_notificationBuffer.count == 0) {
        // Message "Aucune notification"
        lv_obj_t* emptyLabel = lv_label_create(ui_notifContainerPannel);
        lv_label_set_text(emptyLabel, "Aucune notification");
        lv_obj_set_style_text_color(emptyLabel, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_text_font(emptyLabel, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_center(emptyLabel);
        
        Serial.println("[View] Aucune notification à afficher");
        return;
    }
    
    // ════════════════════════════════════════════════
    // 2. CRÉER LES CARTES VISIBLES (fenêtre glissante)
    // ════════════════════════════════════════════════
    uint8_t endIndex = (uint8_t)min((int)(_visibleNotificationStart + MAX_VISIBLE_CARDS), 
                                    (int)_notificationBuffer.count);
    
    Serial.printf("[View] Affichage notifications %d-%d / %d\n", 
                  _visibleNotificationStart, endIndex - 1, 
                  _notificationBuffer.count);
    
    for (uint8_t i = _visibleNotificationStart; i < endIndex; i++) {
        const NotificationItem_t& notif = _notificationBuffer.items[i];
        lv_obj_t* card = _createNotificationCard(ui_notifContainerPannel, notif);
        
        // Highlight si sélectionnée
        if (i == _notificationBuffer.currentIndex) {
            _setSelectionStyle(card, true);
        }
    }
    
    // Scroll vers la carte sélectionnée
    if (_notificationBuffer.currentIndex >= _visibleNotificationStart && 
        _notificationBuffer.currentIndex < endIndex) {
        uint8_t localIndex = _notificationBuffer.currentIndex - _visibleNotificationStart;
        lv_obj_t* selectedCard = lv_obj_get_child(ui_notifContainerPannel, localIndex);
        if (selectedCard) {
            lv_obj_scroll_to_view(selectedCard, LV_ANIM_ON);
        }
    }
}

lv_obj_t* ViewManager::_createNotificationCard(lv_obj_t* parent, 
                                               const NotificationItem_t& notif) {
    // ════════════════════════════════════════════════
    // CRÉER LE PANNEAU DE LA CARTE
    // ════════════════════════════════════════════════
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_height(card, 36);
    lv_obj_set_width(card, lv_pct(100));
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(card, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_radius(card, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 6, LV_PART_MAIN);
    //lv_obj_set_style_margin_bottom(card, 4, LV_PART_MAIN);
    
    // Bordure selon sévérité
    lv_color_t borderColor;
    switch (notif.severity) {
        case SEVERITY_CRITICAL:
            borderColor = lv_palette_main(LV_PALETTE_RED);
            break;
        case SEVERITY_WARNING:
            borderColor = lv_palette_main(LV_PALETTE_ORANGE);
            break;
        case SEVERITY_INFO:
        default:
            borderColor = lv_palette_main(LV_PALETTE_BLUE);
            break;
    }
    lv_obj_set_style_border_color(card, borderColor, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 2, LV_PART_MAIN);
    lv_obj_set_style_border_opa(card, LV_OPA_80, LV_PART_MAIN);
    
    // ════════════════════════════════════════════════
    // ICÔNE IMAGE À GAUCHE
    // ════════════════════════════════════════════════
    lv_obj_t* icon = lv_img_create(card);
    lv_img_set_src(icon, _mapNotificationIcon(notif.type, notif.icon));
    lv_obj_set_width(icon, LV_SIZE_CONTENT);
    lv_obj_set_height(icon, LV_SIZE_CONTENT);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 4, 0);
    lv_img_set_zoom(icon, 180);  // 1.8x
    
    // ════════════════════════════════════════════════
    // LABEL MESSAGE (ligne 1)
    // ════════════════════════════════════════════════
    lv_obj_t* labelMsg = lv_label_create(card);
    lv_label_set_text(labelMsg, notif.message);
    lv_obj_set_style_text_font(labelMsg, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(labelMsg, lv_color_black(), LV_PART_MAIN);
    lv_obj_align(labelMsg, LV_ALIGN_TOP_LEFT, 28, 2);  // 28px après icône
    lv_label_set_long_mode(labelMsg, LV_LABEL_LONG_DOT);
    lv_obj_set_width(labelMsg, 110);
    
    // ════════════════════════════════════════════════
    // LABEL TEMPS (ligne 2)
    // ════════════════════════════════════════════════
    lv_obj_t* timeLabel = lv_label_create(card);
    char timeBuf[32];
    unsigned long deltaMs = millis() - notif.timestamp;
    unsigned long deltaSec = deltaMs / 1000;
    
    if (deltaSec < 60) {
        snprintf(timeBuf, sizeof(timeBuf), "   il y a %lus", deltaSec);
    } else if (deltaSec < 3600) {
        snprintf(timeBuf, sizeof(timeBuf), "   il y a %lumin", deltaSec / 60);
    } else if (deltaSec < 86400) {
        snprintf(timeBuf, sizeof(timeBuf), "   il y a %luh", deltaSec / 3600);
    } else {
        snprintf(timeBuf, sizeof(timeBuf), "   il y a %luj", deltaSec / 86400);
    }
    
    lv_label_set_text(timeLabel, timeBuf);
    lv_obj_set_style_text_font(timeLabel, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(timeLabel, lv_color_hex(0x888888), LV_PART_MAIN);
    lv_obj_align(timeLabel, LV_ALIGN_BOTTOM_LEFT, 28, -2);
    
    return card;
}


// ════════════════════════════════════════════════════════════════
// MAPPING ICÔNE MÉTÉO (utilisé partout)
// ════════════════════════════════════════════════════════════════
const lv_img_dsc_t* ViewManager::_mapForecastIcon(WeatherIcon_t icon) const {
    switch (icon) {
        case ICON_SUNNY:
            return &ui_img_soleil_png;           // ☀️ Ensoleillé
            
        case ICON_PARTLY_CLOUDY:
            return &ui_img_meteo_11_png;         // ⛅ Partiellement nuageux
            
        case ICON_CLOUDY:
        case ICON_OVERCAST:
            return &ui_img_meteo_11_png;         // ☁️ Nuageux/Couvert
            
        case ICON_RAINY:
        case ICON_STORMY:
        return &ui_img_meteo_20_png;         // 🌧️⛈️ Pluie/Orage
            
        case ICON_FROST:
            return &ui_img_meteo_20_png;         // ❄️ Gel/Givre
            
        case ICON_UNKNOWN:
        default:
            return &ui_img_meteo_1_png;          // ❓ Indéterminé
    }
}


// ════════════════════════════════════════════════════════════════
// MAPPING ICÔNE NOTIFICATION (version fusionnée intelligente)
// ════════════════════════════════════════════════════════════════
const lv_img_dsc_t* ViewManager::_mapNotificationIcon(AlertType_t type, 
                                                       WeatherIcon_t icon) const {
    // ════════════════════════════════════════════════
    // PRIORITÉ 1 : Icônes spécifiques par type d'alerte
    // ════════════════════════════════════════════════
    switch (type) {
        // ─────────────────────────────────────────────────
        // 🌡️ ALERTES TEMPÉRATURE HAUTE → Soleil brûlant
        // ─────────────────────────────────────────────────
        case ALERT_TEMP_HIGH:
        case ALERT_TEMPERATURE_HIGH:
        case ALERT_HEAT_DISCOMFORT:
        case ALERT_HEAT_INDEX_HIGH:
            return &ui_img_soleil_png;
            
        // ─────────────────────────────────────────────────
        // 🥶 ALERTES TEMPÉRATURE BASSE → Thermomètre
        // ─────────────────────────────────────────────────
        case ALERT_TEMP_LOW:
        case ALERT_TEMPERATURE_LOW:
            return &ui_img_thermometre_png;
            
        // ─────────────────────────────────────────────────
        // ❄️ ALERTE GEL → Pluie/Neige (ou créer icône gel)
        // ─────────────────────────────────────────────────
        case ALERT_FROST_RISK:
            return &ui_img_meteo_20_png;  // Neige/gel
            
        // ─────────────────────────────────────────────────
        // 💧 ALERTES HUMIDITÉ → Icône humidité
        // ─────────────────────────────────────────────────
        case ALERT_HUMIDITY_HIGH:
        case ALERT_HUMIDITY_LOW:
        case ALERT_DEW_POINT_CLOSE:
            return &ui_img_humidite_png;
            
        // ─────────────────────────────────────────────────
        // 💨 ALERTES PRESSION / TEMPÊTE → Vent
        // ─────────────────────────────────────────────────
        case ALERT_PRESSURE_DROP:
        case ALERT_PRESSURE_DROP_1H:
        case ALERT_PRESSURE_LOW:
        case ALERT_PRESSURE_RAPID_CHANGE:
            return &ui_img_vent_png;
            
        // ─────────────────────────────────────────────────
        // ⛈️ ALERTE TEMPÊTE → Pluie/Orage
        // ─────────────────────────────────────────────────
        case ALERT_STORM_RISK:
            return &ui_img_meteo_20_png;
            
        // ─────────────────────────────────────────────────
        // ☀️ ALERTES LUMIÈRE → Icône lux
        // ─────────────────────────────────────────────────
        case ALERT_LUX_EXCESSIVE:
        case ALERT_LUX_HIGH:
            return &ui_img_lux_png;
            
        // ─────────────────────────────────────────────────
        // 🔧 ALERTE CAPTEUR DÉFAILLANT → Thermomètre cassé
        // ─────────────────────────────────────────────────
        case ALERT_SENSOR_FAILURE:
            return &ui_img_thermometre_png;
            
        // ─────────────────────────────────────────────────
        // 📡 ALERTE WIFI PERDU → Icône WiFi
        // ─────────────────────────────────────────────────
        case ALERT_WIFI_LOST:
            return &ui_img_373312901;
            
        // ─────────────────────────────────────────────────
        // 🌦️ CHANGEMENT DE PRÉVISION → Icône météo dynamique
        // ─────────────────────────────────────────────────
        case ALERT_FORECAST_CHANGE:
            // Utilise l'icône de la prévision en cours
            return _mapForecastIcon(icon);
            
        // ─────────────────────────────────────────────────
        // ❓ DÉFAUT : Utiliser icône météo si disponible
        // ─────────────────────────────────────────────────
        case ALERT_NONE:
        default:
            return _mapForecastIcon(icon);
    }
}

void ViewManager::scrollNotificationsUp() {
    if (_notificationBuffer.count == 0) return;
    
    if (_notificationBuffer.currentIndex > 0) {
        _notificationBuffer.currentIndex--;
        
        // Ajuster fenêtre visible
        if (_notificationBuffer.currentIndex < _visibleNotificationStart) {
            _visibleNotificationStart = _notificationBuffer.currentIndex;
        }
        
        Serial.printf("[View] Scroll UP → notif %d\n", _notificationBuffer.currentIndex);
        _updateNotificationCards();
    }
}

void ViewManager::scrollNotificationsDown() {
    if (_notificationBuffer.count == 0) return;
    
    if (_notificationBuffer.currentIndex < _notificationBuffer.count - 1) {
        _notificationBuffer.currentIndex++;
        
        // Ajuster fenêtre visible
        if (_notificationBuffer.currentIndex >= _visibleNotificationStart + MAX_VISIBLE_CARDS) {
            _visibleNotificationStart = _notificationBuffer.currentIndex - MAX_VISIBLE_CARDS + 1;
        }
        
        Serial.printf("[View] Scroll DOWN → notif %d\n", _notificationBuffer.currentIndex);
        _updateNotificationCards();
    }
}

// ====================== NOUVEL ÉCRAN PRÉVISION ======================

void ViewManager::showWeatherPrevisionScreen() {
    if (!_initialized || !ui_weatherPrevisionScreen) {
        return;
    }
    _currentScreen = ScreenId::PREVISION;
    _stopLoadingAnimation();
    lv_scr_load(ui_weatherPrevisionScreen);
    _applyScreenLayout(ScreenId::PREVISION);
    _refreshSelectionVisuals();
}

void ViewManager::renderWeatherPrevision(const Forecast_t& forecast, const ForecastEngine& engine) {
    if (!_initialized || _currentScreen != ScreenId::PREVISION) {
        return;
    }
    _updatePrevisionData(forecast, engine);
}


void ViewManager::_updatePrevisionData(const Forecast_t& forecast, const ForecastEngine& engine) {
    char buf[64];

    // ════════════════════════════════════════════════
    // CARTE PRINCIPALE - Icône selon prévision réelle
    // ════════════════════════════════════════════════
    if (ui_previsionIcon) {
        const lv_img_dsc_t* mainIcon = _mapForecastIcon(forecast.icon);
        lv_img_set_src(ui_previsionIcon, mainIcon);
    }

    if (ui_previsionTextLabel) {
        // Texte généré par l'algorithme Zambretti
        lv_label_set_text(ui_previsionTextLabel, forecast.valid ? forecast.text : "Analyse en cours...");
    }

    // ════════════════════════════════════════════════
    // BARRE DE SCORE (0-100) avec gradient adaptatif
    // ════════════════════════════════════════════════
    if (ui_previsionScoreBar) {
        lv_bar_set_value(ui_previsionScoreBar, forecast.forecast_score, LV_ANIM_ON);
        
        lv_color_t scoreColor;
        if (forecast.forecast_score >= 75) {
            scoreColor = lv_palette_main(LV_PALETTE_GREEN);       // Beau temps
        } else if (forecast.forecast_score >= 60) {
            scoreColor = lv_palette_main(LV_PALETTE_LIGHT_GREEN); // Plutôt beau
        } else if (forecast.forecast_score >= 40) {
            scoreColor = lv_palette_main(LV_PALETTE_ORANGE);      // Variable
        } else if (forecast.forecast_score >= 25) {
            scoreColor = lv_palette_main(LV_PALETTE_DEEP_ORANGE); // Risque pluie
        } else {
            scoreColor = lv_palette_main(LV_PALETTE_RED);         // Tempête
        }
        lv_obj_set_style_bg_color(ui_previsionScoreBar, scoreColor, LV_PART_INDICATOR);
    }

    if (ui_previsionScoreLabel) {
        snprintf(buf, sizeof(buf), "Confiance: %d%%", forecast.confidence);
        lv_label_set_text(ui_previsionScoreLabel, buf);
    }

    // ════════════════════════════════════════════════
    // TENDANCE BAROMÉTRIQUE - Icône + Texte dynamique
    // ════════════════════════════════════════════════
    if (ui_trendIconImg && ui_trendLabel) {
        const lv_img_dsc_t* trendIcon;
        const char* trendText;
        lv_color_t trendColor;

        switch (forecast.trend) {
            case TREND_RISING_FAST:
                trendIcon = &ui_img_soleil_png;
                trendText = "↑↑ Amelioration rapide";
                trendColor = lv_palette_main(LV_PALETTE_GREEN);
                break;
                
            case TREND_RISING_SLOW:
                trendIcon = &ui_img_meteo_11_png;
                trendText = "↑ En amelioration";
                trendColor = lv_palette_main(LV_PALETTE_LIGHT_GREEN);
                break;
                
            case TREND_STABLE:
                trendIcon = &ui_img_vent_png;
                trendText = "→ Temps stable";
                trendColor = lv_palette_main(LV_PALETTE_CYAN);
                break;
                
            case TREND_FALLING_SLOW:
                trendIcon = &ui_img_meteo_11_png;
                trendText = "↓ Se degrade";
                trendColor = lv_palette_main(LV_PALETTE_ORANGE);
                break;
                
            case TREND_FALLING_FAST:
                trendIcon = &ui_img_meteo_20_png;
                trendText = "↓↓ Degradation rapide";
                trendColor = lv_palette_main(LV_PALETTE_RED);
                break;
                
            default:
                trendIcon = &ui_img_meteo_1_png;
                trendText = "? Analyse...";
                trendColor = lv_color_white();
        }

        lv_img_set_src(ui_trendIconImg, trendIcon);
        lv_label_set_text(ui_trendLabel, trendText);
        lv_obj_set_style_text_color(ui_trendLabel, trendColor, LV_PART_MAIN);
    }

    // ════════════════════════════════════════════════
    // VARIATIONS DE PRESSION (données réelles)
    // ════════════════════════════════════════════════
    if (ui_delta3hLabel) {
        snprintf(buf, sizeof(buf), "3h: %+.1f hPa", forecast.delta_pressure_3h);
        lv_label_set_text(ui_delta3hLabel, buf);
        
        // Couleur selon variation
        lv_color_t deltaColor = (forecast.delta_pressure_3h > 0) 
            ? lv_palette_main(LV_PALETTE_GREEN)
            : lv_palette_main(LV_PALETTE_ORANGE);
        lv_obj_set_style_text_color(ui_delta3hLabel, deltaColor, LV_PART_MAIN);
    }

    if (ui_delta1hLabel) {
        snprintf(buf, sizeof(buf), "1h: %+.1f", forecast.delta_pressure_1h);
        lv_label_set_text(ui_delta1hLabel, buf);
    }

    // ════════════════════════════════════════════════
    // PANNEAU DÉTAILS - Confiance et historique
    // ════════════════════════════════════════════════
    if (ui_confidenceLabel) {
        snprintf(buf, sizeof(buf), "Fiable: %d%%", forecast.confidence);
        lv_label_set_text(ui_confidenceLabel, buf);
        
        lv_color_t confColor;
        if (forecast.confidence >= 80) {
            confColor = lv_palette_main(LV_PALETTE_GREEN);
        } else if (forecast.confidence >= 60) {
            confColor = lv_palette_main(LV_PALETTE_LIGHT_GREEN);
        } else if (forecast.confidence >= 40) {
            confColor = lv_palette_main(LV_PALETTE_ORANGE);
        } else {
            confColor = lv_palette_main(LV_PALETTE_RED);
        }
        lv_obj_set_style_text_color(ui_confidenceLabel, confColor, LV_PART_MAIN);
    }

    if (ui_historyLabel) {
        uint16_t count = engine.getHistoryCount();
        snprintf(buf, sizeof(buf), "%d/36 pts", count);
        lv_label_set_text(ui_historyLabel, buf);
        
        // Couleur selon quantité de données
        lv_color_t histColor = (count >= 30) 
            ? lv_palette_main(LV_PALETTE_GREEN)
            : lv_palette_main(LV_PALETTE_ORANGE);
        lv_obj_set_style_text_color(ui_historyLabel, histColor, LV_PART_MAIN);
    }
}
