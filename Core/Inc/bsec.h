/**
 * Copyright (c) 2020 Bosch Sensortec GmbH. All rights reserved.
 *
 * BSD-3-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 * 
 * @file	bsec.h
 * @date	27 May 2022
 * @version	1.4.1492
 * @brief   BSEC Arduino library adaptation for STM32 HAL
 *  
 */

#ifndef BSEC_H
#define BSEC_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"
#include "bme68x.h"
#include "bsec_datatypes.h"
#include "bsec_interface.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Defines -------------------------------------------------------------------*/
/* 注意：BME68X_I2C_ADDR_LOW/HIGH 已在 bme68x_defs.h 中定义，此处不再重复定义以避免宏重定义 */

/* BSEC Structure ------------------------------------------------------------*/
typedef struct {
    /* BME68x device structure */
    struct bme68x_dev bme68x_dev;
    
    /* BME68x configuration */
    struct bme68x_conf conf;
    struct bme68x_heatr_conf heatrConf;
    struct bme68x_data data;
    
    /* BSEC library state */
    bsec_library_return_t bsecStatus;
    int8_t bme68xStatus;
    bsec_version_t version;
    
    /* Timing */
    int64_t nextCall;
    int64_t outputTimestamp;
    uint32_t millisOverflowCounter;
    uint32_t lastTime;
    uint8_t nFields;
    
    /* Temperature compensation */
    float tempOffset;
    
    /* Output values */
    float temperature;
    float pressure;
    float humidity;
    float gasResistance;
    float rawTemperature;
    float rawHumidity;
    float stabStatus;
    float runInStatus;
    float iaq;
    uint8_t iaqAccuracy;
    float staticIaq;
    uint8_t staticIaqAccuracy;
    float co2Equivalent;
    uint8_t co2Accuracy;
    float breathVocEquivalent;
    uint8_t breathVocAccuracy;
    float compGasValue;
    uint8_t compGasAccuracy;
    float gasPercentage;
    uint8_t gasPercentageAccuracy;
    
    /* I2C Handle */
    I2C_HandleTypeDef *hi2c;
    uint8_t i2c_addr;
    
} bsec_t;

/* Global BSEC instance */
extern bsec_t bsec;

/* Function Prototypes -------------------------------------------------------*/

/**
 * @brief Initialize BSEC library and BME68x sensor with I2C
 * @param hi2c: I2C handle pointer
 * @param i2c_addr: BME68x I2C address
 * @retval 0: Success, <0: Error
 */
int8_t bsec_init_i2c(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr);

/**
 * @brief Initialize BSEC library and BME68x sensor with custom interface
 * @param intf: Interface type
 * @param read: Read function pointer
 * @param write: Write function pointer  
 * @param delay_us: Delay function pointer
 * @param intf_ptr: Interface pointer
 * @retval 0: Success, <0: Error
 */
int8_t bsec_init_custom(enum bme68x_intf intf, 
                       bme68x_read_fptr_t read, 
                       bme68x_write_fptr_t write, 
                       bme68x_delay_us_fptr_t delay_us, 
                       void *intf_ptr);

/**
 * @brief Update sensor subscription with desired outputs
 * @param sensor_list: Array of virtual sensors
 * @param n_sensors: Number of sensors
 * @param sample_rate: Sample rate in Hz
 * @retval None
 */
void bsec_update_subscription_simple(bsec_virtual_sensor_t sensor_list[], 
                                     uint8_t n_sensors, 
                                     float sample_rate);

/**
 * @brief Main processing function - call regularly in main loop
 * @retval true: New data available, false: No new data
 */
bool bsec_run(void);

/**
 * @brief Get BSEC state for saving to non-volatile memory
 * @param state: Buffer to store state (BSEC_MAX_STATE_BLOB_SIZE bytes)
 * @retval None
 */
void bsec_get_state_blob(uint8_t *state);

/**
 * @brief Set BSEC state from non-volatile memory
 * @param state: State buffer (BSEC_MAX_STATE_BLOB_SIZE bytes)
 * @retval None
 */
void bsec_set_state_blob(uint8_t *state);

/**
 * @brief Set BSEC configuration
 * @param config: Configuration data
 * @retval None
 */
void bsec_set_config(const uint8_t *config);

/**
 * @brief Set temperature offset for compensation
 * @param temp_offset: Temperature offset in degrees Celsius
 * @retval None
 */
void bsec_set_temperature_offset(float temp_offset);

/**
 * @brief Get current timestamp in milliseconds
 * @retval Timestamp in ms
 */
int64_t bsec_get_time_ms(void);

/**
 * @brief  Query and cache BSEC library version to bsec.version
 */
void bsec_lib_get_version(void);

/* HAL Adaptation Functions --------------------------------------------------*/

/**
 * @brief I2C read function for BME68x
 * @param reg_addr: Register address
 * @param reg_data: Data buffer
 * @param length: Number of bytes to read
 * @param intf_ptr: Interface pointer (I2C address)
 * @retval 0: Success, <0: Error
 */
int8_t bsec_i2c_read(uint8_t reg_addr, uint8_t *reg_data, uint32_t length, void *intf_ptr);

/**
 * @brief I2C write function for BME68x
 * @param reg_addr: Register address
 * @param reg_data: Data buffer
 * @param length: Number of bytes to write
 * @param intf_ptr: Interface pointer (I2C address)
 * @retval 0: Success, <0: Error
 */
int8_t bsec_i2c_write(uint8_t reg_addr, const uint8_t *reg_data, uint32_t length, void *intf_ptr);

/**
 * @brief Delay function for BME68x
 * @param period: Delay period in microseconds
 * @param intf_ptr: Interface pointer (unused)
 * @retval None
 */
void bsec_delay_us(uint32_t period, void *intf_ptr);

#ifdef __cplusplus
}
#endif

#endif /* BSEC_H */