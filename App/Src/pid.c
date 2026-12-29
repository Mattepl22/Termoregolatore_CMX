#include "pid.h"

#include "stm32f4xx_hal.h"

#define MS_TO_S             1000.0f
#define MIN_TO_S            60.0f

 /**********************************************************************************
 * @fn                  - check_limit
 *
 * @brief               - Check the limit of a value
 *
 * @param[value]        - Pointer to the pid struct
 * @param[max_val]      - Maximum value limit
 * @param[min_val]      - Minimum value limit
 *
 * @return              - none
 *
 * @note                - none
 **********************************************************************************/
static void check_limit(float *value, const float max_val, const float min_val)
{
    if (*value > max_val) *value = max_val;
    else if (*value < min_val) *value = min_val;
}

 /**********************************************************************************
 * @fn                  - ramp_generator
 *
 * @brief               - Generate the ramp value
 *
 * @param[p]            - Pointer to the pid struct
 *
 * @return              - none
 *
 * @note                - none
 **********************************************************************************/
static void ramp_generator(pid_t *p)
{
    float g_sec = p->pid_ramp.g_min / MIN_TO_S;

    float sp_delta = p->pid_param.setpoint - p->pid_ramp.sp_ramp;
    
    if (sp_delta > 0)
        p->pid_ramp.sp_ramp += g_sec * ((float)p->pid_param.sample_time_ms / MS_TO_S);
    else
        p->pid_ramp.sp_ramp = p->pid_param.setpoint;
}

/*
   ================================================================================
                            Init function
   ================================================================================
 */

/**********************************************************************************
 * @fn                      - pid_init
 *
 * @brief                   - Initialize pid
 *
 * @param[p]                - Pointer to the pid struct
 * @param[sp]               - Value of the setpoint
 * @param[ramp_g_min]       - Degree per minute of the ramp
 * @param[kp]               - Value of kp parameter
 * @param[ki]               - Value of ki parameter
 * @param[kd]               - Value of kd parameter
 * @param[sample_time_ms]   - Desired sample time
 *
 * @return                  - Initialization result
 *
 * @note                    - none
 **********************************************************************************/
pid_state_t pid_init(pid_t *p, float sp, float ramp_g_min, float kp, float ki, float kd, uint32_t sample_time_ms, bool direction)
{
    if (kp < 0 || ki < 0 || kd < 0) return INVALID_CONST_VAL;
    if (sample_time_ms <= 0) return SAMPLE_TIM_ERROR;

    float sample_time_s = (float)sample_time_ms / MS_TO_S;

    // Params struct
    p->pid_param.setpoint = sp;
    p->pid_param.kp = kp;
    p->pid_param.ki = ki * sample_time_s;
    p->pid_param.kd = kd / sample_time_s;
    
    if (direction == REVERSE) 
    {
        p->pid_param.kp = (0 - p->pid_param.kp);
        p->pid_param.ki = (0 - p->pid_param.ki);
        p->pid_param.kd = (0 - p->pid_param.kd);
    }

    p->pid_param.sample_time_ms = sample_time_ms;
    p->pid_param.out_min = 0.0;
    p->pid_param.out_max = 100.0;

    // Errors struct
    p->pid_calc.last_in = 0;
    p->pid_calc.i_term = 0;

    // State struct
    p->pid_state = IDLE;

    // Ramp struct
    p->pid_ramp.g_min = ramp_g_min;

    // Other stuct params
    p->lastTime = HAL_GetTick();
    p->input = 0.0;
    p->output = 0.0;
    p->mode = MAN_MODE;
    p->direction = direction;
    p->first_start = true;

    return IDLE;
}

void pid_set_init_ramp_val(pid_t *p, float value)
{
    p->pid_ramp.sp_ramp = value;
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

/**********************************************************************************
 * @fn              - pid_upd_input
 *
 * @brief           - Update the input value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - New value
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pid_upd_input(pid_t *p, float value)
{
    p->input = value;
}

/**********************************************************************************
 * @fn              - pid_set_output_range
 *
 * @brief           - Set output limit value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - Min output value
 * @param[in]       - Max output value
 * @param[in]       - 
 *
 * @return          - OK if the update goes well, OUTPUT_ERROR_VAL otherwise
 *
 * @note            - none
 **********************************************************************************/
 pid_state_t pid_set_output_range(pid_t *p, float out_min, float out_max)
 {
    if (out_min >= out_max) return OUTPUT_ERROR_VAL;
    p->pid_param.out_min = out_min;
    p->pid_param.out_max = out_max;

    check_limit(&p->output, p->pid_param.out_max, p->pid_param.out_min);
    check_limit(&p->pid_calc.i_term, p->pid_param.out_max, p->pid_param.out_min);    
    
    return IDLE;
 }

 /**********************************************************************************
 * @fn              - pid_set_mode
 *
 * @brief           - Update pid mode
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - Mode of the pid
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
 void pid_set_mode(pid_t *p, bool mode)
 {
    bool new_mode = (mode == AUTO_MODE);
    if (new_mode && !p->mode)
    {
        p->pid_calc.last_in = p->input;
        p->pid_calc.i_term = p->output;
        check_limit(&p->pid_calc.i_term, p->pid_param.out_max, p->pid_param.out_min);
    }
    p->mode = mode;
 }

 /**********************************************************************************
 * @fn              - pid_set_output
 *
 * @brief           - Set the output value
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - Value to set
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - IDLE if the pid is in MAN_MODE, WRONG_MODE otherwise
 *
 * @note            - none
 **********************************************************************************/
 pid_state_t pid_set_output(pid_t *p, float value)
 {
    if (p->mode != MAN_MODE) return WRONG_MODE;

    p->output = value;
    return IDLE;

 }

/**********************************************************************************
 * @fn              - pid_get_first_start
 *
 * @brief           - Read if the pid is started for the first time
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - State of the bit
 *
 * @note            - none
 **********************************************************************************/
 bool pid_get_first_start(pid_t *p)
 {
    return p->first_start;
 }

/**********************************************************************************
 * @fn              - pid_set_first_start
 *
 * @brief           - Update the value of the bit
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - New state
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
 void pid_set_first_start(pid_t *p, bool state)
 {
    p->first_start = state;
 }

/*
   ================================================================================
                            Compute
   ================================================================================
 */
 
/**********************************************************************************
 * @fn              - pid_compute
 *
 * @brief           - PID compute
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
 void pid_compute(pid_t *p)
 {
    if (p->mode != AUTO_MODE) return;

    uint32_t now = HAL_GetTick();

    if (now - p->lastTime > p->pid_param.sample_time_ms)
    {
        ramp_generator(p);
        // Calcolo gli errori da usare poi nei calcoli
        float error = p->pid_ramp.sp_ramp - p->input;
        p->pid_calc.i_term += (p->pid_param.ki * error);
        
        check_limit(&p->pid_calc.i_term, p->pid_param.out_max, p->pid_param.out_min);
        float deriv_in = (p->input - p->pid_calc.last_in);

        // Calcolo l'output
        float p_value = p->pid_param.kp * error;
        float i_value = p->pid_calc.i_term;
        float d_value = p->pid_param.kd * deriv_in;

        p->output = p_value + i_value + d_value;
        check_limit(&p->output, p->pid_param.out_max, p->pid_param.out_min);

        // Update dei valori da storicizzare
        p->pid_calc.last_in = deriv_in;
        p->lastTime = now;
    }
 }

/*
   ================================================================================
                            Get functions
   ================================================================================
 */

/**********************************************************************************
 * @fn              - pid_get_output
 *
 * @brief           - Get the output of the PID
 *
 * @param[in]       - Pointer to the pid struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - Output value
 *
 * @note            - none
 **********************************************************************************/
float pid_get_output(pid_t *p)
{
    return p->output;
}