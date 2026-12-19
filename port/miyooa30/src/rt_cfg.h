#ifndef A30_RT_CFG_COMPAT_H
#define A30_RT_CFG_COMPAT_H
#include "a30.h"
#define rt_config_bool(s, k) jsr_config_bool((s), (k), 1)
#define rt_config_int(s, k) jsr_config_int((s), (k), 0)
#define rt_config_float(s, k) jsr_config_float((s), (k), 0.0f)
#define rt_config_get(s, k) jsr_config_text((s), (k), NULL)
#define rt_config_value(s, k) jsr_config_int((s), (k), 0)
#endif
