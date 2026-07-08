#ifndef REDIRECTION_H
#define REDIRECTION_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <fcntl.h>
#include <unistd.h>
#include "shell.h"

// Legacy helpers that parse argv and open the last redirection file, removing tokens,
// returning fd (>=0), -1 if none, -2 on error. These DO NOT call dup2.
int handle_input_redirection(char **argv);
int handle_output_redirection(char **argv);

// Apply redirections (dup2 in the current process) and remove tokens from argv.
// Returns: 0 on success, -1 if no redirection found, -2 on error (syntax or open failure).
int apply_input_redirection(char **argv);
int apply_output_redirection(char **argv);

#endif
