#ifndef MAIN_H
#define MAIN_H

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _BSD_SOURCE
#define _BSD_SOURCE
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/types.h>
#include <stdint.h>
#include <pcap.h>
#include <net/ethernet.h>
#include <netinet/ip.h>
#include <netinet/ip6.h>
#include <netinet/tcp.h>
#include <netinet/udp.h>
#include <netinet/ip_icmp.h>
#include <net/if_arp.h>
#include <arpa/inet.h>
#include <time.h>
#include <netinet/if_ether.h>
#include <netinet/in.h>
#include <inttypes.h>
#include <netinet/ether.h>

#include "capture.h"
#include "interface.h"
#include "menu.h"
#include "signals.h"
#include "transport.h"

#endif // MAIN_H
