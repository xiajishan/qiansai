/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* ── 协议格式：TYPE:KEY=VALUE（换行分隔） ── */

/* 帧类型 */
#define PTYPE_CMD   "CMD"
#define PTYPE_DATA  "DATA"

/* 命令 KEY（ESP32-P4 → ESP32-S3） */
#define PCMD_FLOOR  "FLOOR"
#define PCMD_ALARM  "ALARM"
#define PCMD_FAN    "FAN"
#define PCMD_LIGHT  "LIGHT"

/* 数据 KEY（ESP32-S3 → ESP32-P4） */
#define PDATA_TEMP  "TEMP"
#define PDATA_HUM   "HUM"
#define PDATA_GAS   "GAS"
#define PDATA_FLOOR "FLOOR"

#ifdef __cplusplus
}
#endif
