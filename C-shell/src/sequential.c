
#include "../include/sequential.h"
#include "../include/shell.h" // <-- for execute_command() or equivalent
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

// 🔹 Trim leading/trailing whitespace
static char *trim_whitespace(char *str)
{
    if (!str)
    {
        return NULL;
    }

    // leading
    while (isspace((unsigned char)*str))
    {
        str++;
    }

    if (*str == '\0')
    {
        return str;
    }

    // trailing
    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end))
    {
        end--;
    }
    end[1] = '\0';
    return str;
}

void execute_sequential(char *input_line)
{
    if (!input_line)
    {
        return;
    }

    char *line_copy = strdup(input_line);
    if (!line_copy)
    {
        perror("strdup");
        return;
    }

    char *saveptr;
    char *token = strtok_r(line_copy, ";", &saveptr);

    while (token)
    {
        char *cmd = trim_whitespace(token);
        if (cmd && *cmd != '\0')
        {
            // 🔹 Call your existing command executor (handles builtins, pipes, etc.)
            execute_shell_command(cmd);
        }
        token = strtok_r(NULL, ";", &saveptr);
    }

    free(line_copy);
}

