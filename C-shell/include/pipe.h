#ifndef PIPE_H
#define PIPE_H

#include "shell.h"

void execute_pipeline(char *line);
void trim(char *s);
int make_argv(char *buf, char **argv, int max);


#endif 
