#include "main.h"

void handle_sigint(int sig)
{
    (void)sig;
    // printf("\n[!] Ctrl+C detected — stopping capture...\n");
    if (handle != NULL)
    {
        stop_capture = 1;
        pcap_breakloop(handle);
    }
}

void setup_signal_handlers(void)
{
    signal(SIGINT, handle_sigint);
}