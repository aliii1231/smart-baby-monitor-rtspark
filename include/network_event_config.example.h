#ifndef NETWORK_EVENT_CONFIG_EXAMPLE_H
#define NETWORK_EVENT_CONFIG_EXAMPLE_H

/* Copy to network_event_config.h (git-ignored) and set a trusted LAN host. */
#define NETWORK_EVENT_ENABLED              0
#define NETWORK_EVENT_BACKEND_IPV4         "0.0.0.0"
#define NETWORK_EVENT_BACKEND_PORT         8080U
#define NETWORK_EVENT_PATH                "/events"
#define NETWORK_EVENT_TIMEOUT_MS          5000U

#endif
