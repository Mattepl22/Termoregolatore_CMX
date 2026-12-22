#ifndef UTILITIES_H
#define UTILITIES_H

#include "stm32f4xx_hal.h"
#include <stdint.h>

typedef enum
{
    NOT_READY,
    READY
} filter_states_t;

typedef struct
{
    uint32_t last_upd;
    uint32_t filter_ms;
} filter_t;

void filter_init(filter_t *f, uint32_t filter_ms);
filter_states_t filter_state(filter_t *f);

#endif