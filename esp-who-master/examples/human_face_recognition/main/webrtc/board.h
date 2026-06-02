#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize audio codec (ES8311 mic + speaker) only.
 *  Does NOT touch camera or LCD. */
void init_board(void);

#ifdef __cplusplus
}
#endif
