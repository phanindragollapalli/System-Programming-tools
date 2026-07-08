#include "main.h"

pcap_t *handle = NULL; // actual definition (only here)
int stop_capture = 0;
packet_t packet_store[MAX_PACKETS];
unsigned int packet_count = 0;

void packet_handler(unsigned char *user, const struct pcap_pkthdr *h, const unsigned char *bytes)
{
    (void)user;
    static unsigned long pkt_id = 0;
    pkt_id++;

    // Store the packet for the current session
    store_packet(h, bytes);

    printf("-----------------------------------------\n");
    printf("Packet #%lu | Timestamp: %ld.%06ld | Length: %u bytes\n",
           pkt_id, (long)h->ts.tv_sec, (long)h->ts.tv_usec, h->caplen);

    // // Layer 2 decoding
    uint16_t eth_type = 0;
    print_ethernet_layer(bytes, &eth_type);
    // Layer 3 decoding
    decode_layer3(bytes, h, (int)pkt_id);
    fflush(stdout);
}

void start_sniffing(const char *iface)
{
    char errbuf[PCAP_ERRBUF_SIZE];
    handle = pcap_open_live(iface, BUFSIZ, 1, 1000, errbuf);
    if (!handle)
    {
        fprintf(stderr, "Error opening %s: %s\n", iface, errbuf);
        return;
    }
    free_packet_store(); // before starting a new capture
    printf("\n[C-Shark] Starting live capture on '%s' ... (Ctrl+C to stop)\n\n",
           iface);

    stop_capture = 0;
    pcap_loop(handle, -1, packet_handler, NULL);

    if (stop_capture)
    {
        printf("\n[!] Ctrl+C detected — stopping capture...\n");
        printf("\n[C-Shark] Capture stopped. Returning to menu...\n\n");
        stop_capture = 0;
    }
    else
    {
        printf("\n[C-Shark] Capture ended unexpectedly.\n");
    }

    pcap_close(handle);
    handle = NULL;
}

// Mapping common protocols to filter expressions
const char *get_filter_expr(int choice)
{
    switch (choice)
    {
    case 1:
        return "tcp port 80"; // HTTP
    case 2:
        return "tcp port 443"; // HTTPS
    case 3:
        return "udp port 53"; // DNS
    case 4:
        return "arp"; // ARP
    case 5:
        return "tcp"; // TCP
    case 6:
        return "udp"; // UDP
    default:
        return NULL;
    }
}

void start_sniffing_with_filter(const char *iface)
{
    int choice = 0;
    printf("\n[C-Shark] Select protocol filter:\n");
    printf("1. HTTP\n2. HTTPS\n3. DNS\n4. ARP\n5. TCP\n6. UDP\n");
    printf("Enter your choice: ");
    if (scanf("%d", &choice) != 1)
    {
        fprintf(stderr, "Invalid input.\n");
        while (getchar() != '\n')
            ; // clear input buffer
        return;
    }

    const char *filter_expr = get_filter_expr(choice);
    if (!filter_expr)
    {
        fprintf(stderr, "Invalid choice.\n");
        return;
    }

    char errbuf[PCAP_ERRBUF_SIZE];
    handle = pcap_open_live(iface, BUFSIZ, 1, 1000, errbuf);
    if (!handle)
    {
        fprintf(stderr, "Error opening interface %s: %s\n", iface, errbuf);
        return;
    }

    struct bpf_program fp;
    if (pcap_compile(handle, &fp, filter_expr, 0, PCAP_NETMASK_UNKNOWN) == -1)
    {
        fprintf(stderr, "Error compiling filter: %s\n", pcap_geterr(handle));
        pcap_close(handle);
        return;
    }

    if (pcap_setfilter(handle, &fp) == -1)
    {
        fprintf(stderr, "Error setting filter: %s\n", pcap_geterr(handle));
        pcap_freecode(&fp);
        pcap_close(handle);
        return;
    }
    pcap_freecode(&fp);
    free_packet_store(); // before starting a new capture
    printf("\n[C-Shark] Starting live capture on '%s' with filter '%s' (Ctrl+C to stop)...\n\n", iface, filter_expr);
    stop_capture = 0;
    pcap_loop(handle, -1, packet_handler, NULL);

    if (stop_capture)
    {
        printf("\n[!] Ctrl+C detected — stopping capture...\n");
        printf("\n[C-Shark] Filtered capture stopped.\n");
    }
    else
    {
        printf("\n[C-Shark] Capture ended unexpectedly.\n");
    }

    pcap_close(handle);
}

void print_ethernet_layer(const unsigned char *packet, uint16_t *eth_type)
{
    const struct ether_header *eth = (struct ether_header *)packet;

    // Print MAC addresses
    printf("L2 (Ethernet): Dst MAC: %02X:%02X:%02X:%02X:%02X:%02X | "
           "Src MAC: %02X:%02X:%02X:%02X:%02X:%02X | ",
           eth->ether_dhost[0], eth->ether_dhost[1], eth->ether_dhost[2],
           eth->ether_dhost[3], eth->ether_dhost[4], eth->ether_dhost[5],
           eth->ether_shost[0], eth->ether_shost[1], eth->ether_shost[2],
           eth->ether_shost[3], eth->ether_shost[4], eth->ether_shost[5]);

    *eth_type = ntohs(eth->ether_type);
    switch (*eth_type)
    {
    case ETHERTYPE_IP:
        printf("EtherType: IPv4 (0x0800)\n");
        break;
    case ETHERTYPE_IPV6:
        printf("EtherType: IPv6 (0x86DD)\n");
        break;
    case ETHERTYPE_ARP:
        printf("EtherType: ARP (0x0806)\n");
        break;
    default:
        printf("EtherType: Unknown (0x%04X)\n", *eth_type);
    }
}

// Helper: safe pointer arithmetic check
static int enough_bytes(const unsigned char *start, const unsigned char *end, size_t need)
{
    return (size_t)(end - start) >= need;
}

// Helper: print MAC address from a buffer of length 6
static void print_mac(const unsigned char *mac, char *out, size_t outlen)
{
    snprintf(out, outlen, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

// Helper: print IPv4 address
static void print_ipv4_addr(const void *addr, char *out, size_t outlen)
{
    inet_ntop(AF_INET, addr, out, (socklen_t)outlen);
}

// Helper: print IPv6 address
static void print_ipv6_addr(const void *addr, char *out, size_t outlen)
{
    inet_ntop(AF_INET6, addr, out, (socklen_t)outlen);
}

void decode_layer3(const unsigned char *packet, const struct pcap_pkthdr *pkthdr, int packet_id)
{
    const unsigned char *frame_end = packet + pkthdr->caplen;

    // Make sure we have an ethernet header
    if (!enough_bytes(packet, frame_end, sizeof(struct ether_header)))
    {
        printf("L3: Packet too short for Ethernet header\n");
        return;
    }
    const struct ether_header *eth = (const struct ether_header *)packet;
    uint16_t eth_type = ntohs(eth->ether_type);
    const unsigned char *l3 = packet + sizeof(struct ether_header);
    size_t l3_len = frame_end - l3;
    char srcbuf[INET6_ADDRSTRLEN], dstbuf[INET6_ADDRSTRLEN], macbuf[32];
    if (eth_type == ETHERTYPE_IP)
    {
        // IPv4
        if (!enough_bytes(l3, frame_end, sizeof(struct ip)))
        {
            printf("L3 (IPv4): packet too short for IPv4 header\n");
            return;
        }
        const struct ip *ip = (const struct ip *)l3;
        // header length in 32-bit words -> bytes
        unsigned int ihl_bytes = ip->ip_hl * 4;
        if (ihl_bytes < 20)
            ihl_bytes = 20; // sanity
        if (!enough_bytes(l3, frame_end, ihl_bytes))
        {
            printf("L3 (IPv4): truncated IPv4 header\n");
            return;
        }

        // Printable fields
        print_ipv4_addr(&ip->ip_src, srcbuf, sizeof(srcbuf));
        print_ipv4_addr(&ip->ip_dst, dstbuf, sizeof(dstbuf));

        const char *proto_str = "Unknown";
        if (ip->ip_p == IPPROTO_TCP)
            proto_str = "TCP";
        else if (ip->ip_p == IPPROTO_UDP)
            proto_str = "UDP";
        else if (ip->ip_p == IPPROTO_ICMP)
            proto_str = "ICMP";

        // Flags and fragment offset
        uint16_t ip_off = ntohs(ip->ip_off);
        int flags = (ip_off & IP_MF) ? 1 : 0; // more fragments flag
        int df = (ip_off & IP_DF) ? 1 : 0;    // don't fragment
        int mf = (ip_off & IP_MF) ? 1 : 0;
        uint16_t frag_offset = ip_off & IP_OFFMASK;
        printf("L3 (IPv4): Src IP: %s | Dst IP: %s | Protocol: %s (%u) |\n",
               srcbuf, dstbuf, proto_str, (unsigned)ip->ip_p);
        printf("TTL: %u\n", (unsigned)ip->ip_ttl);
        printf("ID: 0x%04X | Total Length: %u | Header Length: %u bytes\n",
               ntohs(ip->ip_id), ntohs(ip->ip_len), ihl_bytes);
        // Flags
        printf("Flags: [");
        int need_comma = 0;
        if (df)
        {
            if (need_comma)
                printf(",");
            printf("DF");
            need_comma = 1;
        }
        if (mf)
        {
            if (need_comma)
                printf(",");
            printf("MF");
            need_comma = 1;
        }
        if (!df && !mf) // df-> dont fragment, mf-> more fragments
        {
            printf("None");
        }
        printf("] | Fragment Offset: %u\n", frag_offset);
        // printf("-----------------------------------------\n");
        const unsigned char *l4 = l3 + ihl_bytes;
        size_t l4_len = frame_end - l4;
        decode_layer4(l4, l4_len, ip->ip_p);
    }
    else if (eth_type == ETHERTYPE_IPV6)
    {
        // IPv6
        if (!enough_bytes(l3, frame_end, sizeof(struct ip6_hdr)))
        {
            printf("L3 (IPv6): packet too short for IPv6 header\n");
            return;
        }
        const struct ip6_hdr *ip6 = (const struct ip6_hdr *)l3;

        print_ipv6_addr(&ip6->ip6_src, srcbuf, sizeof(srcbuf));
        print_ipv6_addr(&ip6->ip6_dst, dstbuf, sizeof(dstbuf));

        // Extract flow, traffic class, version
        uint32_t vtcflow = ntohl(*(const uint32_t *)l3); // first 4 bytes: vtcflow
        unsigned int version = (vtcflow >> 28) & 0xF;
        unsigned int traffic_class = (vtcflow >> 20) & 0xFF;
        unsigned int flow_label = vtcflow & 0xFFFFF;

        uint16_t payload_len = ntohs(ip6->ip6_plen);
        unsigned int next_header = ip6->ip6_nxt;
        const char *next_str = "Unknown";
        if (next_header == IPPROTO_TCP)
            next_str = "TCP";
        else if (next_header == IPPROTO_UDP)
            next_str = "UDP";

        printf("L3 (IPv6): Src IP: %s | Dst IP: %s\n", srcbuf, dstbuf);
        printf("Next Header: %s (%u) | Hop Limit: %u | Traffic Class: %u | Flow Label: 0x%05X | Payload Length: %u\n",
               next_str, next_header, (unsigned)ip6->ip6_hlim, traffic_class, flow_label, payload_len);
        const unsigned char *l4 = l3 + sizeof(struct ip6_hdr);
        size_t l4_len = frame_end - l4;
        decode_layer4(l4, l4_len, ip6->ip6_nxt);
    }
    else if (eth_type == ETHERTYPE_ARP)
    {
        // ARP: ensure room for ether_arp struct
        if (!enough_bytes(l3, frame_end, sizeof(struct ether_arp)))
        {
            printf("L3 (ARP): packet too short for ARP\n");
            return;
        }
        const struct ether_arp *ea = (const struct ether_arp *)l3;

        // ARP header fields are inside ea->arp_hrd, ea->arp_pro, ea->arp_hln, ea->arp_pln, ea->arp_op
        uint16_t op = ntohs(ea->ea_hdr.ar_op);
        uint16_t hrd = ntohs(ea->ea_hdr.ar_hrd);
        uint16_t pro = ntohs(ea->ea_hdr.ar_pro);
        uint8_t hln = ea->ea_hdr.ar_hln;
        uint8_t pln = ea->ea_hdr.ar_pln;

        const char *op_str = "Unknown";
        if (op == ARPOP_REQUEST)
            op_str = "Request (1)";
        else if (op == ARPOP_REPLY)
            op_str = "Reply (2)";
        else
        {
            static char tmp[32];
            snprintf(tmp, sizeof(tmp), "Op %u", op);
            op_str = tmp;
        }

        char sha[32], tha[32], spa[64], tpa[64];
        memset(sha, 0, sizeof(sha));
        memset(tha, 0, sizeof(tha));
        memset(spa, 0, sizeof(spa));
        memset(tpa, 0, sizeof(tpa));

        // hardware (MAC) addresses are ea->arp_sha and ea->arp_tha (6 bytes each for Ethernet)
        if (hln == 6)
        {
            print_mac(ea->arp_sha, sha, sizeof(sha));
            print_mac(ea->arp_tha, tha, sizeof(tha));
        }
        else
        {
            snprintf(sha, sizeof(sha), "hwlen=%u", hln);
            snprintf(tha, sizeof(tha), "hwlen=%u", hln);
        }

        // protocol (usually IPv4 addresses)
        if (pln == 4)
        {
            struct in_addr saddr, taddr;
            memcpy(&saddr, ea->arp_spa, 4);
            memcpy(&taddr, ea->arp_tpa, 4);
            print_ipv4_addr(&saddr, spa, sizeof(spa));
            print_ipv4_addr(&taddr, tpa, sizeof(tpa));
        }
        else
        {
            snprintf(spa, sizeof(spa), "protomap len=%u", pln);
            snprintf(tpa, sizeof(tpa), "protomap len=%u", pln);
        }
        printf("L3 (ARP): Operation: %s | Sender IP: %s | Target IP: %s\n",
               op_str, spa, tpa);
        printf("Sender MAC: %s | Target MAC: %s\n", sha, tha);
        printf("HW Type: %u | Proto Type: 0x%04X | HW Len: %u | Proto Len: %u\n",
               hrd, pro, hln, pln);
    }
}

void decode_layer4(const unsigned char *segment, size_t seg_len, uint8_t proto)
{
    if (proto == IPPROTO_TCP)
    {
        if (seg_len < sizeof(struct tcphdr))
        {
            printf("L4 (TCP): Truncated TCP header\n");
            return;
        }
        const struct tcphdr *tcp = (const struct tcphdr *)segment;
        uint16_t sport = ntohs(tcp->th_sport);
        uint16_t dport = ntohs(tcp->th_dport);
        // Identify common protocols
        const char *proto1 = "";
        const char *proto2 = "";
        if (sport == 80)
        {
            proto1 = "HTTP";
        }
        else if (sport == 443)
        {
            proto1 = "HTTPS";
        }
        else if (sport == 53)
        {
            proto1 = "DNS";
        }
        if (dport == 80)
        {
            proto2 = "HTTP";
        }
        else if (dport == 443)
        {
            proto2 = "HTTPS";
        }
        else if (dport == 53)
        {
            proto2 = "DNS";
        }

        // TCP header length (in bytes)
        unsigned int header_len = tcp->th_off * 4;

        // Decode flags
        printf("L4 (TCP): Src Port: %u", sport);
        if (*proto1)
        {
            printf(" (%s)", proto1);
        }
        // print Dst port
        printf(" | Dst Port:  %u", dport);
        if (*proto2)
        {
            printf(" (%s)", proto2);
        }
        printf("Seq: %u | Ack: %u | ",
               ntohl(tcp->th_seq), ntohl(tcp->th_ack));

        printf("Flags: [");
        int first = 1;
        if (tcp->th_flags & TH_SYN)
        {
            printf("%sSYN", first ? "" : " ,");
            first = 0;
        }
        if (tcp->th_flags & TH_ACK)
        {
            printf("%sACK", first ? "" : " ,");
            first = 0;
        }
        if (tcp->th_flags & TH_FIN)
        {
            printf("%sFIN", first ? "" : " ,");
            first = 0;
        }
        if (tcp->th_flags & TH_RST)
        {
            printf("%sRST", first ? "" : " ,");
            first = 0;
        }
        if (tcp->th_flags & TH_PUSH)
        {
            printf("%sPSH", first ? "" : " ,");
            first = 0;
        }
        if (tcp->th_flags & TH_URG)
        {
            printf("%sURG", first ? "" : " ,");
            first = 0;
        }
        if (first)
            printf("None");
        printf("]\n");

        printf("Window: %u | Checksum: 0x%04X | Header Length: %u bytes\n",
               ntohs(tcp->th_win), ntohs(tcp->th_sum), tcp->th_off * 4);
        header_len = tcp->th_off * 4;
        if (seg_len > header_len)
        {
            const unsigned char *payload = segment + header_len;
            size_t payload_len = seg_len - header_len;
            decode_layer7(payload, payload_len, sport, dport);
        }
        else
        {
            printf("L7 (Payload): None\n");
        }
    }
    else if (proto == IPPROTO_UDP)
    {
        if (seg_len < sizeof(struct udphdr))
        {
            printf("L4 (UDP): Truncated UDP header\n");
            return;
        }
        const struct udphdr *udp = (const struct udphdr *)segment;
        uint16_t sport = ntohs(udp->uh_sport);
        uint16_t dport = ntohs(udp->uh_dport);
        uint16_t len = ntohs(udp->uh_ulen);

        const char *sname = (sport == 53)    ? "DNS"
                            : (sport == 80)  ? "HTTP"
                            : (sport == 443) ? "HTTPS"
                                             : "";
        const char *dname = (dport == 53)    ? "DNS"
                            : (dport == 80)  ? "HTTP"
                            : (dport == 443) ? "HTTPS"
                                             : "";

        printf("L4 (UDP): Src Port: %u", sport);
        if (strlen(sname) > 0)
        {
            printf(" (%s)", sname);
        }

        printf(" | Dst Port: %u", dport);
        if (strlen(dname) > 0)
        {
            printf(" (%s)", dname);
        }

        printf(" | Length: %u | Checksum: 0x%04X\n",
               len, ntohs(udp->uh_sum));

        size_t header_len = sizeof(struct udphdr);
        if (seg_len > header_len)
        {
            const unsigned char *payload = segment + header_len;
            size_t payload_len = seg_len - header_len;
            decode_layer7(payload, payload_len, sport, dport);
        }
        else
        {
            printf("L7 (Payload): None\n");
        }
    }
}

void decode_layer7(const unsigned char *payload, size_t payload_len,
                   uint16_t sport, uint16_t dport)
{
    if (payload_len == 0)
    {
        printf("L7 (Payload): No data\n");
        return;
    }

    // Identify protocol based on port
    const char *proto = "Unknown";
    uint16_t port = (sport < dport) ? sport : dport;
    if (port == 80)
        proto = "HTTP";
    else if (port == 443)
        proto = "HTTPS/TLS";
    else if (port == 53)
        proto = "DNS";

    printf("L7 (Payload): Identified as %s on port %u - %zu bytes\n",
           proto, port, payload_len);

    // Display up to first 64 bytes in hex + ASCII
    size_t to_show = payload_len < 64 ? payload_len : 64;
    printf("Data (first %zu bytes):\n", to_show);

    for (size_t i = 0; i < to_show; i++)
    {
        // Print hex part
        printf("%02X ", payload[i]);
        if ((i + 1) % 16 == 0 || i + 1 == to_show)
        {
            // Padding for last line hex spacing
            int pad = (int)(16 - ((i + 1) % 16));
            if (pad != 16 && i + 1 == to_show)
                for (int p = 0; p < pad; p++)
                    printf("   ");

            // Print ASCII part
            printf(" ");
            size_t line_start = i - ((i) % 16);
            size_t line_end = (i + 1 < to_show) ? (i + 1) : to_show;
            for (size_t j = line_start; j < line_end; j++)
            {
                unsigned char c = payload[j];
                printf("%c", (c >= 32 && c <= 126) ? c : '.');
            }
            printf("\n");
        }
    }
}

// Store a packet (make a copy in memory)
void store_packet(const struct pcap_pkthdr *pkthdr, const unsigned char *packet)
{
    if (packet_count >= MAX_PACKETS)
    {
        // Optional: overwrite oldest packet (circular buffer)
        free(packet_store[0].data);
        memmove(&packet_store[0], &packet_store[1], (MAX_PACKETS - 1) * sizeof(packet_t));
        packet_count--;
    }

    packet_store[packet_count].header = *pkthdr;
    packet_store[packet_count].data = malloc(pkthdr->caplen);
    if (!packet_store[packet_count].data)
    {
        fprintf(stderr, "Memory allocation failed for packet storage\n");
        return;
    }
    memcpy(packet_store[packet_count].data, packet, pkthdr->caplen);
    packet_count++;
}

// Free memory from the previous session
void free_packet_store(void)
{
    for (unsigned int i = 0; i < packet_count; i++)
    {
        free(packet_store[i].data);
        packet_store[i].data = NULL;
    }
    packet_count = 0;
}

// void inspect_last_session()
// {
//     if (packet_count == 0)
//     {
//         printf("No packets captured in the last session.\n");
//         return;
//     }

//     for (unsigned int i = 0; i < packet_count; i++)
//     {
//         uint16_t eth_type = 0;
//         uint16_t sport = 0, dport = 0;
//         size_t l3_offset = sizeof(struct ether_header);
//         size_t l4_len = 0;
//         uint8_t proto = 0;
//         const unsigned char *payload = NULL;
//         size_t payload_len = 0;
//         printf("-----------------------------------------\n");
//         printf("Packet #%u | Timestamp: %ld.%06ld | Length: %u bytes\n",
//                i + 1,
//                (long)packet_store[i].header.ts.tv_sec,
//                (long)packet_store[i].header.ts.tv_usec,
//                packet_store[i].header.caplen);

//         // Call your existing decoding functions:
//         print_ethernet_layer(packet_store[i].data, &eth_type);               // Layer 2
//         decode_layer3(packet_store[i].data, &packet_store[i].header, i + 1); // Layer 3
//         decode_layer4(packet_store[i].data + l3_offset, l4_len, proto);      // Layer 4
//         decode_layer7(payload, payload_len, sport, dport);                   // Layer 7
//     }
//     printf("-----------------------------------------\n");
// }

// void inspect_last_session(void)
// {
//     if (packet_count == 0)
//     {
//         printf("\nNo packets captured in the last session.\n");
//         return;
//     }

//     printf("\n=== Captured Packets Summary ===\n");
//     for (unsigned int i = 0; i < packet_count; i++)
//     {
//         print_packet_summary(i);
//     }

//     printf("\nEnter the Packet ID to inspect in detail (1-%u): ", packet_count);
//     unsigned int id;
//     if (scanf("%u", &id) != 1 || id < 1 || id > packet_count)
//     {
//         printf("Invalid input.\n");
//         while (getchar() != '\n'); // clear stdin
//         return;
//     }

//     print_packet_details(id - 1);
// }

void inspect_last_session(void)
{
    if (packet_count == 0)
    {
        printf("\nNo packets captured in the last session.\n");
        return;
    }

    printf("\n=== Captured Packets Summary ===\n");
    for (unsigned int i = 0; i < packet_count; i++)
    {
        print_packet_summary(i);
    }

    printf("\nEnter the Packet ID to inspect in detail (1-%u): ", packet_count);
    unsigned int id;

    // Try reading the packet ID
    if (scanf("%u", &id) != 1 || id < 1 || id > packet_count)
    {
        printf("Invalid input.\n");
        while (getchar() != '\n')
            ; // clear invalid input
        return;
    }

    //  Clear the newline after valid input to avoid issues when returning to menu
    while (getchar() != '\n')
        ;

    // Print detailed packet info
    print_packet_details(id - 1);
}

void print_packet_summary(unsigned int index)
{
    if (index >= packet_count)
        return;

    struct pcap_pkthdr *hdr = &packet_store[index].header;
    printf("Packet #%u | Timestamp: %.6f | Length: %u bytes\n",
           index + 1,
           hdr->ts.tv_sec + hdr->ts.tv_usec / 1000000.0,
           hdr->len);
}

void print_hex_dump(const unsigned char *data, size_t length)
{
    for (size_t i = 0; i < length; i += 16)
    {
        printf("%04zx  ", i);
        for (size_t j = 0; j < 16 && i + j < length; j++)
            printf("%02X ", data[i + j]);

        printf(" ");
        for (size_t j = 0; j < 16 && i + j < length; j++)
        {
            unsigned char c = data[i + j];
            printf("%c", (c >= 32 && c <= 126) ? c : '.');
        }
        printf("\n");
    }
}

void print_packet_details(unsigned int index)
{
    if (index >= packet_count)
    {
        printf("Invalid packet ID.\n");
        return;
    }

    printf("\n-----------------------------------------\n");
    printf("In-Depth Analysis of Packet #%u\n", index + 1);
    printf("-----------------------------------------\n");

    const struct pcap_pkthdr *hdr = &packet_store[index].header;
    const unsigned char *data = packet_store[index].data;

    printf("Timestamp: %.6f\n", hdr->ts.tv_sec + hdr->ts.tv_usec / 1000000.0);
    printf("Captured Length: %u | Original Length: %u\n",
           hdr->caplen, hdr->len);

    // Decode Layers 2/3/4/7 using existing functions
    uint16_t eth_type = 0;
    print_ethernet_layer(data, &eth_type);

    // Use your unified L3/L4 decoding function
    decode_layer3(data, hdr, index + 1);

    // Print full hex dump of the packet
    printf("\n--- Full Hex Dump ---\n");
    print_hex_dump(data, hdr->caplen);
}
