#include "utilities.h"
#include "stm32f4xx.h"
#include "stm32f4xx_hal.h"

void filter_init(filter_t *f, uint32_t filter_ms)
{
    f->last_upd = HAL_GetTick();
    f->filter_ms = filter_ms;
}

filter_states_t filter_state(filter_t *f)
{
    if (HAL_GetTick() - f->last_upd > f->filter_ms)
    {
        f->last_upd = HAL_GetTick();
        return ENABLE;
    }

    return DISABLE;
}