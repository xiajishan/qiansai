#include "ui_boot.hpp"
#include "ui_colors.hpp"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include <cstdio>

static const char *TAG = "UIBoot";

// Real 9th chip image (RGB565, 248x241)
extern const lv_image_dsc_t s_boot_logo;

namespace ui {

static const char *BOOT_LOGS[] = {
    "Init DSI Display @ 1024x600 60Hz ... OK",
    "Loading PPA Hardware Accelerator ... OK",
    "Verify Security Core ... PASS",
    "Read Env Sensors: Temp/Hum/Gas ... OK",
    "Booting Cyber-UI System ...",
};

// ============ Animation timeline ============
enum : uint32_t {
    TIME_CHIP_FADEIN  = 0,
    TIME_TYPEWRITER   = 2000,
    TIME_SLOGAN_EN    = 3000,
    TIME_LOGS_START   = 3800,
    TIME_LOG_INTERVAL = 250,
    TIME_FADE_OUT     = 6000,
    TIME_COMPLETE     = 6700,
};

static void anim_opa_cb(void *obj, int32_t v) {
    lv_obj_set_style_opa((lv_obj_t *)obj, v, LV_PART_MAIN);
}
static void anim_width_cb(void *obj, int32_t v) {
    lv_obj_set_width((lv_obj_t *)obj, v);
}

UIBootScreen::UIBootScreen(std::function<void()> on_complete)
    : m_screen(nullptr), m_chip_image(nullptr),
      m_typewriter_container(nullptr), m_typewriter_label(nullptr),
      m_slogan_en(nullptr), m_log_label(nullptr), m_progress_bar(nullptr),
      m_anim_timer(nullptr), m_anim_step(0), m_log_index(0), m_start_time(0),
      m_on_complete(on_complete)
{
    m_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(m_screen, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_screen, 0, LV_PART_MAIN);
    lv_obj_set_size(m_screen, 1024, 600);

    // Layout: logo image centered at top, text below, terminal at bottom
    int logo_x = (1024 - 644) / 2;  // center 644px wide logo
    int logo_y = 40;
    createChipImage(logo_x, logo_y);
    createTypewriterText(logo_x, logo_y + 130);
    createTerminalArea(60, 380, 904);
}

void UIBootScreen::createChipImage(int x, int y)
{
    m_chip_image = lv_image_create(m_screen);
    lv_image_set_src(m_chip_image, &s_boot_logo);
    lv_obj_set_pos(m_chip_image, x, y);
    lv_obj_set_style_opa(m_chip_image, LV_OPA_0, LV_PART_MAIN); // start hidden, fade in
}

void UIBootScreen::createTypewriterText(int x, int y)
{
    const char *text = "AI for Design & Design for AI!";

    m_typewriter_container = lv_obj_create(m_screen);
    lv_obj_set_style_bg_opa(m_typewriter_container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_typewriter_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_typewriter_container, 0, LV_PART_MAIN);
    lv_obj_clear_flag(m_typewriter_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(m_typewriter_container, x, y);
    lv_obj_set_height(m_typewriter_container, 50);
    lv_obj_set_width(m_typewriter_container, 0);

    m_typewriter_label = lv_label_create(m_typewriter_container);
    lv_label_set_text(m_typewriter_label, text);
    lv_obj_set_style_text_color(m_typewriter_label, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(m_typewriter_label, UI_FONT_LARGE, LV_PART_MAIN);

    m_slogan_en = lv_label_create(m_screen);
    lv_label_set_text(m_slogan_en, "Powered by ESP32-P4");
    lv_obj_set_style_text_color(m_slogan_en, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_slogan_en, UI_FONT_MED, LV_PART_MAIN);
    lv_obj_set_style_opa(m_slogan_en, LV_OPA_0, LV_PART_MAIN);
    lv_obj_set_pos(m_slogan_en, x, y + 55);
}

void UIBootScreen::createTerminalArea(int x, int y, int w)
{
    m_log_label = lv_label_create(m_screen);
    lv_label_set_text(m_log_label, "");
    lv_obj_set_style_text_color(m_log_label, UI_TEXT_MAIN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_log_label, UI_FONT_SMALL, LV_PART_MAIN);
    lv_obj_set_width(m_log_label, w);
    lv_obj_set_pos(m_log_label, x, y);

    m_progress_bar = lv_bar_create(m_screen);
    lv_obj_set_size(m_progress_bar, w, 4);
    lv_obj_set_pos(m_progress_bar, x, y + 120);
    lv_bar_set_range(m_progress_bar, 0, 100);
    lv_bar_set_value(m_progress_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(m_progress_bar, UI_CYAN, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(m_progress_bar, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_radius(m_progress_bar, 2, LV_PART_MAIN);
}

void UIBootScreen::start()
{
    m_start_time = lv_tick_get();
    m_anim_timer = lv_timer_create(animTimerCb, 30, this);
    ESP_LOGI(TAG, "Boot animation started");
}

void UIBootScreen::animStep0()
{
    // Fade in the 9th chip image (800ms)
    ESP_LOGI(TAG, "Phase 0: chip image fade in");
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m_chip_image);
    lv_anim_set_exec_cb(&a, anim_opa_cb);
    lv_anim_set_values(&a, LV_OPA_0, LV_OPA_COVER);
    lv_anim_set_duration(&a, 800);
    lv_anim_start(&a);
}

void UIBootScreen::animStep1()
{
    ESP_LOGI(TAG, "Phase 1: typewriter");
    int32_t text_w = lv_obj_get_width(m_typewriter_label);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m_typewriter_container);
    lv_anim_set_exec_cb(&a, anim_width_cb);
    lv_anim_set_values(&a, 0, text_w + 10);
    lv_anim_set_duration(&a, 1200);
    lv_anim_start(&a);
}

void UIBootScreen::animStep2()
{
    ESP_LOGI(TAG, "Phase 2: EN slogan");
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m_slogan_en);
    lv_anim_set_exec_cb(&a, anim_opa_cb);
    lv_anim_set_values(&a, LV_OPA_0, LV_OPA_COVER);
    lv_anim_set_duration(&a, 800);
    lv_anim_start(&a);
}

void UIBootScreen::animStep3()
{
    if (m_log_index < 5) {
        ESP_LOGI(TAG, "Phase 3: log line %d", m_log_index);
        char buf[256];
        if (m_log_index == 0) {
            snprintf(buf, sizeof(buf), "[OK] %s", BOOT_LOGS[m_log_index]);
        } else {
            const char *prev = lv_label_get_text(m_log_label);
            snprintf(buf, sizeof(buf), "%s\n[OK] %s", prev, BOOT_LOGS[m_log_index]);
        }
        lv_label_set_text(m_log_label, buf);
        lv_bar_set_value(m_progress_bar, (m_log_index + 1) * 20, LV_ANIM_ON);
        m_log_index++;
    }
}

void UIBootScreen::animStep4()
{
    ESP_LOGI(TAG, "Phase 4: fade out");
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m_screen);
    lv_anim_set_exec_cb(&a, anim_opa_cb);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_0);
    lv_anim_set_duration(&a, 600);
    lv_anim_start(&a);
}

void UIBootScreen::animStep5()
{
    ESP_LOGI(TAG, "Phase 5: cleanup");
    lv_timer_del(m_anim_timer);
    m_anim_timer = nullptr;
    lv_obj_del(m_screen);
    m_screen = nullptr;
    if (m_on_complete) m_on_complete();
}

void UIBootScreen::animTimerCb(lv_timer_t *t)
{
    auto *self = (UIBootScreen *)lv_timer_get_user_data(t);
    uint32_t elapsed = lv_tick_get() - self->m_start_time;

    switch (self->m_anim_step) {
        case 0:
            if (elapsed >= TIME_CHIP_FADEIN) {
                self->animStep0(); self->m_anim_step++; }
            break;
        case 1:
            if (elapsed >= TIME_TYPEWRITER) {
                self->animStep1(); self->m_anim_step++; }
            break;
        case 2:
            if (elapsed >= TIME_SLOGAN_EN) {
                self->animStep2(); self->m_anim_step++; }
            break;
        case 3:
            if (elapsed >= TIME_LOGS_START) {
                self->animStep3(); self->m_anim_step++; }
            break;
        case 4: case 5: case 6: case 7:
            if (elapsed >= TIME_LOGS_START + (self->m_anim_step - 3) * TIME_LOG_INTERVAL) {
                self->animStep3(); self->m_anim_step++; }
            break;
        case 8:
            if (elapsed >= TIME_FADE_OUT) {
                self->animStep4(); self->m_anim_step++; }
            break;
        case 9:
            if (elapsed >= TIME_COMPLETE) {
                self->animStep5(); }
            break;
        default: break;
    }
}

} // namespace ui
