#ifndef CAPTURE_H
#define CAPTURE_H

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include <sys/types.h>
#include <pcap.h>
#include <stdint.h>
#include <netinet/in.h>

#define MAX_PACKETS 10000
typedef struct
{
    struct pcap_pkthdr header;
    unsigned char *data; // dynamically allocated copy of packet
} packet_t;

// Global storage for the current session
extern packet_t packet_store[MAX_PACKETS];
extern unsigned int packet_count;

// Function prototypes
void store_packet(const struct pcap_pkthdr *pkthdr, const unsigned char *packet);
void free_packet_store(void);

extern pcap_t *handle;   // global capture handle
extern int stop_capture; // flag for stopping

// Packet handler callback
void packet_handler(unsigned char *user, const struct pcap_pkthdr *h, const unsigned char *bytes);
// Start sniffing function
void start_sniffing(const char *iface);
// Print Ethernet layer details
void print_ethernet_layer(const unsigned char *packet, uint16_t *eth_type);
// Decode Layer 3 based on EtherType
void decode_layer3(const unsigned char *packet, const struct pcap_pkthdr *pkthdr, int packet_id);
// Decode Layer 4 (transport layer) based on protocol
void decode_layer4(const unsigned char *segment, size_t seg_len, uint8_t proto);
// Decode Layer 7 (application layer) based on ports
void decode_layer7(const unsigned char *payload, size_t payload_len, uint16_t sport, uint16_t dport);
// Start sniffing with a filter
void start_sniffing_with_filter(const char *iface);
// Get filter expression based on user choice
const char *get_filter_expr(int choice);
// Inspect packets from the last session
void inspect_last_session();
// Free memory allocated for packets in the last session
void free_packet_store(void);
// Store a captured packet
void store_packet(const struct pcap_pkthdr *pkthdr, const unsigned char *packet);
// Print summary of a packet
void print_packet_summary(unsigned int index);
// Print detailed info of a packet
void print_packet_details(unsigned int index);
// Print hex dump of data
void print_hex_dump(const unsigned char *data, size_t length);

#endif // CAPTURE_H
