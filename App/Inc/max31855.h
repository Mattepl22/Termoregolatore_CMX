#ifndef MAX31855_H
#define MAX31855_H

#include "stdint.h"
#include "stdbool.h"
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_spi.h"
#include <stdint.h>

#define NO_FAULT                0
#define FAULT                   1
#define SCV_FAULT               FAULT
#define SCG_FAULT               FAULT
#define OC_FAULT                FAULT

typedef enum
{
    POWER_UP,
    IDLE,
    READING,
    FAULTED,
    TIMEOUT
} max31855_state_t;

typedef struct
{
    GPIO_TypeDef *GPIOx;
    uint16_t GPIO_Pin;
} GPIO_cs_t;

typedef struct
{
    int16_t tc_temperature;
    bool reserved;
    bool fault;
    int16_t j_temperature;
    bool reserved1;
    bool scv_fault;
    bool scg_fault;
    bool oc_fault;
} max31855_data_t;

typedef struct
{
    SPI_HandleTypeDef *hspi;        /* SPI handler */
    GPIO_cs_t *CS_pin;              /* CS pin data */
    max31855_data_t *data;           /* Received data */
    uint32_t timeout;               /* Transmission timeout */
    uint32_t last_read;             /* Last time read */
    max31855_state_t status;        /* Sensor status */

} max31855_t;

void max31855_init(volatile max31855_t *m, SPI_HandleTypeDef *hspi, GPIO_cs_t *cs_pin, uint32_t timeout);

max31855_state_t max31855_read(volatile max31855_t *m);

#endif