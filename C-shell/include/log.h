#ifndef LOG_H
#define LOG_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <unistd.h>
#include <limits.h>
#include <linux/limits.h>
#include <time.h>
#include <pwd.h>
#include <sys/utsname.h>
#include <dirent.h>
#include <sys/stat.h>

#include "shell.h"

// in log.h (or appropriate header)
#define HISTORY_MAX 15
void history_init(const char *home_dir);     // load history from file
void history_save(void);                     // write current history to file
void history_add(const char *cmd);           // try to add one command (obeys rules)
void history_purge(void);                    // clear, persist
void history_print(void);                    // print oldest -> newest
int history_execute_index(int index);        // index: 1 = newest; returns 0 on success, -1 on error

#endif