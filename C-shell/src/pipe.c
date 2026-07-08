
#include "../include/shell.h"
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/wait.h>

static char *my_strsep(char **stringp, const char *delim)
{
    if (!stringp || !*stringp)
    {
        return NULL;
    }
    char *s = *stringp;
    char *end = strpbrk(s, delim);
    if (end)
    {
        *end = '\0';
        *stringp = end + 1;
    }
    else
    {
        *stringp = NULL;
    }
    return s;
}
#define strsep my_strsep

// trim whitespace in place
void trim(char *s)
{
    if (!s)
    {
        return;
    }
    while (isspace((unsigned char)*s))
    {
        memmove(s, s + 1, strlen(s));
    }
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1]))
    {
        s[len - 1] = '\0';
        len--;
    }
}

// tokenize into argv
// tokenize with basic quote support
int make_argv(char *buf, char **argv, int max)
{
    int argc = 0;
    char *p = buf;

    while (*p && argc < max)
    {
        // skip leading space
        while (isspace((unsigned char)*p))
        {
            p++;
        }
        if (!*p)
        {
            break;
        }

        char *start;
        if (*p == '\'' || *p == '"')
        {
            char quote = *p++;
            start = p;
            while (*p && *p != quote)
            {
                p++;
            }
            if (*p)
            {
                *p++ = '\0';
            } // terminate arg, skip closing quote
        }
        else
        {
            start = p;
            while (*p && !isspace((unsigned char)*p))
            {
                p++;
            }
            if (*p)
            {
                *p++ = '\0';
            }
        }
        argv[argc++] = start;
    }

    argv[argc] = NULL;
    return argc;
}

// pipeline executor

void execute_pipeline(char *line)
{
    // count commands
    int ncmd = 0;
    char *copy = strdup(line);
    for (char *p = copy;;)
    {
        char *seg = strsep(&p, "|");
        if (!seg)
        {
            break;
        }
        ncmd++;
    }
    free(copy);
    if (ncmd == 0)
    {
        return;
    }

    // split commands
    char **segments = calloc(ncmd, sizeof(char *));
    char *lc = strdup(line);
    char *rest = lc;
    for (int i = 0; i < ncmd; i++)
    {
        char *seg = strsep(&rest, "|");
        trim(seg);
        segments[i] = strdup(seg);
    }

    int pipes[ncmd > 1 ? ncmd - 1 : 1][2];
    for (int i = 0; i < ncmd - 1; i++)
    {
        if (pipe(pipes[i]) < 0)
        {
            perror("pipe");
            return;
        }
    }

    pid_t pids[ncmd];
    for (int i = 0; i < ncmd; i++)
    {
        char *buf = segments[i];
        char *argv[64];
        int argc = make_argv(buf, argv, 63);

        pid_t pid = fork();
        if (pid == 0)
        {
            // child

            // input redirection or pipe
            int in_r = apply_input_redirection(argv);
            if (in_r == -2)
            {
                _exit(1);
            }
            if (in_r == -1 && i > 0)
            {
                dup2(pipes[i - 1][0], STDIN_FILENO);
            }

            // output redirection or pipe
            int out_r = apply_output_redirection(argv);
            if (out_r == -2)
            {
                _exit(1);
            }
            if (out_r == -1 && i < ncmd - 1)
            {
                dup2(pipes[i][1], STDOUT_FILENO);
            }

            // close all pipe fds
            for (int k = 0; k < ncmd - 1; k++)
            {
                close(pipes[k][0]);
                close(pipes[k][1]);
            }

            // builtins inside pipeline run in child
            if (argc > 0)
            {
                char cwd[PATH_MAX];
                if (!getcwd(cwd, sizeof(cwd)))
                {
                    strcpy(cwd, "unknown");
                }
                if (handle_builtin(argc, argv, cwd, g_homedir, g_prev_dir))
                {
                    _exit(0);
                }
            }

            if (argc > 0)
            {
                execvp(argv[0], argv);
                fprintf(stderr, "Command not found!\n");
            }
            _exit(1);
        }
        else
        {
            pids[i] = pid;
        }
    }

    // parent closes pipes
    for (int i = 0; i < ncmd - 1; i++)
    {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    // wait all
    for (int i = 0; i < ncmd; i++)
    {
        int st;
        waitpid(pids[i], &st, 0);
    }

    for (int i = 0; i < ncmd; i++)
        free(segments[i]);
    free(segments);
    free(lc);
}