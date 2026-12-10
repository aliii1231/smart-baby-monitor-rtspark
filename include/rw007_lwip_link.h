#ifndef RW007_LWIP_LINK_H
#define RW007_LWIP_LINK_H

#include <stdint.h>

typedef struct {
    uint8_t requested;
    uint8_t applied;
} RwLwipLinkState;

void RwLwipLinkState_Request(RwLwipLinkState *state, uint8_t connected);
uint8_t RwLwipLinkState_Requested(const RwLwipLinkState *state);
void RwLwipLinkState_SetApplied(RwLwipLinkState *state, uint8_t connected);
uint8_t RwLwipLinkState_Applied(const RwLwipLinkState *state);

#endif
