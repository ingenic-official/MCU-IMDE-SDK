#ifndef UI_FACE_HMI_H
#define UI_FACE_HMI_H

/**
 * @brief Single registration entry for the UI-side (service -> UI) HMI handlers of the
 *        face APP, called from create_video_page()
 * @return 0 on success, -1 on failure
 */
int im_ui_face_hmi_register(void);

#endif /* UI_FACE_HMI_H */
