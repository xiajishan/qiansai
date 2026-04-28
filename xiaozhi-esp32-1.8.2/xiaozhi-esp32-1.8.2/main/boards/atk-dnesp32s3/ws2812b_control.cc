#include "ws2812b_control.h"
#include "mcp_server.h"
#include <esp_log.h>

#define TAG "Ws2812bControl"

int Ws2812bControl::LevelToBrightness(int level) const {
    if (level < 0) level = 0;
    if (level > 8) level = 8;
    return (1 << level) - 1;
}

StripColor Ws2812bControl::RGBToColor(int red, int green, int blue) {
    if (red < 0) red = 0;
    if (red > 255) red = 255;
    if (green < 0) green = 0;
    if (green > 255) green = 255;
    if (blue < 0) blue = 0;
    if (blue > 255) blue = 255;
    return {static_cast<uint8_t>(red), static_cast<uint8_t>(green), static_cast<uint8_t>(blue)};
}

Ws2812bControl::Ws2812bControl(gpio_num_t gpio, uint8_t led_count)
    : brightness_level_(4), alert_active_(false) {
    
    led_strip_ = new CircularStrip(gpio, led_count);
    led_strip_->SetBrightness(LevelToBrightness(brightness_level_), 4);

    auto& server = McpServer::GetInstance();

    server.AddTool("彩灯.获取亮度", "获取彩灯当前亮度等级 (0-8)",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "获取彩灯亮度: %d", brightness_level_);
                       return brightness_level_;
                   });

    server.AddTool("彩灯.设置亮度", "设置彩灯亮度等级 (0-8, 0为关闭)",
                   PropertyList({
                       Property("亮度", kPropertyTypeInteger, 0, 8)
                   }), [this](const PropertyList& properties) {
                       int level = properties["亮度"].value<int>();
                       brightness_level_ = level;
                       led_strip_->SetBrightness(LevelToBrightness(brightness_level_), 4);
                       ESP_LOGI(TAG, "设置彩灯亮度为: %d", level);
                       return true;
                   });

    server.AddTool("彩灯.设置全部颜色", "设置所有彩灯的颜色",
                   PropertyList({
                       Property("红", kPropertyTypeInteger, 0, 255),
                       Property("绿", kPropertyTypeInteger, 0, 255),
                       Property("蓝", kPropertyTypeInteger, 0, 255)
                   }), [this](const PropertyList& properties) {
                       int red = properties["红"].value<int>();
                       int green = properties["绿"].value<int>();
                       int blue = properties["蓝"].value<int>();
                       ESP_LOGI(TAG, "设置全部彩灯颜色: R=%d, G=%d, B=%d", red, green, blue);
                       led_strip_->SetAllColor(RGBToColor(red, green, blue));
                       return true;
                   });

    server.AddTool("彩灯.设置单个颜色", "设置指定位置彩灯的颜色",
                   PropertyList({
                       Property("位置", kPropertyTypeInteger, 0, 7),
                       Property("红", kPropertyTypeInteger, 0, 255),
                       Property("绿", kPropertyTypeInteger, 0, 255),
                       Property("蓝", kPropertyTypeInteger, 0, 255)
                   }), [this](const PropertyList& properties) {
                       int index = properties["位置"].value<int>();
                       int red = properties["红"].value<int>();
                       int green = properties["绿"].value<int>();
                       int blue = properties["蓝"].value<int>();
                       ESP_LOGI(TAG, "设置彩灯[%d]颜色: R=%d, G=%d, B=%d", index, red, green, blue);
                       led_strip_->SetSingleColor(index, RGBToColor(red, green, blue));
                       return true;
                   });

    server.AddTool("彩灯.闪烁", "彩灯闪烁效果",
                   PropertyList({
                       Property("红", kPropertyTypeInteger, 0, 255),
                       Property("绿", kPropertyTypeInteger, 0, 255),
                       Property("蓝", kPropertyTypeInteger, 0, 255),
                       Property("间隔", kPropertyTypeInteger, 50, 1000)
                   }), [this](const PropertyList& properties) {
                       int red = properties["红"].value<int>();
                       int green = properties["绿"].value<int>();
                       int blue = properties["蓝"].value<int>();
                       int interval = properties["间隔"].value<int>();
                       ESP_LOGI(TAG, "彩灯闪烁: R=%d, G=%d, B=%d, 间隔=%dms", red, green, blue, interval);
                       led_strip_->Blink(RGBToColor(red, green, blue), interval);
                       return true;
                   });

    server.AddTool("彩灯.跑马灯", "彩灯跑马灯效果",
                   PropertyList({
                       Property("红", kPropertyTypeInteger, 0, 255),
                       Property("绿", kPropertyTypeInteger, 0, 255),
                       Property("蓝", kPropertyTypeInteger, 0, 255),
                       Property("长度", kPropertyTypeInteger, 1, 8),
                       Property("间隔", kPropertyTypeInteger, 50, 500)
                   }), [this](const PropertyList& properties) {
                       int red = properties["红"].value<int>();
                       int green = properties["绿"].value<int>();
                       int blue = properties["蓝"].value<int>();
                       int length = properties["长度"].value<int>();
                       int interval = properties["间隔"].value<int>();
                       ESP_LOGI(TAG, "彩灯跑马灯: R=%d, G=%d, B=%d, 长度=%d, 间隔=%dms", 
                                red, green, blue, length, interval);
                       StripColor low = {4, 4, 4};
                       StripColor high = RGBToColor(red, green, blue);
                       led_strip_->Scroll(low, high, length, interval);
                       return true;
                   });

    server.AddTool("彩灯.呼吸灯", "彩灯呼吸灯效果",
                   PropertyList({
                       Property("红", kPropertyTypeInteger, 0, 255),
                       Property("绿", kPropertyTypeInteger, 0, 255),
                       Property("蓝", kPropertyTypeInteger, 0, 255),
                       Property("间隔", kPropertyTypeInteger, 100, 2000)
                   }), [this](const PropertyList& properties) {
                       int red = properties["红"].value<int>();
                       int green = properties["绿"].value<int>();
                       int blue = properties["蓝"].value<int>();
                       int interval = properties["间隔"].value<int>();
                       ESP_LOGI(TAG, "彩灯呼吸灯: R=%d, G=%d, B=%d, 间隔=%dms", red, green, blue, interval);
                       StripColor low = {4, 4, 4};
                       StripColor high = RGBToColor(red, green, blue);
                       led_strip_->Breathe(low, high, interval);
                       return true;
                   });

    server.AddTool("彩灯.关闭", "关闭所有彩灯",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "关闭彩灯");
                       led_strip_->SetAllColor({0, 0, 0});
                       return true;
                   });

    ESP_LOGI(TAG, "WS2812B 彩灯控制初始化完成");
}

Ws2812bControl::~Ws2812bControl() {
    if (led_strip_ != nullptr) {
        delete led_strip_;
    }
}

void Ws2812bControl::StartAlertBlink() {
    if (alert_active_) return;
    alert_active_ = true;
    ESP_LOGI(TAG, "警报红色闪烁开始");
    led_strip_->Blink({255, 0, 0}, 300);
}

void Ws2812bControl::StopAlertBlink() {
    if (!alert_active_) return;
    alert_active_ = false;
    ESP_LOGI(TAG, "警报红色闪烁停止");
    led_strip_->SetAllColor({0, 0, 0});
    led_strip_->OnStateChanged();
}
