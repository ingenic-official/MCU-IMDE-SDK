#ifndef IM_TTS_UI_H
#define IM_TTS_UI_H

/*
 * TTS text-reader page: the only public entry point, called by the app_home router.
 * Page state, text tables, and widgets live in im_tts_ui.c and are not exposed to
 * other apps. Business interfaces are declared in im_tts_app.h.
 */
int im_tts_ui_create_page(int page_id);

#endif /* IM_TTS_UI_H */
