#include "rw007_lwip_link.h"

void RwLwipLinkState_Request(RwLwipLinkState *state, uint8_t connected)
{
    if (state != 0) state->requested = connected != 0U ? 1U : 0U;
}

uint8_t RwLwipLinkState_Requested(const RwLwipLinkState *state)
{
    return state != 0 ? state->requested : 0U;
}

void RwLwipLinkState_SetApplied(RwLwipLinkState *state, uint8_t connected)
{
    if (state != 0) state->applied = connected != 0U ? 1U : 0U;
}

uint8_t RwLwipLinkState_Applied(const RwLwipLinkState *state)
{
    return state != 0 ? state->applied : 0U;
}
