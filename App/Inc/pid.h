#ifndef PID_H
#define PID_H

#include <stdint.h>
#include <stdbool.h>

#define AUTO_MODE           1
#define MAN_MODE            0

#define DIRECT              AUTO_MODE
#define REVERSE             MAN_MODE
typedef enum
{
    IDLE,
    SAMPLE_TIM_ERROR,
    OUTPUT_ERROR_VAL,
    INVALID_CONST_VAL,
    WRONG_MODE
} pid_state_t;

typedef struct
{
    float setpoint;
    float kp;
    float ki;
    float kd;
    uint32_t sample_time_ms;
    float out_min;
    float out_max;
} pid_param_t;

typedef struct
{
    float i_term;
    float last_in;
} pid_calc_t;

typedef struct
{
    float sp_ramp;
    float g_min;
} pid_ramp_t;

typedef struct
{
    pid_param_t pid_param;
    pid_calc_t pid_calc;
    pid_state_t pid_state;
    pid_ramp_t pid_ramp;
    uint32_t lastTime;
    float input;
    float output;
    bool mode;
    bool first_start;
    bool direction;
} pid_t;

// Init
pid_state_t pid_init(pid_t *p, float sp, float ramp_g_min, float kp, float ki, float kd, uint32_t sample_time_ms, bool direction);
void pid_set_init_ramp_val(pid_t *p, float value);

// Update functions
void pid_upd_kp(pid_t *p, float kp);
void pid_upd_ki(pid_t *p, float ki);
void pid_upd_kd(pid_t *p, float kd);
void pid_upd_input(pid_t *p, float value);

pid_state_t pid_upd_sample_time(pid_t *p, uint32_t sample_time_ms);
pid_state_t pid_set_output_range(pid_t *p, float out_min, float out_max);
void pid_set_mode(pid_t *p, bool mode);
pid_state_t pid_set_output(pid_t *p, float value);
bool pid_get_first_start(pid_t *p);
void pid_set_first_start(pid_t *p, bool state);

// Compute
void pid_compute(pid_t *p);

// Get functions
float pid_get_output(pid_t *p);


#endif