#include "i2c2_sensors.h"

#include "FreeRTOS.h"
#include "sensor_math.h"
#include "task.h"

#define AP3216C_ADDRESS       0x1EU
#define AP3216C_REG_SYSTEM    0x00U
#define AP3216C_REG_IR_L      0x0AU
#define AP3216C_REG_ALS_CFG   0x10U
#define AP3216C_REG_ALS_GAIN  0x30U
#define AP3216C_REG_ALS_RANGE1 0x00U
#define AP3216C_IR_OF         0x40U

#define ICM20608_ADDRESS      0x68U
#define ICM20608_REG_ACCEL_XH 0x3BU
#define ICM20608_REG_PWR_MGMT1 0x6BU
#define ICM20608_REG_GYRO_CFG 0x1BU
#define ICM20608_REG_ACCEL_CFG 0x1CU
#define ICM20608_REG_WHO_AM_I 0x75U
#define ICM20608_WHO_AM_I_EXPECTED 0xAFU
#define ICM20608_ACCEL_LSB_PER_G 16384
#define ICM20608_GYRO_LSB_PER_DPS 131 /* FS_SEL=0, +/-250 degrees/s. */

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
    uint8_t data[6];
    const Sensor2_Status status = MapBus(I2C2_Read(AP3216C_ADDRESS,
                                                    AP3216C_REG_IR_L,
                                                    data, sizeof(data)));
    if (status != SENSOR2_OK)
    {
        device->initialized = 0U;
        return status;
    }
    reading->ir_raw = (uint16_t)data[0] | ((uint16_t)data[1] << 8U);
    const uint16_t als = (uint16_t)data[2] | ((uint16_t)data[3] << 8U);
    const uint8_t ir_overflow = (uint8_t)(data[5] & AP3216C_IR_OF);
    if (ir_overflow != 0U)
    {
        /* Per the requested validity rule, invalidate ALS and proximity too. */
        reading->lux_x100 = 0U;
        reading->proximity_raw = 0U;
        return SENSOR2_IR_OVERFLOW;
    }
    reading->lux_x100 = SensorMath_LuxX100(als);
    /* Proximity is local obstruction/placement context only, never presence. */
    reading->proximity_raw = (uint16_t)data[4] |
                             ((uint16_t)(data[5] & 0x03U) << 8U);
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
