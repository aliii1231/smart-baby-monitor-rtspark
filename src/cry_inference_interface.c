#include "cry_inference_interface.h"

void CryInference_Init(CryInferenceInterface *interface_state,
                       CryInferenceProvider provider, void *context,
                       uint8_t approved_for_alerts)
{
    if (interface_state == NULL)
        return;
    interface_state->provider = provider;
    interface_state->context = context;
    interface_state->approved_for_alerts = approved_for_alerts != 0U ? 1U : 0U;
}

CryInferenceStatus CryInference_Run(const CryInferenceInterface *interface_state,
                                    const int16_t *samples,
                                    size_t sample_count,
                                    float *cry_score)
{
    if (interface_state == NULL || interface_state->provider == NULL)
        return CRY_INFERENCE_DISABLED;
    if (interface_state->approved_for_alerts == 0U)
        return CRY_INFERENCE_PENDING_APPROVAL;
    if (samples == NULL || sample_count == 0U || cry_score == NULL)
        return CRY_INFERENCE_INVALID_INPUT;
    return interface_state->provider(samples, sample_count, cry_score,
                                     interface_state->context) != 0
               ? CRY_INFERENCE_OK : CRY_INFERENCE_PROVIDER_ERROR;
}

uint8_t CryInference_AlertAllowed(const CryInferenceInterface *interface_state,
                                  CryInferenceStatus status,
                                  uint8_t confirmed_cry)
{
    return (uint8_t)(interface_state != NULL &&
                     interface_state->provider != NULL &&
                     interface_state->approved_for_alerts != 0U &&
                     status == CRY_INFERENCE_OK && confirmed_cry != 0U);
}
