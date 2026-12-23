#ifndef NETWORK_EVENT_DELIVERY_H
#define NETWORK_EVENT_DELIVERY_H

#include "FreeRTOS.h"
#include "rw007_lwip_netif.h"

BaseType_t NetworkEventDelivery_Start(RwLwipNetif *netif);
void NetworkEventDelivery_SetBootId(const uint32_t words[4]);

#endif
