#include "ui_call.hpp"
#include "ui_colors.hpp"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include <cstdio>

namespace ui {

UICallScreen::UICallScreen()
    : m_screen(nullptr), m_title(nullptr), m_room_label(nullptr),
      m_status_label(nullptr), m_duration_label(nullptr),
      m_ring_btn(nullptr), m_timer(nullptr), m_start_time(0),
      m_ring_sent(false)
{}

void UICallScreen::show(const char *room_id)
{
    if (m_screen) cleanup();

    bsp_display_lock(0);
    m_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(m_screen, UI_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_screen, LV_OPA_COVER, LV_PART_MAIN);

    m_title = lv_label_create(m_screen);
    lv_label_set_text(m_title, "CALL IN PROGRESS");
    lv_obj_set_style_text_color(m_title, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_title, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_align(m_title, LV_ALIGN_TOP_MID, 0, 40);

    // Room ID card
    lv_obj_t *card = lv_obj_create(m_screen);
    lv_obj_set_size(card, 500, 80);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 130);
    lv_obj_set_style_bg_color(card, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 12, LV_PART_MAIN);

    lv_obj_t *room_title = lv_label_create(card);
    lv_label_set_text(room_title, "Room");
    lv_obj_set_style_text_color(room_title, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(room_title, UI_FONT_SMALL, LV_PART_MAIN);
    lv_obj_align(room_title, LV_ALIGN_TOP_MID, 0, 6);

    char buf[64];
    snprintf(buf, sizeof(buf), "%s", room_id);
    m_room_label = lv_label_create(card);
    lv_label_set_text(m_room_label, buf);
    lv_obj_set_style_text_color(m_room_label, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_room_label, UI_FONT_MED, LV_PART_MAIN);
    lv_obj_align(m_room_label, LV_ALIGN_CENTER, 0, 8);

    // --- RING button (big, center) ---
    m_ring_btn = lv_button_create(m_screen);
    lv_obj_set_size(m_ring_btn, 200, 120);
    lv_obj_align(m_ring_btn, LV_ALIGN_CENTER, 0, 40);
    lv_obj_set_style_bg_color(m_ring_btn, lv_color_hex(0x004466), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_ring_btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_ring_btn, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_ring_btn, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_radius(m_ring_btn, 16, LV_PART_MAIN);

    lv_obj_t *ring_icon = lv_label_create(m_ring_btn);
    lv_label_set_text(ring_icon, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_color(ring_icon, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(ring_icon, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_align(ring_icon, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t *ring_label = lv_label_create(m_ring_btn);
    lv_label_set_text(ring_label, "RING");
    lv_obj_set_style_text_color(ring_label, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(ring_label, UI_FONT_MED, LV_PART_MAIN);
    lv_obj_align(ring_label, LV_ALIGN_BOTTOM_MID, 0, -10);

    lv_obj_add_event_cb(m_ring_btn, ringBtnHandler, LV_EVENT_CLICKED, this);

    // Status
    m_status_label = lv_label_create(m_screen);
    lv_label_set_text(m_status_label, "Press RING to notify center");
    lv_obj_set_style_text_color(m_status_label, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_status_label, UI_FONT_MED, LV_PART_MAIN);
    lv_obj_align(m_status_label, LV_ALIGN_BOTTOM_MID, 0, -120);

    // Duration (hidden initially)
    m_duration_label = lv_label_create(m_screen);
    lv_label_set_text(m_duration_label, "00:00");
    lv_obj_set_style_text_color(m_duration_label, UI_TEXT_MAIN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_duration_label, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_align(m_duration_label, LV_ALIGN_BOTTOM_MID, 0, -70);

    // Back button (END CALL)
    lv_obj_t *end_btn = lv_button_create(m_screen);
    lv_obj_set_size(end_btn, 160, 44);
    lv_obj_align(end_btn, LV_ALIGN_TOP_LEFT, 20, 20);
    lv_obj_set_style_bg_color(end_btn, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(end_btn, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_border_width(end_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(end_btn, UI_RED, LV_PART_MAIN);
    lv_obj_set_style_radius(end_btn, 8, LV_PART_MAIN);

    lv_obj_t *end_label = lv_label_create(end_btn);
    lv_label_set_text(end_label, LV_SYMBOL_CLOSE " END CALL");
    lv_obj_set_style_text_color(end_label, UI_RED, LV_PART_MAIN);
    lv_obj_set_style_text_font(end_label, UI_FONT_SMALL, LV_PART_MAIN);
    lv_obj_center(end_label);

    lv_obj_add_event_cb(end_btn, endBtnHandler, LV_EVENT_CLICKED, this);

    m_start_time = lv_tick_get();
    m_timer = lv_timer_create(timerCb, 1000, this);
    m_ring_sent = false;
    bsp_display_unlock();
}

void UICallScreen::setStatus(int status)
{
    if (!m_status_label) return;
    bsp_display_lock(0);
    switch (status) {
    case 0:
        lv_label_set_text(m_status_label, "Waiting for center...");
        lv_obj_set_style_text_color(m_status_label, UI_TEXT_DARK, LV_PART_MAIN);
        break;
    case 1:
        lv_label_set_text(m_status_label, "Connected");
        lv_obj_set_style_text_color(m_status_label, lv_color_hex(0x00ff88), LV_PART_MAIN);
        if (m_ring_btn) { lv_obj_add_flag(m_ring_btn, LV_OBJ_FLAG_HIDDEN); }
        break;
    case 2:
        lv_label_set_text(m_status_label, "Call ended by center");
        lv_obj_set_style_text_color(m_status_label, UI_RED, LV_PART_MAIN);
        break;
    }
    bsp_display_unlock();
}

void UICallScreen::cleanup()
{
    if (m_timer) { lv_timer_del(m_timer); m_timer = nullptr; }
    if (m_screen) { lv_obj_del(m_screen); m_screen = nullptr; }
    m_title = nullptr;
    m_room_label = nullptr;
    m_status_label = nullptr;
    m_duration_label = nullptr;
    m_ring_btn = nullptr;
}

void UICallScreen::timerCb(lv_timer_t *t)
{
    ((UICallScreen *)lv_timer_get_user_data(t))->updateDuration();
}

void UICallScreen::endBtnHandler(lv_event_t *e)
{
    auto *self = (UICallScreen *)lv_event_get_user_data(e);
    if (self->m_on_end) self->m_on_end();
}

void UICallScreen::ringBtnHandler(lv_event_t *e)
{
    auto *self = (UICallScreen *)lv_event_get_user_data(e);
    if (self->m_ring_sent) return;
    self->m_ring_sent = true;
    // Dim the button to show it was pressed
    lv_obj_set_style_bg_color(self->m_ring_btn, lv_color_hex(0x003344), LV_PART_MAIN);
    lv_obj_set_style_border_color(self->m_ring_btn, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_add_state(self->m_ring_btn, LV_STATE_DISABLED);
    if (self->m_on_ring) self->m_on_ring();
    lv_label_set_text(self->m_status_label, "Waiting for center...");
}

void UICallScreen::updateDuration()
{
    if (!m_duration_label) return;
    uint32_t elapsed = (lv_tick_get() - m_start_time) / 1000;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02lu:%02lu", elapsed / 60, elapsed % 60);
    lv_label_set_text(m_duration_label, buf);
}

} // namespace ui
