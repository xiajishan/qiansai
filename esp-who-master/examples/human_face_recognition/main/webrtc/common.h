#pragma once

#include <cstdint>

#include "settings.h"
#include "network.h"
#include "sys_state.h"

#ifdef __cplusplus
extern "C" {
#endif

void init_board(void);
int start_webrtc(char *url);
void query_webrtc(void);
int stop_webrtc(void);

#ifdef __cplusplus
}
#endif
