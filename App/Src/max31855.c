#include "max31855.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_gpio.h"
#include "stm32f4xx_hal_spi.h"

#include "stdio.h"

extern void initialise_monitor_handles(void);

#define DELAY_FOR_POWERUP_MS                200   /* Delay after power-up */
#define DELAY_TWO_READS_MS                  100   /* Delay between 2 reads */

#define SCV_BIT                             0x4u
#define SCG_BIT                             0x2u
#define OC_BIT                              0x1u

#define SIGN_14_BIT                         0x2000U /* valore negativo minimo 8192 */
#define SIGN_12_BIT                         0x0800U /* valore negativo minimo 2048 */
#define TC_RES                              ((float)0.25)
#define J_RES                               ((float)0.0625)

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
    m->data->j_temperature = 0;

    m->timeout = timeout;
    m->t_last_read = HAL_GetTick();
    m->status = 0;
    SET_STATE(m->status, POWER_UP_STATE);
    m->n_fail_read = 0;
}

void max31855_read(volatile max31855_t *m)
{
    static uint16_t data[2] = {0};
    HAL_StatusTypeDef r_status;

    if (((m->status & (0b111)) == POWER_UP_STATE))
    {
        if ((HAL_GetTick() - m->t_last_read) < DELAY_FOR_POWERUP_MS)
        {
            return;
        }
        SET_STATE(m->status, IDLE_STATE);
    }

    if (((HAL_GetTick() - m->t_last_read) >= DELAY_TWO_READS_MS) && ((m->status &(0b111)) != READING_STATE))
    {
        SET_STATE(m->status, READING_STATE);

        HAL_GPIO_WritePin(m->CS_pin->GPIOx, m->CS_pin->GPIO_Pin, GPIO_PIN_RESET);

        r_status = HAL_SPI_Receive(m->hspi, (uint8_t *)data, 2, m->timeout);

        HAL_GPIO_WritePin(m->CS_pin->GPIOx, m->CS_pin->GPIO_Pin, GPIO_PIN_SET);
        
        // Controllo lo stato della comunicazione
        if (r_status == HAL_ERROR)
        {
            SET_STATE(m->status, ERROR_STATE);
            m->status |= READ_ERROR;
            m->status &= ~READ_TIMEOUT;
            m->n_fail_read++;
        }
        else if (r_status == READ_TIMEOUT)
        {
            SET_STATE(m->status, ERROR_STATE);
            m->status &= ~READ_ERROR;
            m->status |= READ_TIMEOUT;
            m->n_fail_read++;   
        }
        else if (r_status == HAL_BUSY)
        {
            SET_STATE(m->status, READING_STATE);
            m->status &= ~READ_ERROR;
            m->status &= ~READ_TIMEOUT;
            m->n_fail_read = 0;         
        } 
        else if (r_status == HAL_OK)
        {
            SET_STATE(m->status, IDLE_STATE);
            m->status &= ~READ_ERROR;
            m->status &= ~READ_TIMEOUT;
            m->n_fail_read = 0;         
        }
    }
    
    // Controllo dei bit di errore SPI
    if ((data[0] & 0x1u) == 1)
    {
        m->status |= SENSOR_FAULT;

        uint8_t mask = (data[1] & 0x7u);
        (mask == SCV_BIT) ? (m->status |= SCV_FAULT) : (m->status &= ~SCV_FAULT); // SR SCV_Bit
        (mask == SCG_BIT) ? (m->status |= SCG_FAULT) : (m->status &= ~SCG_FAULT); // SR SCG_Bit
        (mask == OC_BIT) ? (m->status |= OC_FAULT) : (m->status &= ~OC_FAULT);    // SR SCG_Bit
    }
    else 
    {
        // Reset dei bit di fault del sensore
        m->status &= ~SENSOR_FAULT;
        m->status &= ~SCV_FAULT;
        m->status &= ~SCG_FAULT;
        m->status &= ~OC_FAULT;

        // Update del valore
        uint16_t isolato = (data[0] >> 2);
        int16_t raw = (int16_t)((isolato ^ SIGN_14_BIT) - SIGN_14_BIT);
        m->data->tc_temperature = (float)raw * TC_RES;

        isolato = (data[1] >> 2);
        raw = (int16_t)((isolato ^ SIGN_12_BIT) - SIGN_12_BIT);
        m->data->j_temperature = (float)raw * TC_RES;
    }
}

uint16_t max31855_get_status(volatile max31855_t *m)
{
    return m->status;
}

uint16_t max31855_get_failed_read(volatile max31855_t *m)
{
    return m->n_fail_read;
}