#ifndef CRY_INFERENCE_INTERFACE_H
#define CRY_INFERENCE_INTERFACE_H

#include <stddef.h>
#include <stdint.h>

typedef int (*CryInferenceProvider)(const int16_t *samples,
                                   size_t sample_count,
                                   float *cry_score,
                                   void *context);

typedef enum
{
    CRY_INFERENCE_OK = 0,
    CRY_INFERENCE_DISABLED,
    CRY_INFERENCE_PENDING_APPROVAL,
    CRY_INFERENCE_INVALID_INPUT,
    CRY_INFERENCE_PROVIDER_ERROR
} CryInferenceStatus;

typedef struct
{
    CryInferenceProvider provider;
    void *context;
    uint8_t approved_for_alerts;
} CryInferenceInterface;

void CryInference_Init(CryInferenceInterface *interface_state,
                       CryInferenceProvider provider, void *context,
                       uint8_t approved_for_alerts);
CryInferenceStatus CryInference_Run(const CryInferenceInterface *interface_state,
                                    const int16_t *samples,
                                    size_t sample_count,
                                    float *cry_score);
uint8_t CryInference_AlertAllowed(const CryInferenceInterface *interface_state,
                                  CryInferenceStatus status,
                                  uint8_t confirmed_cry);

#endif
