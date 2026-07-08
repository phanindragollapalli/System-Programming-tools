#ifndef TRANSPORT_H
#define TRANSPORT_H

#include <stdint.h>

/* Caller should pass pointer to the IP header (IPv4) or IPv6 header,
   plus packet id and length info as available for printing context. */

/* Decode transport for IPv4: ip_header points to struct ip (netinet/ip.h) */
void decode_transport_ipv4(const unsigned char *ip_header, const unsigned char *packet_end);

/* Decode transport for IPv6: ip6_header points to struct ip6_hdr (netinet/ip6.h) */
void decode_transport_ipv6(const unsigned char *ip6_header, const unsigned char *packet_end);

/* Utility: get service name for well-known ports */
const char *port_to_service(uint16_t port);

void decode_layer4(const unsigned char *segment, size_t seg_len, uint8_t proto);

#endif /* TRANSPORT_H */
