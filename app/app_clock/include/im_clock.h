#ifndef IM_CLOCK_H
#define IM_CLOCK_H

#include <time.h>

#include "lvgl.h"

/**
 * @brief Start the alarm scheduler and playback worker.
 * @pre LVGL and the shared fonts are ready.
 */
void im_clock_init(void);

/**
 * @brief Read the next scheduled occurrence without changing the alarm schedule.
 * @param[in] now Current local calendar time.
 * @param[out] hour Hour of the next occurrence (0-23).
 * @param[out] minute Minute of the next occurrence (0-59).
 * @param[out] days_away Calendar days until the occurrence; zero means today.
 * @return True if an occurrence was found. Otherwise, the outputs are unchanged.
 */
bool im_clock_next_alarm(const struct tm *now, unsigned int *hour,
                         unsigned int *minute, unsigned int *days_away);

/**
 * @brief Create the Clock shortcut using a font symbol instead of an image resource.
 * @param[in] parent LVGL container for the shortcut.
 */
void im_clock_home_icon_create(lv_obj_t *parent);

/**
 * @brief Create the Clock page from the home page dispatcher.
 * @param[in] page_id Page identifier used by the dispatcher.
 */
void im_clock_create_page(int page_id);

#endif
