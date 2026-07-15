SET(SOURCES ui_loadingscreen.c
    ui_homeScreen.c
    ui_configurationScreen.c
    ui_alertScreen.c
    ui_parametrescreen.c
    ui_chartscreen.c
    ui.c
    ui_comp_hook.c
    ui_helpers.c
    ui_img_meteo_1_png.c
    ui_img_373312901.c
    ui_img_628421113.c
    ui_img_soleil_png.c
    ui_img_humidite_png.c
    ui_img_thermometre_png.c
    ui_img_vent_png.c
    ui_img_lux_png.c
    ui_img_engrenage_png.c
    ui_img_1166671637.c
    ui_img_supprimer_png.c
    ui_img_verifier_png.c
    ui_img_meteo_11_png.c
    ui_img_meteo_20_png.c)

add_library(ui ${SOURCES})
