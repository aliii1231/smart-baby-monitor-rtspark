#ifndef RW007_ARP_DIAG_CONFIG_EXAMPLE_H
#define RW007_ARP_DIAG_CONFIG_EXAMPLE_H

/* Copy to rw007_arp_diag_config.h (ignored by Git) for a controlled test.
 * Configured-address mode requires a reserved local address and the actual
 * gateway. The separate rt_spark_wifi_arp_zero_probe environment does not
 * require a local address, but still needs the actual gateway. Keep the
 * gateway private; neither address is logged by the diagnostic. */
#define RW007_ARP_DIAG_CONFIGURED 0U
#define RW007_ARP_LOCAL_IPV4 { 0U, 0U, 0U, 0U }
#define RW007_ARP_GATEWAY_IPV4 { 0U, 0U, 0U, 0U }

#endif
