/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "cjk_font.h"

#if __has_include("cjk_22.c")
/*
 * 使用 LVGL 在线字体转换器生成的位图字体
 *   https://lvgl.io/tools/fontconverter
 *
 * 生成参数：
 *   Name:  cjk_22
 *   Size:  22
 *   Bpp:   2 bit-per-pixel
 *   Range: 电梯控制设备传感器楼层报警风扇灯光温度湿度气体℃%0123456789.--: 数据
 *   Format: LVGL v9
 *
 * 下载 .c 文件后，放到此目录并改名为 cjk_22.c 即可。
 */
extern const lv_font_t cjk_22;

const lv_font_t *cjk_font_22(void)
{
    return &cjk_22;
}

#else
/*
 * 回退：cjk_22.c 未提供时使用 Montserrat（中文将显示为方块）
 */
const lv_font_t *cjk_font_22(void)
{
    return &lv_font_montserrat_22;
}
#endif
