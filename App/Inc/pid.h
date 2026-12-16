#ifndef PID_H
#define PID_H

#include <stdint.h>

typedef enum
{
    IDLE,
    SAMPLE_TIM_ERROR
} pid_state_t;

typedef struct
{
    float setpoint;
    float kp;
    float ki;
    float kd;
    uint32_t sample_time_ms;
} pid_param_t;

typedef struct
{
    float summ_err;
    float last_in;
} pid_calc_t;

typedef struct
{
    pid_param_t pid_param;
    pid_calc_t pid_calc;
    pid_state_t pid_state;
    uint32_t lastTime;
    float input;
    float output;
} pid_t;

// Init
pid_state_t pid_init(pid_t *p, float sp, float kp, float ki, float kd, uint32_t sample_time_ms);

// Update functions
void pid_upd_kp(pid_t *p, float kp);
void pid_upd_ki(pid_t *p, float ki);
void pid_upd_kd(pid_t *p, float kd);
pid_state_t pid_upd_sample_time(pid_t *p, uint32_t sample_time_ms);

// Compute
float pid_compute(pid_t *p);


#endif