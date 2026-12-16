#include "pid.h"

#include "stm32f4xx_hal.h"

#define MS_TO_S             1000.0f

/**********************************************************************************
 * @fn              - pid_init
 *
 * @brief           - Initialize pid
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - Value of the setpoint
 * @param[in]       - Value of kp parameter
 * @param[in]       - Value of ki parameter
 * @param[in]       - Value of kd parameter
 * @param[in]       - Desired sample time
 *
 * @return          - Initialization result
 *
 * @note            - none
 **********************************************************************************/
pid_state_t pid_init(pid_t *p, float sp, float kp, float ki, float kd, uint32_t sample_time_ms)
{
    if (sample_time_ms <= 0) return SAMPLE_TIM_ERROR;

    float sample_time_s = (float)sample_time_ms / MS_TO_S;

    // Params struct
    p->pid_param.setpoint = sp;
    p->pid_param.kp = kp;
    p->pid_param.ki = ki * sample_time_s;
    p->pid_param.kd = kd / sample_time_s;
    p->pid_param.sample_time_ms = sample_time_ms;

    // Errors struct
    p->pid_calc.last_in = 0;
    p->pid_calc.summ_err = 0;

    // State struct
    p->pid_state = IDLE;

    // Other stuct params
    p->lastTime = HAL_GetTick();
    p->input = 0.0;
    p->output = 0.0;

    return IDLE;
}

/*
   ================================================================================
                            Update functions
   ================================================================================
 */

/**********************************************************************************
 * @fn              - pid_upd_kp
 *
 * @brief           - Update Kp value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - New Kp value
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pid_upd_kp(pid_t *p, float kp)
{
    p->pid_param.kp = kp;
}

/**********************************************************************************
 * @fn              - pid_upd_ki
 *
 * @brief           - Update Ki value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - New Ki value
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pid_upd_ki(pid_t *p, float ki)
{
    float sample_time_s = (float)p->pid_param.sample_time_ms / MS_TO_S;
    p->pid_param.ki = ki * sample_time_s;
}

/**********************************************************************************
 * @fn              - pid_upd_kd
 *
 * @brief           - Update Kd value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - New Kd value
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pid_upd_kd(pid_t *p, float kd)
{
    float sample_time_s = (float)p->pid_param.sample_time_ms / MS_TO_S;
    p->pid_param.kd = kd * sample_time_s;
}

/**********************************************************************************
 * @fn              - pid_upd_sample_time
 *
 * @brief           - Update sample time value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - New sample time value
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - OK if the update goes well, SAMPLE_TIM_ERROR otherwise
 *
 * @note            - none
 **********************************************************************************/
pid_state_t pid_upd_sample_time(pid_t *p, uint32_t sample_time_ms)
{
    if (sample_time_ms <= 0) return SAMPLE_TIM_ERROR;

    float ratio = (float)sample_time_ms / (float) p->pid_param.sample_time_ms;

    p->pid_param.ki *= ratio;
    p->pid_param.kd /= ratio;
    p->pid_param.sample_time_ms = sample_time_ms;

    return IDLE;
}

/*
   ================================================================================
                            Compute
   ================================================================================
 */

 float pid_compute(pid_t *p)
 {
    uint32_t now = HAL_GetTick();

    if (now - p->lastTime > p->pid_param.sample_time_ms)
    {
        // Calcolo gli errori da usare poi nei calcoli
        float error = p->pid_param.setpoint - p->input;
        p->pid_calc.summ_err += error;
        float deriv_in = (error - p->pid_calc.last_in);

        // Calcolo l'output
        float p_value = p->pid_param.kp * error;
        float i_value = p->pid_param.ki * p->pid_calc.summ_err;
        float d_value = p->pid_param.kd * deriv_in;

        p->output = p_value + i_value + d_value;

        // Update dei valori da storicizzare
        p->pid_calc.last_in = deriv_in;
        p->lastTime = now;
    }

    return p->output;
 }