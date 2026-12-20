#include "max31855.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_gpio.h"
#include "stm32f4xx_hal_spi.h"

#define CLEAR_STATE                  (0b111 << 0)
#define SET_STATE(SW, SET_VAL)       do{ (SW &= ~CLEAR_STATE); (SW |= SET_VAL);} while(0)

#define DELAY_FOR_POWERUP_MS                200   /* Delay after power-up */
#define DELAY_TWO_READS_MS                  100   /* Delay between 2 reads */

#define SCV_BIT                             0x4u
#define SCG_BIT                             0x2u
#define OC_BIT                              0x1u

#define SIGN_14_BIT                         0x2000U /* valore negativo minimo 8192 */
#define SIGN_12_BIT                         0x0800U /* valore negativo minimo 2048 */
#define TC_RES                              0.25f
#define J_RES                               0.0625f

/**********************************************************************************
 *  FUNZIONI PRIVATE
 **********************************************************************************/

static void update_status_word(uint16_t *sw, HAL_StatusTypeDef bus, uint16_t sensor_status)
{
    if (bus == HAL_ERROR)
    {
        SET_STATE(*sw, ERROR_STATE);
        *sw |= READ_ERROR;
        *sw &= ~READ_TIMEOUT;
    }
    else if (bus == HAL_TIMEOUT)
    {
        SET_STATE(*sw, ERROR_STATE);
        *sw &= ~READ_ERROR;
        *sw |= READ_TIMEOUT;   
    }
    else if (bus == HAL_BUSY)
    {
        SET_STATE(*sw, READING_STATE);
        *sw &= ~READ_ERROR;
        *sw &= ~READ_TIMEOUT;        
    } 
    else if (bus == HAL_OK)
    {
        SET_STATE(*sw, IDLE_STATE);
        *sw &= ~READ_ERROR;
        *sw &= ~READ_TIMEOUT;        
    }

    *sw |= sensor_status;
}

static void update_read_fails(uint8_t *value, HAL_StatusTypeDef bus)
{
    if ((bus == HAL_ERROR) || (bus == HAL_TIMEOUT))
    {
        
        ((*value) < 255) ? (*value)++ : ((*value) = 255);
        return;
    }
    
    *value = 0;
}

static uint16_t decode_sensor_data(data_t *data)
{
    uint16_t faults = 0;
    // Controllo dei bit di errore SPI
    if ((data->raw_data[0] & 0x1u) == 1)
    {
        faults |= SENSOR_FAULT;

        uint8_t mask = (data->raw_data[1] & 0x7u);
        (mask == SCV_BIT) ? (faults |= SCV_FAULT) : (faults &= ~SCV_FAULT); // SR SCV_Bit
        (mask == SCG_BIT) ? (faults |= SCG_FAULT) : (faults &= ~SCG_FAULT); // SR SCG_Bit
        (mask == OC_BIT) ? (faults |= OC_FAULT) : (faults &= ~OC_FAULT);    // SR OC_Bit
    }
    else 
    {
        // Reset dei bit di fault del sensore
        faults &= ~SENSOR_FAULT;
        faults &= ~SCV_FAULT;
        faults &= ~SCG_FAULT;
        faults &= ~OC_FAULT;

        // Update del valore
        uint16_t isolato = (data->raw_data[0] >> 2);
        int16_t raw = (int16_t)((isolato ^ SIGN_14_BIT) - SIGN_14_BIT);
        data->tc_temperature = (float)raw * TC_RES;

        isolato = (data->raw_data[1] >> 4);
        raw = (int16_t)((isolato ^ SIGN_12_BIT) - SIGN_12_BIT);
        data->j_temperature = (float)raw * J_RES;
    }

    return faults;
}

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
void max31855_init(max31855_t *m, SPI_HandleTypeDef *hspi, GPIO_cs_t *cs_pin, uint32_t timeout)
{
    m->hspi = hspi;
    m->CS_pin = cs_pin;

    m->data.tc_temperature = 0;
    m->data.j_temperature = 0;

    m->timeout = timeout;
    m->t_last_read = HAL_GetTick();
    m->status = 0;
    SET_STATE(m->status, POWER_UP_STATE);
    m->n_fail_read = 0;
}

/**********************************************************************************
 * @fn              - max31855_read
 *
 * @brief           - Read the sensor data
 *
 * @param[in]       - Pointer to the sensor struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - none
 *
 * @note            - none
 **********************************************************************************/
void max31855_read(max31855_t *m)
{
    HAL_StatusTypeDef spi_status;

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

        spi_status = HAL_SPI_Receive(m->hspi, (uint8_t *)m->data.raw_data, 2, m->timeout);

        HAL_GPIO_WritePin(m->CS_pin->GPIOx, m->CS_pin->GPIO_Pin, GPIO_PIN_SET);
        
        m->t_last_read = HAL_GetTick();
    }

    if (spi_status == HAL_OK)
    {
        m->data.sensor_status = decode_sensor_data(&m->data);
    }

    // Controllo lo stato della comunicazione
    update_status_word(&m->status, spi_status, m->data.sensor_status);
    update_read_fails(&m->n_fail_read, spi_status);
}

/**********************************************************************************
 * @fn              - max31885_get_tcTemperature
 *
 * @brief           - Return the thermocouple temperature
 *
 * @param[in]       - Pointer to the sensor struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - Return the thermocouple temperature
 *
 * @note            - none
 **********************************************************************************/
float max31855_get_tcTemperature(max31855_t *m)
{
    return m->data.tc_temperature;
}

/**********************************************************************************
 * @fn              - max31885_get_jTemperature
 *
 * @brief           - Return the junture temperature
 *
 * @param[in]       - Pointer to the sensor struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - Return the junture temperature
 *
 * @note            - none
 **********************************************************************************/
float max31885_get_jTemperature(max31855_t *m)
{
    return m->data.j_temperature;
}

/**********************************************************************************
 * @fn              - max31855_get_status
 *
 * @brief           - Return the status word of the sensor
 *
 * @param[in]       - Pointer to the sensor struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - Return the status word of the sensor
 *
 * @note            - none
 **********************************************************************************/
uint16_t max31855_get_status(max31855_t *m)
{
    return m->status;
}

/**********************************************************************************
 * @fn              - max31855_get_failed_read
 *
 * @brief           - Return number of failed read
 *
 * @param[in]       - Pointer to the sensor struct
 * @param[in]       - 
 * @param[in]       - 
 * @param[in]       - 
 *
 * @return          - Return the number of failed read
 *
 * @note            - none
 **********************************************************************************/
uint8_t max31855_get_failed_read(max31855_t *m)
{
    return m->n_fail_read;
}