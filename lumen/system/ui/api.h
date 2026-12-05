#ifndef LUMEN_UI_H
#define LUMEN_UI_H
#include "../device.h"
extern unsigned char ui_pixels[WIDTH * HEIGHT];
void ui_init(void);
int ui_prepare_home(void);
void ui_refresh_launcher_after_seed(int packages_ready);
void ui_defer_document_loads(void);
void ui_loading(const char *message);
int ui_defer_app_frame(void);
int ui_slider_dragging(void);
void ui_draw(void);
void ui_feedback_draw(void);
int ui_feedback_active(void);
int ui_poll_interval(void);
int ui_input(const Input *input);
int ui_open(int index);
void ui_message(const char *message);
int ui_select_app(const char *id);
void ui_save(void);
void ui_close(void);
int ui_power_request(void);
void ui_power_screen(int restart);
int ui_full_refresh(void);
void ui_update_progress(int step,int percent,const char *version,const char *error);
#endif
