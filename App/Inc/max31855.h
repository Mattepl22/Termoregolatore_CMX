#ifndef MAX31855_H
#define MAX31855_H

#include "stdint.h"
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_spi.h"

typedef struct
{
    GPIO_TypeDef *GPIOx;
    uint16_t GPIO_Pin;
} GPIO_cs_t;

typedef struct
{
    SPI_HandleTypeDef *hspi;        /* SPI handler */
    GPIO_cs_t *CS_pin;              /* CS pin data */
    uint16_t data[2];               /* Received data */
    uint32_t timeout;               /* Transmission timeout */
    uint32_t last_read;             /* Last time read */
} max31855_t;

void max31855_init(max31855_t *m, SPI_HandleTypeDef *hspi, GPIO_cs_t *cs_pin, uint16_t *data, uint32_t timeout);

HAL_StatusTypeDef max31855_read(max31855_t *m);

#endif