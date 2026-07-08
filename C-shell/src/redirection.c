
#include "../include/shell.h"

static void remove_tokens(char **argv, int start, int count)
{
    int i = start;
    while (argv[i + count])
    {
        argv[i] = argv[i + count];
        i++;
    }
    argv[i] = NULL;
}

// Apply redirection to STDIN (dup2) in current process and remove tokens
int apply_input_redirection(char **argv)
{
    int last_fd = -1;
    int found = 0;
    for (int i = 0; argv[i]; i++)
    {
        if (strcmp(argv[i], "<") == 0)
        {
            found = 1;
            if (argv[i + 1] == NULL)
            {
                fprintf(stderr, "syntax error: expected filename after '<'\n");
                return -2;
            }
            int fd = open(argv[i + 1], O_RDONLY);
            if (fd < 0)
            {
                fprintf(stderr, "No such file or directory\n");
                return -2;
            }
            if (last_fd != -1)
            {
                close(last_fd);
            }
            last_fd = fd;
            remove_tokens(argv, i, 2);
            i--;
        }
    }
    if (!found)
    {
        return -1;
    }
    if (dup2(last_fd, STDIN_FILENO) < 0)
    {
        close(last_fd);
        return -2;
    }
    close(last_fd);
    return 0;
}

// Apply redirection to STDOUT (dup2) in current process and remove tokens
int apply_output_redirection(char **argv)
{
    int last_fd = -1;
    int found = 0;
    for (int i = 0; argv[i]; i++)
    {
        if (strcmp(argv[i], ">") == 0)
        {
            found = 1;
            if (argv[i + 1] == NULL)
            {
                fprintf(stderr, "syntax error: expected filename after '>'\n");
                return -2;
            }
            int fd = open(argv[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0)
            {
                fprintf(stderr, "Unable to create file for writing\n");
                return -2;
            }
            if (last_fd != -1)
            {
                close(last_fd);
            }
            last_fd = fd;
            remove_tokens(argv, i, 2);
            i--;
        }
        else if (strcmp(argv[i], ">>") == 0)
        {
            found = 1;
            if (argv[i + 1] == NULL)
            {
                fprintf(stderr, "syntax error: expected filename after '>>'\n");
                return -2;
            }
            int fd = open(argv[i + 1], O_WRONLY | O_CREAT | O_APPEND, 0644);
            if (fd < 0)
            {
                fprintf(stderr, "Unable to create file for writing\n");
                return -2;
            }
            if (last_fd != -1)
            {
                close(last_fd);
            }
            last_fd = fd;
            remove_tokens(argv, i, 2);
            i--;
        }
    }
    if (!found)
    {
        return -1;
    }
    if (dup2(last_fd, STDOUT_FILENO) < 0)
    {
        close(last_fd);
        return -2;
    }
    close(last_fd);
    return 0;
}

// Legacy helpers: open last redirection target and remove tokens. Caller must dup2/close.
int handle_input_redirection(char **argv)
{
    int last_fd = -1;
    int found = 0;
    for (int i = 0; argv[i]; i++)
    {
        if (strcmp(argv[i], "<") == 0)
        {
            found = 1;
            if (argv[i + 1] == NULL)
            {
                fprintf(stderr, "syntax error: expected filename after '<'\n");
                return -2;
            }
            int fd = open(argv[i + 1], O_RDONLY);
            if (fd < 0)
            {
                fprintf(stderr, "No such file or directory\n");
                return -2;
            }
            if (last_fd != -1)
            {
                close(last_fd);
            }
            last_fd = fd;
            remove_tokens(argv, i, 2);
            i--;
        }
    }
    if (found)
    {
        return last_fd;
    }
    return -1;
}

int handle_output_redirection(char **argv)
{
    int last_fd = -1;
    int found = 0;
    for (int i = 0; argv[i]; i++)
    {
        if (strcmp(argv[i], ">") == 0)
        {
            found = 1;
            if (argv[i + 1] == NULL)
            {
                fprintf(stderr, "syntax error: expected filename after '>'\n");
                return -2;
            }
            int fd = open(argv[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0)
            {
                fprintf(stderr, "Unable to create file for writing\n");
                return -2;
            }
            if (last_fd != -1)
            {
                close(last_fd);
            }
            last_fd = fd;
            remove_tokens(argv, i, 2);
            i--;
        }
        else if (strcmp(argv[i], ">>") == 0)
        {
            found = 1;
            if (argv[i + 1] == NULL)
            {
                fprintf(stderr, "syntax error: expected filename after '>>'\n");
                return -2;
            }
            int fd = open(argv[i + 1], O_WRONLY | O_CREAT | O_APPEND, 0644);
            if (fd < 0)
            {
                fprintf(stderr, "Unable to create file for writing\n");
                return -2;
            }
            if (last_fd != -1)
            {
                close(last_fd);
            }
            last_fd = fd;
            remove_tokens(argv, i, 2);
            i--;
        }
    }
    if (found)
    {
        return last_fd;
    }
    return -1;
}