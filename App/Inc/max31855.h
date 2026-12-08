#ifndef MAX31855_H
#define MAX31855_H

#include "stdint.h"
#include "stdbool.h"
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_spi.h"
#include <stdint.h>

/*
 ===================== SW DEFINE =====================
 */
// Bit 0,1,2 rappresentano lo stato
#define CLEAR_STATE             (0b111 << 0)

#define IDLE_STATE              (0x1U << 0)
#define POWER_UP_STATE          (0x2U << 0)
#define READING_STATE           (0x3U << 0)
#define ERROR_STATE             (0x4U << 0)

#define SET_STATE(SW, SET_VAL)       do{ (SW &= ~CLEAR_STATE); (SW |= SET_VAL);} while(0)

/*
 * Bit 3 -> Read_error
 * Bit 4 -> Timeout
 * Bit 5 -> Sensor_fault
 * Bit 6 -> Scv_fault
 * Bit 7 -> Scg_fault
 * Bit 8 -> Oc_fault
 */
#define READ_ERROR              (1u << 3)
#define READ_TIMEOUT            (1u << 4)
#define SENSOR_FAULT            (1u << 5)
#define SCV_FAULT               (1u << 6)
#define SCG_FAULT               (1u << 7)
#define OC_FAULT                (1u << 8)

/*
 =====================================================
 */

typedef struct
{
    GPIO_TypeDef *GPIOx;
    uint16_t GPIO_Pin;
} GPIO_cs_t;

typedef struct
{
    float tc_temperature;
    float j_temperature;
} data_t;

typedef struct
{
    SPI_HandleTypeDef *hspi;        /* SPI handler */
    GPIO_cs_t *CS_pin;              /* CS pin data */
    data_t *data;                   /* Received data */
    uint32_t timeout;               /* Transmission timeout */
    uint32_t t_last_read;           /* Last time read */
    uint16_t status;                /* Sensor status */
    uint16_t n_fail_read;           /* Number of failed read */
} max31855_t;

void max31855_init(volatile max31855_t *m, SPI_HandleTypeDef *hspi, GPIO_cs_t *cs_pin, uint32_t timeout);

void max31855_read(volatile max31855_t *m);
uint16_t max31855_get_status(volatile max31855_t *m);
uint16_t max31855_get_failed_read(volatile max31855_t *m);


#endif