#ifndef UI_WEATHER_TIME_H
#define UI_WEATHER_TIME_H

#include "lvgl.h"

/** @brief Start the background weather service and connect its updates to the UI. */
void weather_time_background_start(void);

/**
 * @brief Create the portrait home card for local time and weather.
 * @param[in] parent LVGL container for the card.
 * @param[in] height Card height in LVGL coordinates.
 * @return The created card.
 */
lv_obj_t *ui_weather_time_home_card_create(lv_obj_t *parent, lv_coord_t height);

/**
 * @brief Create the landscape home card for local time and weather.
 * @param[in] parent LVGL container for the card.
 * @param[in] width Card width in LVGL coordinates.
 * @param[in] height Card height in LVGL coordinates.
 * @return The created card.
 */
lv_obj_t *ui_weather_time_panel_card_create(lv_obj_t *parent, lv_coord_t width, lv_coord_t height);

/**
 * @brief Create the Weather and Time page using the configured layout.
 * @param[in] page_id Page identifier used by the dispatcher.
 */
void ui_weather_time_create_page(int page_id);

#endif
