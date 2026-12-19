#ifndef JSR_SETUP_UI_H
#define JSR_SETUP_UI_H
#include <stdint.h>

#define JSR_UI_W 640
#define JSR_UI_H 480

typedef struct {
    uint32_t *pixels;
    uint32_t *background;
    uint32_t *logo;
    int logo_w, logo_h;
} JsrSetupUi;

int jsr_ui_init(JsrSetupUi *ui);
void jsr_ui_free(JsrSetupUi *ui);
void jsr_ui_reset(JsrSetupUi *ui);
void jsr_ui_clear(JsrSetupUi *ui, uint32_t color);
void jsr_ui_rect(JsrSetupUi *ui, int x, int y, int w, int h, uint32_t color);
void jsr_ui_frame(JsrSetupUi *ui, int x, int y, int w, int h, int t, uint32_t color);
void jsr_ui_text(JsrSetupUi *ui, int x, int y, int scale, uint32_t color, const char *text);
int jsr_ui_text_width(const char *text, int scale);
void jsr_ui_text_center(JsrSetupUi *ui, int y, int scale, uint32_t color, const char *text);
void jsr_ui_logo(JsrSetupUi *ui, int x, int y, int width);
void jsr_ui_progress(JsrSetupUi *ui, int x, int y, int w, int h, unsigned percent);

static inline uint32_t jsr_rgba(unsigned r, unsigned g, unsigned b, unsigned a) {
    return (r & 255u) | ((g & 255u) << 8) | ((b & 255u) << 16) | ((a & 255u) << 24);
}
#endif
