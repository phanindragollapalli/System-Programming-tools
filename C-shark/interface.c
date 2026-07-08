#include "main.h"

char *choose_interface(void)
{
    pcap_if_t *alldevs, *d;
    char errbuf[PCAP_ERRBUF_SIZE];

    printf("[C-Shark] The Command-Line Packet Predator\n");
    printf("==============================================\n");
    printf("[C-Shark] Searching for available interfaces... ");

    if (pcap_findalldevs(&alldevs, errbuf) == -1)
    {
        fprintf(stderr, "Failed: %s\n", errbuf);
        exit(EXIT_FAILURE);
    }

    if (!alldevs)
    {
        printf("None found.\n");
        exit(EXIT_FAILURE);
    }

    printf("Found!\n\n");

    int count = 0;
    for (d = alldevs; d; d = d->next)
        printf("%2d. %s%s%s\n", ++count, d->name,
               d->description ? " - " : "",
               d->description ? d->description : "");

    if (count == 0)
    {
        printf("No interfaces available.\n");
        pcap_freealldevs(alldevs);
        exit(EXIT_FAILURE);
    }

    char line[32];
    long choice = -1;
    while (1)
    {
        printf("\nSelect an interface to sniff (1-%d): ", count);
        if (!fgets(line, sizeof(line), stdin))
        {
            if (feof(stdin))
            {
                printf("\nExiting C-Shark.\n");
                pcap_freealldevs(alldevs);
                exit(EXIT_SUCCESS);
            }
            perror("fgets");
            continue;
        }
        choice = strtol(line, NULL, 10);
        if (choice < 1 || choice > count)
        {
            printf("Invalid choice.\n");
            continue;
        }
        break;
    }

    int idx = 1;
    for (d = alldevs; d; d = d->next, idx++)
    {
        if (idx == choice)
        {
            char *sel = strdup(d->name);
            pcap_freealldevs(alldevs);
            return sel; // caller frees
        }
    }

    pcap_freealldevs(alldevs);
    fprintf(stderr, "Unexpected error.\n");
    exit(EXIT_FAILURE);
}
