#ifndef I2C2_SENSORS_H
#define I2C2_SENSORS_H

#include "i2c2_bus.h"

#include <stdint.h>

typedef enum
{
    SENSOR2_OK = 0,
    SENSOR2_BUS_BUSY,
    SENSOR2_NACK,
    SENSOR2_TIMEOUT,
    SENSOR2_BUS_ERROR,
    SENSOR2_WHO_AM_I,
    SENSOR2_IR_OVERFLOW,
    SENSOR2_INVALID
} Sensor2_Status;

typedef struct
{
    int16_t ax_raw;
    int16_t ay_raw;
    int16_t az_raw;
    int16_t gx_raw;
    int16_t gy_raw;
    int16_t gz_raw;
    int32_t ax_mg;
    int32_t ay_mg;
    int32_t az_mg;
    int32_t gx_dps_x100;
    int32_t gy_dps_x100;
    int32_t gz_dps_x100;
    uint16_t tilt_cdeg;
} ICM20608_Reading;

typedef struct
{
    uint32_t lux_x100;
    uint16_t proximity_raw;
    uint16_t ir_raw;
} AP3216C_Reading;

typedef struct
{
    uint8_t initialized;
    uint8_t who_am_i;
} ICM20608_Device;

typedef struct
{
    uint8_t initialized;
} AP3216C_Device;

void ICM20608_DeviceInit(ICM20608_Device *device);
Sensor2_Status ICM20608_Initialize(ICM20608_Device *device);
Sensor2_Status ICM20608_Read(ICM20608_Device *device,
                             ICM20608_Reading *reading);
uint8_t ICM20608_WhoAmI(const ICM20608_Device *device);

void AP3216C_DeviceInit(AP3216C_Device *device);
Sensor2_Status AP3216C_Initialize(AP3216C_Device *device);
Sensor2_Status AP3216C_Read(AP3216C_Device *device, AP3216C_Reading *reading);

const char *Sensor2_StatusName(Sensor2_Status status);

#endif
