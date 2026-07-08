#ifndef SHELL_H
#define SHELL_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <unistd.h>
#include <linux/limits.h>
#include <time.h>
#include <pwd.h>
#include <sys/utsname.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include "parser.h"
#include "hop.h"
#include "reveal.h"
#include "log.h"
#include "pipe.h"
#include "redirection.h"
#include "sequential.h"
#include "background.h"
#include "activities.h"
#include "ping.h"
// Global state for builtins
extern char g_homedir[PATH_MAX];
extern char g_prev_dir[PATH_MAX];

void execute_external_command(char **argv);
void trim(char *s);
int handle_builtin(int argc, char **argv, char *cwd, char *g_homedir, char *g_prev_dir);
void execute_shell_command(const char *cmd);

#endif
