#include "main.h"

void main_menu(const char *iface)
{
    // char line[32];
    while (1)
    {
        printf("\n[C-Shark] Interface '%s' selected. What's next?\n", iface);
        printf("1. Start Sniffing (All Packets)\n");
        printf("2. Start Sniffing (With Filters)\n");
        printf("3. Inspect Last Session\n");
        printf("4. Exit C-Shark\n");
        printf("Select option (1-4): ");

        int choice;
        int result = scanf("%d", &choice);
        if (result == EOF)
        {
            printf("\nExiting C-Shark.\n");
            return;
        }
        switch (choice)
        {
        case 1:
            start_sniffing(iface);
            break;
        case 2:
            start_sniffing_with_filter(iface);
            break;
        case 3:
            inspect_last_session();
            break;
        case 4:
            printf("Exiting C shark!\n");
            return;
        default:
            printf("Invalid option.\n");
        }
    }
}
