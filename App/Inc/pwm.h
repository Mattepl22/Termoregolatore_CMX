#ifndef PWM_H
#define PWM_H

#include "stdio.h"
#include "stdbool.h"
#include "stm32f4xx_hal.h"

#define PWM_OUT_SET             1
#define PWM_OUT_RESET           0

typedef struct
{
    uint8_t duty;           /* Duty cycle */
    uint8_t new_duty;       /* Nuovo duty cycle */
    uint32_t tim_arr;       /* Massimo numero di tick a cui può arrivare il timer */
} Pwm_t;

void pwm_init(volatile Pwm_t *p, uint32_t tim_arr);

void pwm_set_new_duty(volatile Pwm_t *p, uint8_t new_duty);
void pwm_update_duty(volatile Pwm_t *p);

bool pwm_out_ctrl(volatile Pwm_t *p, uint32_t tim_cnt);

#endif