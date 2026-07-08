#ifndef INTERFACE_H
#define INTERFACE_H

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include <sys/types.h>
#include <pcap.h>
#include <stdlib.h>
#include <string.h>

// Finds available network interfaces and returns the user-selected one.
// The caller is responsible for freeing the returned string.
char *choose_interface(void);

#endif // INTERFACE_H
