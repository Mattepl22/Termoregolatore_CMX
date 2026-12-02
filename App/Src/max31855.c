#include "max31855.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_gpio.h"
#include "stm32f4xx_hal_spi.h"

#include "stdio.h"

extern void initialise_monitor_handles(void);

#define DELAY_FOR_POWERUP_MS                200   /* Delay after power-up */
#define DELAY_TWO_READS_MS                  100   /* Delay between 2 reads */

/**********************************************************************************
 * @fn              - max31855_init
 *
 * @brief           - Init of the struct value
 *
 * @param[in]       - Pointer to the sensor struct
 * @param[in]       - spi handler
 * @param[in]       - cs_pin struct
 * @param[in]       - timeout
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void max31855_init(volatile max31855_t *m, SPI_HandleTypeDef *hspi, GPIO_cs_t *cs_pin, uint32_t timeout)
{
    m->hspi = hspi;
    m->CS_pin = cs_pin;

    m->data->tc_temperature = 0;
    m->data->reserved = 0;
    m->data->fault = NO_FAULT;
    m->data->j_temperature = 0;
    m->data->reserved1 = 0;
    m->data->scv_fault = NO_FAULT;
    m->data->scg_fault = NO_FAULT;
    m->data->oc_fault = NO_FAULT;
    
    m->timeout = timeout;
    m->last_read = HAL_GetTick();
    m->status = POWER_UP;
}

max31855_state_t max31855_read(volatile max31855_t *m)
{
//    initialise_monitor_handles();

    static uint16_t data[2] = {0};
    HAL_StatusTypeDef r_status;

    if (m->status == POWER_UP)
    {
        if ((HAL_GetTick() - m->last_read) < DELAY_FOR_POWERUP_MS)
        {
            return POWER_UP;
        }
        m->status = IDLE;
    }

    if (((HAL_GetTick() - m->last_read) >= DELAY_TWO_READS_MS) && (m->status != READING))
    {
        m->status = READING;

        HAL_GPIO_WritePin(m->CS_pin->GPIOx, m->CS_pin->GPIO_Pin, GPIO_PIN_RESET);

        r_status = HAL_SPI_Receive(m->hspi, (uint8_t *)data, 2, m->timeout);

        HAL_GPIO_WritePin(m->CS_pin->GPIOx, m->CS_pin->GPIO_Pin, GPIO_PIN_SET);
        // Controllo lo stato della comunicazione
        if (r_status == HAL_ERROR)
        {
            m->status = FAULTED;
            return FAULTED;
        }
        else if (r_status == HAL_TIMEOUT)
        {
            m->status = TIMEOUT;
            return TIMEOUT;
        }
        else if (r_status == HAL_OK)
        {
            m->status = IDLE;
        }
    }
    
    uint16_t isolato = (data[0] >> 2);
    float temperature1 = ((float)((int16_t)(isolato << 2) >> 2) * 0.25);

    isolato = (data[1] >> 2);
    float temperature2 = ((float)((int16_t)(isolato << 2) >> 4) * 0.0625);

    return IDLE;
}




// typedef enum 
// {
//   HAL_OK       = 0x00U,
//   HAL_ERROR    = 0x01U,
//   HAL_BUSY     = 0x02U,
//   HAL_TIMEOUT  = 0x03U
// } HAL_StatusTypeDef;