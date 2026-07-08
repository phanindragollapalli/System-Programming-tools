#include <stdio.h>        
#include <stdlib.h>       
#include <string.h>       
#include <unistd.h>       
#include <linux/limits.h> 
#include <stdbool.h>
#include "shell.h"

extern char prev_dir[PATH_MAX];

void hop(int argc, char *argv[], const char *start_dir);
