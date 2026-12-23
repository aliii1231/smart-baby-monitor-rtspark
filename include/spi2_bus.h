#ifndef SPI2_BUS_H
#define SPI2_BUS_H
#include "rw007_transport.h"
#include "FreeRTOS.h"
#include "task.h"
RwStatus Spi2Bus_InitAndReset(TaskHandle_t worker);
unsigned Spi2Bus_Pg11(void);
unsigned Spi2Bus_LastHalStatus(void);
const RwIo *Spi2Bus_Io(void);
uint32_t Spi2Bus_ClockHz(void);
uint32_t Spi2Bus_IrqCount(void);
uint32_t Spi2Bus_IrqLastTick(void);
uint32_t Spi2Bus_Pclk1Hz(void);
uint32_t Spi2Bus_Cr1(void);
unsigned Spi2Bus_ReadyLevel(void);
#endif
