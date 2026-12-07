/* the KOS calls of AICAflow's console checks, over the layer under test */
#ifndef FAKE_KOS_H
#define FAKE_KOS_H
#include <platform_shim.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define g2_read_32(address) afx_host_g2_read_32(address)
#define timer_ms_gettime64() afx_host_timer_ms_gettime64()
#define timer_us_gettime64() (afx_host_timer_ms_gettime64() * 1000U)
#define thd_sleep(milliseconds) afx_host_thd_sleep(milliseconds)
#define thd_pass() afx_host_thd_pass()

#endif
