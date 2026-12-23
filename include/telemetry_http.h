#ifndef TELEMETRY_HTTP_H
#define TELEMETRY_HTTP_H
#include <stddef.h>
#include <stdint.h>
#include "telemetry_snapshot.h"
int Telemetry_Format(char *out, size_t capacity, const char *host, unsigned port,
                     const char *device, const char *boot, uint32_t sequence,
                     uint32_t uptime, uint32_t tick_hz, const TelemetrySnapshot *s);
#endif
