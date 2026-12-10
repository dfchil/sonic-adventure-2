/* AICAflow's software sound chip, which the layer's PC checks read back.
 * AICAflow's host platform (its driver/host/src/platform.c) defines
 * afx_host_debug_chip, and no header of AICAflow's declares it */
#ifndef ENGINE_DC_AICAFLOW_TEST_HOST_CHIP_H
#define ENGINE_DC_AICAFLOW_TEST_HOST_CHIP_H

#include <aica.h>

aica_t *afx_host_debug_chip(void);

#endif
