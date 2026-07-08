#ifndef SIGNALS_H
#define SIGNALS_H
#include "main.h"

void setup_signal_handlers(void);
void handle_sigint(int sig);

#endif
