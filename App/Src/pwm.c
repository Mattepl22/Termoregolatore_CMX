#include "pwm.h"

#define PWM_MIN_DUTY        0     /* Min duty val */
#define PWM_MAX_DUTY        100   /* Max duty val */


/**********************************************************************************
 * @fn              - check_duty_val
 *
 * @brief           - Check if the given duty value is correct. If it isn't correct
                      return the correct value
 *
 * @param[in]       - duty value
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - duty value
 *
 * @note            - none
 **********************************************************************************/
static uint8_t check_duty_val(uint8_t duty)
{
    if (duty > PWM_MAX_DUTY)
        return PWM_MAX_DUTY;

    return duty;
}

/**********************************************************************************
 * @fn              - pwm_init
 *
 * @brief           - Init the pwm instance
 *
 * @param[in]       - Pointer to the pwm struct
 * @param[in]       - ARR value of the timer
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pwm_init(volatile Pwm_t *p, uint32_t tim_arr)
{
    p->tim_arr = tim_arr;
    p->duty = PWM_MIN_DUTY;
    p->new_duty = p->duty;
}

/**********************************************************************************
 * @fn              - pwm_set_new_duty
 *
 * @brief           - Update the duty value in the struct variable
 *
 * @param[in]       - Pointer to the pwm struct
 * @param[in]       - new duty value
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pwm_set_new_duty(volatile Pwm_t *p, uint8_t new_duty)
{
    p->new_duty = check_duty_val(new_duty);
}

/**********************************************************************************
 * @fn              - pwm_update_duty
 *
 * @brief           - Update the duty cicle
 *
 * @param[in]       - Pointer to the pwm struct
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void pwm_update_duty(volatile Pwm_t *p)
{
    p->duty = p->new_duty;
}

/**********************************************************************************
 * @fn              - pwm_out_ctrl
 *
 * @brief           - Bool pwm output. SET if high, RESET if low
 *
 * @param[in]       - Pointer to the pwm struct
 * @param[in]       - Actual tick of the timer
 * @param[in]       - 
 *
 * @return          - PWM_OUT_SET, PWM_OUT_RESET
 *
 * @note            - none
 **********************************************************************************/
bool pwm_out_ctrl(volatile Pwm_t *p, uint32_t tim_cnt)
{
    uint32_t t_duty_high = (p->tim_arr * p->duty) / 100;

    if(tim_cnt >= t_duty_high)
        return PWM_OUT_RESET;

    return PWM_OUT_SET;
}