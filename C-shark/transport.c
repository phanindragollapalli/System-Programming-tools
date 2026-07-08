#include "main.h"
#include <stdio.h>
#include <netinet/in.h> /* for IPPROTO_TCP/UDP */
#include <arpa/inet.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>

/* Map a few common ports to names */
const char *port_to_service(uint16_t port)
{
    switch (port)
    {
    case 80:
        return "HTTP";
    case 443:
        return "HTTPS";
    case 53:
        return "DNS";
    case 22:
        return "SSH";
    case 25:
        return "SMTP";
    case 123:
        return "NTP";
    default:
        return NULL;
    }
}

static void print_ports_and_service(uint16_t sport, uint16_t dport)
{
    const char *s_svc = port_to_service(sport);
    const char *d_svc = port_to_service(dport);

    if (s_svc && d_svc && strcmp(s_svc, d_svc) == 0)
    {
        printf("%u (%s) -> %u (%s)", sport, s_svc, dport, d_svc);
    }
    else if (s_svc)
    {
        printf("%u (%s) -> %u", sport, s_svc, dport);
    }
    else if (d_svc)
    {
        printf("%u -> %u (%s)", sport, dport, d_svc);
    }
    else
    {
        printf("%u -> %u", sport, dport);
    }
}

/* Decode and print TCP header info (given pointer to tcp header and available bytes) */
/* Read big-endian 16/32-bit values from byte buffer */
static inline uint16_t be16(const unsigned char *p)
{
    return (uint16_t)p[0] << 8 | (uint16_t)p[1];
}

static inline uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/* Decode and print TCP header info (given pointer to tcp header bytes and available bytes) */
static void decode_and_print_tcp(const unsigned char *tcp_start, const unsigned char *packet_end)
{
    if (!tcp_start)
        return;

    /* ensure at least the minimum TCP header is present */
    if (tcp_start + 20 > packet_end)
    {
        printf("L4 (TCP): packet truncated (no full TCP header)\n");
        return;
    }

    uint16_t sport = be16(tcp_start);
    uint16_t dport = be16(tcp_start + 2);
    uint32_t seq = be32(tcp_start + 4);
    uint32_t ack = be32(tcp_start + 8);

    /* data offset is high 4 bits of byte 12 */
    unsigned int th_off = tcp_start[12] >> 4;
    unsigned int header_len_bytes = th_off * 4;

    unsigned char flags = tcp_start[13];
    char flags_buf[128] = {0};
    int pos = 0;
    if (flags & 0x01) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "FIN,");
    if (flags & 0x02) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "SYN,");
    if (flags & 0x04) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "RST,");
    if (flags & 0x08) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "PSH,");
    if (flags & 0x10) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "ACK,");
    if (flags & 0x20) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "URG,");
    if (flags & 0x40) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "ECE,");
    if (flags & 0x80) pos += snprintf(flags_buf + pos, sizeof(flags_buf) - pos, "CWR,");
    if (pos > 0 && flags_buf[pos - 1] == ',')
        flags_buf[pos - 1] = '\0';
    else if (pos == 0)
        strcpy(flags_buf, "None");

    uint16_t window = be16(tcp_start + 14);
    uint16_t checksum = be16(tcp_start + 16);

    /* Printing (caller is responsible for L2/L3 context printing) */
    printf("L4 (TCP): Src Port: ");
    print_ports_and_service(sport, dport);
    printf(" | Seq: %" PRIu32 " | Ack: %" PRIu32 " | Flags: [%s]\n", seq, ack, flags_buf);
    printf("         Window: %u | Checksum: 0x%04X | Header Length: %u bytes\n",
           window, checksum, header_len_bytes);

    /* safety: avoid reading beyond packet_end */
    const unsigned char *payload = tcp_start + header_len_bytes;
    if (payload > packet_end)
        payload = packet_end;
    size_t payload_len = packet_end - payload;
    (void)payload_len; /* L7 printing handled elsewhere */
}

/* Decode and print UDP header info (pointer to udp header and available bytes) */
/* Decode and print UDP header info (pointer to udp header bytes) */
static void decode_and_print_udp(const unsigned char *udp_start)
{
    if (!udp_start)
        return;

    uint16_t sport = be16(udp_start);
    uint16_t dport = be16(udp_start + 2);
    uint16_t len = be16(udp_start + 4);
    uint16_t checksum = be16(udp_start + 6);

    printf("L4 (UDP): Src Port: ");
    print_ports_and_service(sport, dport);
    printf(" | Length: %u | Checksum: 0x%04X\n", len, checksum);
}

/* IPv4 transport decode entry */
void decode_transport_ipv4(const unsigned char *ip_header, const unsigned char *packet_end)
{
    if (!ip_header)
        return;

    /* IPv4 header: first byte has version(4 bits) and IHL(4 bits) */
    int ihl = (ip_header[0] & 0x0F) * 4;
    uint8_t proto = ip_header[9];

    const unsigned char *transport = ip_header + ihl;
    if (transport >= packet_end)
    {
        printf("L4: no transport header (packet truncated)\n");
        return;
    }

    if (proto == IPPROTO_TCP)
    {
        decode_and_print_tcp(transport, packet_end);
    }
    else if (proto == IPPROTO_UDP)
    {
        decode_and_print_udp(transport);
    }
    else
    {
        printf("L4: Protocol %u (not TCP/UDP) - skipping L4 decode\n", proto);
    }
}

/* IPv6 transport decode entry */
void decode_transport_ipv6(const unsigned char *ip6_header, const unsigned char *packet_end)
{
    if (!ip6_header)
        return;

    /* IPv6 base header is 40 bytes; next header is at offset 6 */
    const unsigned char *ip6 = ip6_header;
    uint8_t nxt = ip6[6];
    const unsigned char *transport = ip6_header + 40;

    /* NOTE: this ignores IPv6 extension headers — if an ext header exists,
       nxt will not be TCP/UDP and we'll skip, which is acceptable here. */
    if (transport >= packet_end)
    {
        printf("L4: no transport header (packet truncated)\n");
        return;
    }

    if (nxt == IPPROTO_TCP)
    {
        decode_and_print_tcp(transport, packet_end);
    }
    else if (nxt == IPPROTO_UDP)
    {
        decode_and_print_udp(transport);
    }
    else
    {
        printf("L4: Next Header %u (not TCP/UDP) - skipping L4 decode\n", nxt);
    }
}
