
#include "../include/log.h"
#include "../include/shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <stdbool.h>
#include <fcntl.h>
#include <sys/stat.h>

static char *history[HISTORY_MAX];
static int history_count = 0;
static char history_file_path[PATH_MAX];
static bool history_enabled = true;

static void history_load(void);
static void strip_trailing_newline(char *s);
static bool contains_log_command(const char *cmd);

void history_init(const char *home_dir)
{
    snprintf(history_file_path, sizeof(history_file_path),
             "%s/log_history.txt", home_dir);
    history_load();
}

static void history_load(void)
{
    int fd = open(history_file_path, O_RDONLY);
    if (fd < 0)
        return;

    char buffer[4096];
    char line[1024];
    ssize_t bytes_read;
    int line_len = 0;
    
    while ((bytes_read = read(fd, buffer, sizeof(buffer) - 1)) > 0)
    {
        buffer[bytes_read] = '\0';
        
        for (int i = 0; i < bytes_read; i++)
        {
            if (buffer[i] == '\n')
            {
                line[line_len] = '\0';
                strip_trailing_newline(line);
                
                if (line[0] != '\0')
                {
                    if (history_count < HISTORY_MAX)
                    {
                        history[history_count++] = strdup(line);
                    }
                    else
                    {
                        free(history[0]);
                        memmove(history, history + 1, (HISTORY_MAX - 1) * sizeof(char *));
                        history[HISTORY_MAX - 1] = strdup(line);
                    }
                }
                line_len = 0;
            }
            else if (line_len < (int)sizeof(line) - 1)
            {
                line[line_len++] = buffer[i];
            }
        }
    }
    
    // Handle last line if it doesn't end with newline
    if (line_len > 0)
    {
        line[line_len] = '\0';
        strip_trailing_newline(line);
        if (line[0] != '\0')
        {
            if (history_count < HISTORY_MAX)
            {
                history[history_count++] = strdup(line);
            }
            else
            {
                free(history[0]);
                memmove(history, history + 1, (HISTORY_MAX - 1) * sizeof(char *));
                history[HISTORY_MAX - 1] = strdup(line);
            }
        }
    }
    
    close(fd);
}

void history_save(void)
{
    int fd = open(history_file_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;

    for (int i = 0; i < history_count; i++)
    {
        write(fd, history[i], strlen(history[i]));
        write(fd, "\n", 1);
    }
    close(fd);
}

static void strip_trailing_newline(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'))
    {
        s[--n] = '\0';
    }
}

static bool contains_log_command(const char *cmd)
{
    if (!cmd) return false;
    
    // Simple tokenization to find all command names
    // This handles basic cases: "log", "echo | log", "log; echo", etc.
    char *copy = strdup(cmd);
    if (!copy) return false;
    
    bool found_log = false;
    char *p = copy;
    
    // Parse through the command looking for standalone "log" tokens
    while (*p) {
        // Skip whitespace
        while (*p && (*p == ' ' || *p == '\t')) p++;
        if (!*p) break;
        
        // Check if this token is "log"
        if (strncmp(p, "log", 3) == 0) {
            // Ensure it's a complete word (followed by delimiter or end)
            char next = p[3];
            if (next == '\0' || next == ' ' || next == '\t' || next == ';' || 
                next == '&' || next == '|' || next == '<' || next == '>') {
                found_log = true;
                break;
            }
        }
        
        // Skip to next delimiter or end
        while (*p && *p != ' ' && *p != '\t' && *p != ';' && *p != '&' && *p != '|') {
            p++;
        }
        // Skip delimiter
        if (*p) p++;
    }
    
    free(copy);
    return found_log;
}

void history_add(const char *cmd)
{
    if (!history_enabled)
        return;
    if (!cmd || *cmd == '\0')
        return;

    // Basic sanitization: strip ASCII control characters to avoid accidental EOF/controls in history
    char clean[1024];
    size_t j = 0;
    for (size_t i = 0; cmd[i] && j + 1 < sizeof(clean); i++)
    {
        unsigned char c = (unsigned char)cmd[i];
        if (c >= 32 || c == '\n' || c == '\t' || c == ' ')
            clean[j++] = cmd[i];
    }
    clean[j] = '\0';

    if (*clean == '\0')
        return;

    const char *use = clean;

    // Skip consecutive duplicate
    if (history_count > 0 && strcmp(history[history_count - 1], cmd) == 0)
        return;

    // Skip if ANY atomic command in the shell_cmd is "log"
    if (contains_log_command(use))
        return;

    if (history_count < HISTORY_MAX)
    {
        history[history_count++] = strdup(use);
    }
    else
    {
        free(history[0]);
        memmove(history, history + 1, (HISTORY_MAX - 1) * sizeof(char *));
        history[HISTORY_MAX - 1] = strdup(use);
    }
    history_save();
}

void history_print(void)
{
    for (int i = 0; i < history_count; i++)
    {
        printf("%s\n", history[i]);
    }
}

void history_purge(void)
{
    for (int i = 0; i < history_count; i++)
    {
        free(history[i]);
    }
    history_count = 0;
    history_save();
}

// index: 1 = newest, history_count = oldest
int history_execute_index(int index)
{
    if (index < 1 || index > history_count)
    {
        printf("log: Invalid index\n");
        return -1;
    }

    int pos = history_count - index;
    const char *cmd_to_run = history[pos];

    extern void execute_shell_command(const char *cmd);

    history_enabled = false;
    execute_shell_command(cmd_to_run);
    history_enabled = true;

    return 0;
}

