#ifndef NETWORK_EVENT_CONFIG_EXAMPLE_H
#define NETWORK_EVENT_CONFIG_EXAMPLE_H

/* Copy to network_event_config.h (git-ignored) and set a trusted LAN host. */
#define NETWORK_EVENT_ENABLED              0
#define NETWORK_EVENT_BACKEND_IPV4         "0.0.0.0"
#define NETWORK_EVENT_BACKEND_PORT         8000U
#define NETWORK_EVENT_PATH                "/events"
#define NETWORK_EVENT_TIMEOUT_MS          5000U
/* The rt_spark_phase6_telemetry build enables periodic telemetry. */
#define NETWORK_TELEMETRY_DEVICE_ID       "rtspark-01"

#endif
