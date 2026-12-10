#include "i2c2_sensors.h"

#include "ap3216c_debug.h"
#include "ap3216c_register_read.h"
#include "app_tasks.h"
#include "FreeRTOS.h"
#include "sensor_math.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

#define AP3216C_ADDRESS       0x1EU
#define AP3216C_REG_SYSTEM    0x00U
#define AP3216C_REG_IR_L      AP3216C_DATA_REGISTER_START
#define AP3216C_REG_ALS_CFG   0x10U
#define AP3216C_REG_ALS_GAIN  0x30U
#define AP3216C_REG_ALS_RANGE1 0x00U

#define ICM20608_ADDRESS      0x68U
#define ICM20608_REG_ACCEL_XH 0x3BU
#define ICM20608_REG_PWR_MGMT1 0x6BU
#define ICM20608_REG_GYRO_CFG 0x1BU
#define ICM20608_REG_ACCEL_CFG 0x1CU
#define ICM20608_REG_WHO_AM_I 0x75U
#define ICM20608_WHO_AM_I_EXPECTED 0xAFU
#define ICM20608_ACCEL_LSB_PER_G 16384
#define ICM20608_GYRO_LSB_PER_DPS 131 /* FS_SEL=0, +/-250 degrees/s. */
#define AP3216C_DEBUG_LOG_LENGTH 128U

static Sensor2_Status MapBus(I2C2_BusStatus status)
{
    switch (status)
    {
    case I2C2_BUS_OK: return SENSOR2_OK;
    case I2C2_BUS_BUSY: return SENSOR2_BUS_BUSY;
    case I2C2_BUS_NACK: return SENSOR2_NACK;
    case I2C2_BUS_TIMEOUT: return SENSOR2_TIMEOUT;
    case I2C2_BUS_ERROR: default: return SENSOR2_BUS_ERROR;
    }
}

static Sensor2_Status WriteReg(uint8_t address, uint8_t reg, uint8_t value)
{
    return MapBus(I2C2_Write(address, reg, &value, 1U));
}

static int ReadAP3216CRegister(void *context, uint8_t reg, uint8_t *value)
{
    (void)context;
    return (int)I2C2_Read(AP3216C_ADDRESS, reg, value, 1U);
}

void ICM20608_DeviceInit(ICM20608_Device *device)
{
    if (device != NULL)
    {
        device->initialized = 0U;
        device->who_am_i = 0U;
    }
}

Sensor2_Status ICM20608_Initialize(ICM20608_Device *device)
{
    if (device == NULL)
    {
        return SENSOR2_INVALID;
    }
    uint8_t who = 0U;
    Sensor2_Status status = MapBus(I2C2_Read(ICM20608_ADDRESS,
                                             ICM20608_REG_WHO_AM_I, &who, 1U));
    device->who_am_i = who;
    if (status != SENSOR2_OK)
    {
        device->initialized = 0U;
        return status;
    }
    if (who != ICM20608_WHO_AM_I_EXPECTED)
    {
        device->initialized = 0U;
        return SENSOR2_WHO_AM_I;
    }
    /* PLL clock selection wakes the part; ranges are +/-250 dps and +/-2 g. */
    status = WriteReg(ICM20608_ADDRESS, ICM20608_REG_PWR_MGMT1, 0x01U);
    if (status == SENSOR2_OK)
    {
        vTaskDelay(pdMS_TO_TICKS(20U)); /* Datasheet accel start-up from sleep. */
        status = WriteReg(ICM20608_ADDRESS, ICM20608_REG_GYRO_CFG, 0x00U);
    }
    if (status == SENSOR2_OK)
    {
        status = WriteReg(ICM20608_ADDRESS, ICM20608_REG_ACCEL_CFG, 0x00U);
    }
    device->initialized = (status == SENSOR2_OK) ? 1U : 0U;
    return status;
}

Sensor2_Status ICM20608_Read(ICM20608_Device *device,
                             ICM20608_Reading *reading)
{
    if ((device == NULL) || (reading == NULL) || (device->initialized == 0U))
    {
        return SENSOR2_INVALID;
    }
    uint8_t data[14];
    const Sensor2_Status status = MapBus(I2C2_Read(ICM20608_ADDRESS,
                                                    ICM20608_REG_ACCEL_XH,
                                                    data, sizeof(data)));
    if (status != SENSOR2_OK)
    {
        device->initialized = 0U;
        return status;
    }
    reading->ax_raw = (int16_t)((uint16_t)data[0] << 8U | data[1]);
    reading->ay_raw = (int16_t)((uint16_t)data[2] << 8U | data[3]);
    reading->az_raw = (int16_t)((uint16_t)data[4] << 8U | data[5]);
    reading->gx_raw = (int16_t)((uint16_t)data[8] << 8U | data[9]);
    reading->gy_raw = (int16_t)((uint16_t)data[10] << 8U | data[11]);
    reading->gz_raw = (int16_t)((uint16_t)data[12] << 8U | data[13]);
    reading->ax_mg = ((int32_t)reading->ax_raw * 1000) /
                     ICM20608_ACCEL_LSB_PER_G;
    reading->ay_mg = ((int32_t)reading->ay_raw * 1000) /
                     ICM20608_ACCEL_LSB_PER_G;
    reading->az_mg = ((int32_t)reading->az_raw * 1000) /
                     ICM20608_ACCEL_LSB_PER_G;
    reading->gx_dps_x100 = ((int32_t)reading->gx_raw * 100) /
                           ICM20608_GYRO_LSB_PER_DPS;
    reading->gy_dps_x100 = ((int32_t)reading->gy_raw * 100) /
                           ICM20608_GYRO_LSB_PER_DPS;
    reading->gz_dps_x100 = ((int32_t)reading->gz_raw * 100) /
                           ICM20608_GYRO_LSB_PER_DPS;
    if (SensorMath_TiltCentidegrees(reading->ax_mg, reading->ay_mg,
                                    reading->az_mg, &reading->tilt_cdeg) == 0U)
    {
        device->initialized = 0U;
        return SENSOR2_INVALID;
    }
    return SENSOR2_OK;
}

uint8_t ICM20608_WhoAmI(const ICM20608_Device *device)
{
    return (device != NULL) ? device->who_am_i : 0U;
}

void AP3216C_DeviceInit(AP3216C_Device *device)
{
    if (device != NULL)
    {
        device->initialized = 0U;
    }
}

Sensor2_Status AP3216C_Initialize(AP3216C_Device *device)
{
    if (device == NULL)
    {
        return SENSOR2_INVALID;
    }
    Sensor2_Status status = WriteReg(AP3216C_ADDRESS, AP3216C_REG_SYSTEM, 0x04U);
    if (status == SENSOR2_OK)
    {
        vTaskDelay(pdMS_TO_TICKS(10U));
        status = WriteReg(AP3216C_ADDRESS, AP3216C_REG_ALS_CFG,
                          AP3216C_REG_ALS_RANGE1);
    }
    uint8_t config = 0xFFU;
    if (status == SENSOR2_OK)
    {
        status = MapBus(I2C2_Read(AP3216C_ADDRESS, AP3216C_REG_ALS_CFG,
                                  &config, 1U));
    }
    /* Datasheet Rev0.86: ALS gain is bits 5:4; 00 is range 1, 0.36 lux/count. */
    if ((status == SENSOR2_OK) && ((config & AP3216C_REG_ALS_GAIN) != 0U))
    {
        status = SENSOR2_INVALID;
    }
    if (status == SENSOR2_OK)
    {
        status = WriteReg(AP3216C_ADDRESS, AP3216C_REG_SYSTEM, 0x03U);
    }
    device->initialized = (status == SENSOR2_OK) ? 1U : 0U;
    return status;
}

Sensor2_Status AP3216C_Read(AP3216C_Device *device, AP3216C_Reading *reading)
{
    if ((device == NULL) || (reading == NULL) || (device->initialized == 0U))
    {
        return SENSOR2_INVALID;
    }
#if (AP3216C_DEBUG_MODE == AP3216C_DEBUG_RAW) || \
    (AP3216C_DEBUG_MODE == AP3216C_DEBUG_FULL)
    uint8_t system_register = 0U;
    uint8_t interrupt_before = 0U;
    uint8_t interrupt_after = 0U;
    const I2C2_BusStatus system_status = I2C2_Read(AP3216C_ADDRESS,
                                                   AP3216C_REG_SYSTEM,
                                                   &system_register, 1U);
    I2C2_BusStatus interrupt_before_status = I2C2_BUS_ERROR;
    if (system_status == I2C2_BUS_OK)
    {
        interrupt_before_status = I2C2_Read(AP3216C_ADDRESS, 0x01U,
                                            &interrupt_before, 1U);
    }
#endif
    uint8_t data[AP3216C_DATA_REGISTER_COUNT];
    const int read_status = AP3216C_ReadDataRegisters(
        ReadAP3216CRegister, NULL, data);
    const Sensor2_Status status =
        MapBus((I2C2_BusStatus)read_status);
    if (status != SENSOR2_OK)
    {
        device->initialized = 0U;
        return status;
    }
#if (AP3216C_DEBUG_MODE == AP3216C_DEBUG_RAW) || \
    (AP3216C_DEBUG_MODE == AP3216C_DEBUG_FULL)
    const I2C2_BusStatus interrupt_after_status =
        I2C2_Read(AP3216C_ADDRESS, 0x01U, &interrupt_after, 1U);
    char raw_message[AP3216C_DEBUG_LOG_LENGTH];
    if ((system_status == I2C2_BUS_OK) &&
        (interrupt_before_status == I2C2_BUS_OK) &&
        (interrupt_after_status == I2C2_BUS_OK))
    {
        (void)snprintf(raw_message, sizeof(raw_message),
                       "AP3216C raw sys=%02X int=%02X>%02X regs=%02X %02X %02X %02X %02X %02X",
                       system_register, interrupt_before, interrupt_after,
                       data[0], data[1], data[2], data[3], data[4], data[5]);
    }
    else
    {
        (void)snprintf(raw_message, sizeof(raw_message),
                       "AP3216C raw sys/int err=%s/%s/%s regs=%02X %02X %02X %02X %02X %02X",
                       I2C2_BusStatusName(system_status),
                       I2C2_BusStatusName(interrupt_before_status),
                       I2C2_BusStatusName(interrupt_after_status),
                       data[0], data[1], data[2], data[3], data[4], data[5]);
    }
    (void)App_LogMessage(raw_message);
#endif
#if (AP3216C_DEBUG_MODE == AP3216C_DEBUG_COMPARE) || \
    (AP3216C_DEBUG_MODE == AP3216C_DEBUG_FULL)
    uint8_t burst_again[6] = {0U};
    uint8_t bytewise_mem[6] = {0U};
    uint8_t bytewise_stop_start[6] = {0U};
    const uint8_t burst_ok =
        (I2C2_Read(AP3216C_ADDRESS, AP3216C_REG_IR_L,
                   burst_again, sizeof(burst_again)) == I2C2_BUS_OK) ? 1U : 0U;
    uint8_t bytewise_mem_ok = 1U;
    uint8_t bytewise_stop_ok = 1U;
    for (uint8_t index = 0U; index < (uint8_t)sizeof(bytewise_mem); ++index)
    {
        const uint8_t reg = (uint8_t)(AP3216C_REG_IR_L + index);
        if (I2C2_Read(AP3216C_ADDRESS, reg, &bytewise_mem[index], 1U) !=
            I2C2_BUS_OK)
        {
            bytewise_mem_ok = 0U;
        }
        if (I2C2_ReadStopStart(AP3216C_ADDRESS, reg,
                               &bytewise_stop_start[index], 1U) != I2C2_BUS_OK)
        {
            bytewise_stop_ok = 0U;
        }
    }
    const char *burst_equal = (burst_ok == 0U) ? "?" :
        ((memcmp(data, burst_again, sizeof(burst_again)) == 0) ? "Y" : "N");
    const char *mem_equal = (bytewise_mem_ok == 0U) ? "?" :
        ((memcmp(data, bytewise_mem, sizeof(bytewise_mem)) == 0) ? "Y" : "N");
    const char *stop_equal = (bytewise_stop_ok == 0U) ? "?" :
        ((memcmp(data, bytewise_stop_start, sizeof(bytewise_stop_start)) == 0) ? "Y" : "N");
    char compare_message[AP3216C_DEBUG_LOG_LENGTH];
    (void)snprintf(compare_message, sizeof(compare_message),
                   "AP3216C eq burst=%s mem=%s stop=%s",
                   burst_equal, mem_equal, stop_equal);
    (void)App_LogMessage(compare_message);
    (void)snprintf(compare_message, sizeof(compare_message),
                   "AP3216C b=%02X%02X%02X%02X%02X%02X m=%02X%02X%02X%02X%02X%02X s=%02X%02X%02X%02X%02X%02X",
                   burst_again[0], burst_again[1], burst_again[2],
                   burst_again[3], burst_again[4], burst_again[5],
                   bytewise_mem[0], bytewise_mem[1], bytewise_mem[2],
                   bytewise_mem[3], bytewise_mem[4], bytewise_mem[5],
                   bytewise_stop_start[0], bytewise_stop_start[1],
                   bytewise_stop_start[2], bytewise_stop_start[3],
                   bytewise_stop_start[4], bytewise_stop_start[5]);
    (void)App_LogMessage(compare_message);
#endif
    SensorMath_AP3216CData decoded = {0};
    const SensorMath_AP3216CStatus decode_status =
        SensorMath_DecodeAP3216C(data, &decoded);
    if (decode_status == SENSOR_MATH_AP3216C_INVALID_ARGUMENT)
    {
        return SENSOR2_INVALID;
    }
    reading->ir_raw = decoded.ir_raw;
    reading->lux_x100 = decoded.lux_x100;
    reading->proximity_raw = decoded.proximity_raw;
    if (decode_status == SENSOR_MATH_AP3216C_IR_OVERFLOW)
    {
        /* Do not expose channels as valid when the datasheet flags overflow. */
        return SENSOR2_IR_OVERFLOW;
    }
    /* Proximity is local obstruction/placement context only, never presence. */
    return SENSOR2_OK;
}

const char *Sensor2_StatusName(Sensor2_Status status)
{
    switch (status)
    {
    case SENSOR2_OK: return "OK";
    case SENSOR2_BUS_BUSY: return "BUS_BUSY";
    case SENSOR2_NACK: return "NACK";
    case SENSOR2_TIMEOUT: return "TIMEOUT";
    case SENSOR2_BUS_ERROR: return "BUS_ERROR";
    case SENSOR2_WHO_AM_I: return "WHO_AM_I";
    case SENSOR2_IR_OVERFLOW: return "IR_OVERFLOW";
    case SENSOR2_INVALID: return "INVALID";
    default: return "FAULT";
    }
}
