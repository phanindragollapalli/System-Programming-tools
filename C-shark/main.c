#include "main.h"

int main(void)
{
    setup_signal_handlers(); // installs Ctrl+C handler
    char *iface = choose_interface();
    main_menu(iface);
    free(iface);
    return 0;
}
