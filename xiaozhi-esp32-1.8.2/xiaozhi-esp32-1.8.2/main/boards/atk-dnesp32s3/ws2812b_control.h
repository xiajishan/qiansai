#ifndef WS2812B_CONTROL_H
#define WS2812B_CONTROL_H

#include "led/circular_strip.h"

class Ws2812bControl {
private:
    CircularStrip* led_strip_;
    int brightness_level_;
    bool alert_active_;

    int LevelToBrightness(int level) const;
    StripColor RGBToColor(int red, int green, int blue);

public:
    explicit Ws2812bControl(gpio_num_t gpio, uint8_t led_count);
    virtual ~Ws2812bControl();

    void StartAlertBlink();
    void StopAlertBlink();
};

#endif // WS2812B_CONTROL_H
