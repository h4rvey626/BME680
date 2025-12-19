/**
 * BSEC STM32 HAL适配层核心实现
 * 参考Arduino bsec.cpp，适配为C语言结构和函数
 */
#include "bsec.h"
#include "bsec_iaq.h"
#include <string.h>
#include <stdbool.h>

bsec_t bsec; // 全局实例

// 前向声明，避免隐式声明告警
static void bsec_zero_outputs(void);
static void bsec_zero_inputs(void);

int8_t bsec_init_i2c(I2C_HandleTypeDef *hi2c, uint8_t i2c_addr) {
    memset(&bsec, 0, sizeof(bsec_t));
    bsec.hi2c = hi2c;
    bsec.i2c_addr = i2c_addr;
    bsec.bme68x_dev.intf = BME68X_I2C_INTF;
    bsec.bme68x_dev.read = bsec_i2c_read;
    bsec.bme68x_dev.write = bsec_i2c_write;
    bsec.bme68x_dev.delay_us = bsec_delay_us;
    bsec.bme68x_dev.intf_ptr = &bsec.i2c_addr;
    bsec.bme68x_dev.amb_temp = 25;
    // 清零内部状态
    bsec_zero_inputs();
    bsec_zero_outputs();
    // 初始化BSEC库
    bsec_zero_inputs();
    bsec_zero_outputs();
    bsec.bsecStatus = bsec_init();
    bsec_lib_get_version();
    // 初始化BME68x
    bsec.bme68xStatus = bme68x_init(&bsec.bme68x_dev);
    return bsec.bme68xStatus;
}

int8_t bsec_init_custom(enum bme68x_intf intf, bme68x_read_fptr_t read, bme68x_write_fptr_t write, bme68x_delay_us_fptr_t delay_us, void *intf_ptr) {
    memset(&bsec, 0, sizeof(bsec_t));
    bsec.bme68x_dev.intf = intf;
    bsec.bme68x_dev.read = read;
    bsec.bme68x_dev.write = write;
    bsec.bme68x_dev.delay_us = delay_us;
    bsec.bme68x_dev.intf_ptr = intf_ptr;
    bsec.bme68x_dev.amb_temp = 25;
    bsec.bsecStatus = bsec_init();
    bsec_lib_get_version();
    bsec.bme68xStatus = bme68x_init(&bsec.bme68x_dev);
    return bsec.bme68xStatus;
}

void bsec_update_subscription_simple(bsec_virtual_sensor_t sensor_list[], uint8_t n_sensors, float sample_rate) {
    bsec_sensor_configuration_t virtualSensors[BSEC_NUMBER_OUTPUTS];
    bsec_sensor_configuration_t sensorSettings[BSEC_MAX_PHYSICAL_SENSOR];
    uint8_t nSensorSettings = BSEC_MAX_PHYSICAL_SENSOR;
    for (uint8_t i = 0; i < n_sensors; i++) {
        virtualSensors[i].sensor_id = sensor_list[i];
        virtualSensors[i].sample_rate = sample_rate;
    }
    bsec.bsecStatus = bsec_update_subscription(virtualSensors, n_sensors, sensorSettings, &nSensorSettings);
}

static void bsec_zero_outputs(void)
{
    bsec.temperature = 0.0f;
    bsec.pressure = 0.0f;
    bsec.humidity = 0.0f;
    bsec.gasResistance = 0.0f;
    bsec.rawTemperature = 0.0f;
    bsec.rawHumidity = 0.0f;
    bsec.stabStatus = 0.0f;
    bsec.runInStatus = 0.0f;
    bsec.iaq = 0.0f;
    bsec.iaqAccuracy = 0;
    bsec.staticIaq = 0.0f;
    bsec.staticIaqAccuracy = 0;
    bsec.co2Equivalent = 0.0f;
    bsec.co2Accuracy = 0;
    bsec.breathVocEquivalent = 0.0f;
    bsec.breathVocAccuracy = 0;
    bsec.compGasValue = 0.0f;
    bsec.compGasAccuracy = 0;
    bsec.gasPercentage = 0.0f;
    bsec.gasPercentageAccuracy = 0;
}

static void bsec_zero_inputs(void)
{
    bsec.nextCall = 0;
    bsec.version.major = 0;
    bsec.version.minor = 0;
    bsec.version.major_bugfix = 0;
    bsec.version.minor_bugfix = 0;
    bsec.millisOverflowCounter = 0;
    bsec.lastTime = 0;
    bsec.bme68xStatus = BME68X_OK;
    bsec.outputTimestamp = 0;
    bsec.tempOffset = 0.0f;
    bsec.bsecStatus = BSEC_OK;
}

static int8_t set_bme68x_config(const bsec_bme_settings_t *s)
{
    int8_t rslt;
    uint16_t meas_period;
    uint8_t current_op_mode;

    if (s->trigger_measurement)
    {
        bsec.conf.filter = BME68X_FILTER_OFF;
        bsec.conf.odr = BME68X_ODR_NONE;
        bsec.conf.os_hum = s->humidity_oversampling;
        bsec.conf.os_temp = s->temperature_oversampling;
        bsec.conf.os_pres = s->pressure_oversampling;

        rslt = bme68x_set_conf(&bsec.conf, &bsec.bme68x_dev);
    if (rslt != BME68X_OK) return rslt;

        bsec.heatrConf.enable = s->run_gas;
        bsec.heatrConf.heatr_temp = s->heater_temperature;
    bsec.heatrConf.heatr_dur = s->heater_duration;

        rslt = bme68x_set_heatr_conf(BME68X_FORCED_MODE, &bsec.heatrConf, &bsec.bme68x_dev);
    if (rslt != BME68X_OK) return rslt;

        rslt = bme68x_set_op_mode(BME68X_FORCED_MODE, &bsec.bme68x_dev);
    if (rslt != BME68X_OK) return rslt;

        meas_period = bme68x_get_meas_dur(BME68X_FORCED_MODE, &bsec.conf, &bsec.bme68x_dev) + bsec.heatrConf.heatr_dur*1000U;
        bsec_delay_us((uint32_t)meas_period, bsec.bme68x_dev.intf_ptr);
    }

    rslt = bme68x_get_op_mode(&current_op_mode, &bsec.bme68x_dev);
    while (current_op_mode == BME68X_FORCED_MODE)
    {
        bsec_delay_us(5U * 1000U, bsec.bme68x_dev.intf_ptr);
        rslt = bme68x_get_op_mode(&current_op_mode, &bsec.bme68x_dev);
    }

    return rslt;
}

static bool read_process_data(int64_t currTimeNs, const bsec_bme_settings_t *settings)
{
    bsec_input_t inputs[BSEC_MAX_PHYSICAL_SENSOR];
    uint8_t nInputs = 0U;
    uint8_t nOutputs = 0U;
    bsec.nFields = 0U;

    if (settings->process_data)
    {
        bsec.bme68xStatus = bme68x_get_data(BME68X_FORCED_MODE, &bsec.data, &bsec.nFields, &bsec.bme68x_dev);
        if (bsec.bme68xStatus != BME68X_OK) return false;

        if (bsec.nFields)
        {
            if (settings->process_data & BSEC_PROCESS_TEMPERATURE)
            {
                inputs[nInputs].sensor_id = BSEC_INPUT_TEMPERATURE;
                inputs[nInputs].signal = bsec.data.temperature;
                inputs[nInputs].time_stamp = currTimeNs;
                nInputs++;

                inputs[nInputs].sensor_id = BSEC_INPUT_HEATSOURCE;
                inputs[nInputs].signal = bsec.tempOffset;
                inputs[nInputs].time_stamp = currTimeNs;
                nInputs++;
            }
            if (settings->process_data & BSEC_PROCESS_HUMIDITY)
            {
                inputs[nInputs].sensor_id = BSEC_INPUT_HUMIDITY;
                inputs[nInputs].signal = bsec.data.humidity;
                inputs[nInputs].time_stamp = currTimeNs;
                nInputs++;
            }
            if (settings->process_data & BSEC_PROCESS_PRESSURE)
            {
                inputs[nInputs].sensor_id = BSEC_INPUT_PRESSURE;
                inputs[nInputs].signal = bsec.data.pressure;
                inputs[nInputs].time_stamp = currTimeNs;
                nInputs++;
            }
            if (settings->process_data & BSEC_PROCESS_GAS)
            {
                if (bsec.data.status & BME68X_GASM_VALID_MSK)
                {
                    inputs[nInputs].sensor_id = BSEC_INPUT_GASRESISTOR;
                    inputs[nInputs].signal = bsec.data.gas_resistance;
                    inputs[nInputs].time_stamp = currTimeNs;
                    nInputs++;
                }
            }
        }
    }

    if (nInputs > 0U)
    {
        nOutputs = BSEC_NUMBER_OUTPUTS;
        bsec_output_t outputs[BSEC_NUMBER_OUTPUTS];
        bsec.bsecStatus = bsec_do_steps(inputs, nInputs, outputs, &nOutputs);
        if (bsec.bsecStatus != BSEC_OK) return false;

        bsec_zero_outputs();
        if (nOutputs > 0U)
        {
            bsec.outputTimestamp = outputs[0].time_stamp / 1000000; // ns->ms
            for (uint8_t i = 0; i < nOutputs; i++)
            {
                switch (outputs[i].sensor_id)
                {
                    case BSEC_OUTPUT_IAQ:
                        bsec.iaq = outputs[i].signal; bsec.iaqAccuracy = outputs[i].accuracy; break;
                    case BSEC_OUTPUT_STATIC_IAQ:
                        bsec.staticIaq = outputs[i].signal; bsec.staticIaqAccuracy = outputs[i].accuracy; break;
                    case BSEC_OUTPUT_CO2_EQUIVALENT:
                        bsec.co2Equivalent = outputs[i].signal; bsec.co2Accuracy = outputs[i].accuracy; break;
                    case BSEC_OUTPUT_BREATH_VOC_EQUIVALENT:
                        bsec.breathVocEquivalent = outputs[i].signal; bsec.breathVocAccuracy = outputs[i].accuracy; break;
                    case BSEC_OUTPUT_RAW_TEMPERATURE:
                        bsec.rawTemperature = outputs[i].signal; break;
                    case BSEC_OUTPUT_RAW_PRESSURE:
                        bsec.pressure = outputs[i].signal; break;
                    case BSEC_OUTPUT_RAW_HUMIDITY:
                        bsec.rawHumidity = outputs[i].signal; break;
                    case BSEC_OUTPUT_RAW_GAS:
                        bsec.gasResistance = outputs[i].signal; break;
                    case BSEC_OUTPUT_STABILIZATION_STATUS:
                        bsec.stabStatus = outputs[i].signal; break;
                    case BSEC_OUTPUT_RUN_IN_STATUS:
                        bsec.runInStatus = outputs[i].signal; break;
                    case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE:
                        bsec.temperature = outputs[i].signal; break;
                    case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY:
                        bsec.humidity = outputs[i].signal; break;
                    case BSEC_OUTPUT_GAS_PERCENTAGE:
                        bsec.gasPercentage = outputs[i].signal; bsec.gasPercentageAccuracy = outputs[i].accuracy; break;
                    default: break;
                }
            }
            return true;
        }
    }
    return false;
}

bool bsec_run(void)
{
    bool newData = false;
    int64_t callTimeMs = bsec_get_time_ms();
    if (callTimeMs >= bsec.nextCall)
    {
        bsec_bme_settings_t settings;
        int64_t callTimeNs = callTimeMs * (int64_t)1000000;
        bsec.bsecStatus = bsec_sensor_control(callTimeNs, &settings);
        if (bsec.bsecStatus < BSEC_OK) return false;

        bsec.nextCall = settings.next_call / (int64_t)1000000; // ns->ms
        bsec.bme68xStatus = set_bme68x_config(&settings);
        if (bsec.bme68xStatus != BME68X_OK) return false;

        newData = read_process_data(callTimeNs, &settings);
    }
    return newData;
}

void bsec_get_state_blob(uint8_t *state) {
    uint8_t workBuffer[BSEC_MAX_STATE_BLOB_SIZE];
    uint32_t n_serialized_state = BSEC_MAX_STATE_BLOB_SIZE;
    bsec.bsecStatus = bsec_get_state(0, state, BSEC_MAX_STATE_BLOB_SIZE, workBuffer, BSEC_MAX_STATE_BLOB_SIZE, &n_serialized_state);
}

void bsec_set_state_blob(uint8_t *state) {
    uint8_t workBuffer[BSEC_MAX_STATE_BLOB_SIZE];
    bsec.bsecStatus = bsec_set_state(state, BSEC_MAX_STATE_BLOB_SIZE, workBuffer, BSEC_MAX_STATE_BLOB_SIZE);
}

void bsec_set_config(const uint8_t *config) {
    uint8_t workBuffer[BSEC_MAX_PROPERTY_BLOB_SIZE];
    bsec.bsecStatus = bsec_set_configuration(config, BSEC_MAX_PROPERTY_BLOB_SIZE, workBuffer, sizeof(workBuffer));
}

void bsec_set_temperature_offset(float temp_offset) {
    bsec.tempOffset = temp_offset;
}

void bsec_lib_get_version(void) {
    bsec_get_version(&bsec.version);
}

int64_t bsec_get_time_ms(void)
{
    // 处理HAL_GetTick溢出（32位，每49.7天溢出）
    uint32_t now = HAL_GetTick();
    if (bsec.lastTime > now) { bsec.millisOverflowCounter++; }
    bsec.lastTime = now;
    return (int64_t)now + ((int64_t)bsec.millisOverflowCounter << 32);
}

int8_t bsec_i2c_read(uint8_t reg_addr, uint8_t *reg_data, uint32_t length, void *intf_ptr) {
    uint8_t i2c_addr = *((uint8_t*)intf_ptr);
    if (HAL_I2C_Mem_Read(bsec.hi2c, i2c_addr << 1, reg_addr, I2C_MEMADD_SIZE_8BIT, reg_data, length, 100) == HAL_OK) {
        return 0;
    }
    return -1;
}

int8_t bsec_i2c_write(uint8_t reg_addr, const uint8_t *reg_data, uint32_t length, void *intf_ptr) {
    uint8_t i2c_addr = *((uint8_t*)intf_ptr);
    if (HAL_I2C_Mem_Write(bsec.hi2c, i2c_addr << 1, reg_addr, I2C_MEMADD_SIZE_8BIT, (uint8_t*)reg_data, length, 100) == HAL_OK) {
        return 0;
    }
    return -1;
}

// 若用户在main中初始化了DWT，优先使用DWT进行us延时
static inline uint32_t dwt_get_cycle(void) { return DWT->CYCCNT; }

void bsec_delay_us(uint32_t period, void *intf_ptr)
{
    (void)intf_ptr;
    uint32_t us = period;
    if (us == 0) return;
#if defined(DWT) && defined(CoreDebug_DHCSR_C_DEBUGEN_Msk)
    if ((CoreDebug->DEMCR & CoreDebug_DEMCR_TRCENA_Msk) && (DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk))
    {
        uint32_t start = dwt_get_cycle();
        uint32_t cycles = (SystemCoreClock / 1000000U) * us;
        while ((dwt_get_cycle() - start) < cycles) { __NOP(); }
        return;
    }
#endif
    if (us < 1000U) {
        // 粗略退化：假设每循环约1/8us（依CPU变化），仅兜底
        for (volatile uint32_t i = 0; i < us * 8U; i++) { __NOP(); }
    } else {
        HAL_Delay(us / 1000U);
    }
}
