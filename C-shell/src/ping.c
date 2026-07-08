
#include "../include/shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <limits.h>

static int parse_long_strict(const char *s, long *out)
{
    if (s == NULL || *s == '\0')
        return 0;
    char *end = NULL;
    errno = 0;
    long val = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0')
        return 0;
    if (out)
        *out = val;
    return 1;
}

void ping_command(int argc, char **argv)
{
    if (argc != 3)
    {
        printf("Invalid syntax!\n");
        return;
    }

    long pid_long = 0;
    long sig_long = 0;

    if (!parse_long_strict(argv[1], &pid_long))
    {
        printf("Invalid syntax!\n");
        return;
    }
    if (!parse_long_strict(argv[2], &sig_long))
    {
        printf("Invalid syntax!\n");
        return;
    }

    // Apply modulo 32, normalize to non-negative range [0, 31]
    int actual_signal = (int)(sig_long % 32);
    if (actual_signal < 0)
        actual_signal += 32;

    pid_t pid = (pid_t)pid_long;
    if (kill(pid, actual_signal) == -1)
    {
        if (errno == ESRCH)
        {
            printf("No such process found\n");
        }
        // else
        // {
            
        // }
        return;
    }

    // On success, print the original (inputted) signal number per requirements
    printf("Sent signal %s to process with pid %ld\n", argv[2], (long)pid);
}

