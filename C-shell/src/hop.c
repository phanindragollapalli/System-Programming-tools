
#include "../include/shell.h"

char prev_dir[PATH_MAX] = "\0";

void hop(int argc, char *argv[], const char *home_dir)
{
    char cwd[PATH_MAX];

    if (getcwd(cwd, sizeof(cwd)) == NULL)
    {
        perror("getcwd");
        return;
    }

    // If no arguments, default to "~"
    if (argc == 1)
    {
        argv[1] = "~";
        argc = 2;
    }

    for (int i = 1; i < argc; i++)
    {
        char *arg = argv[i];
        char current_before[PATH_MAX];
        
        // Store current directory before attempting to change
        if (getcwd(current_before, sizeof(current_before)) == NULL)
        {
            perror("getcwd");
            continue;
        }

        // Handle 'hop -' first
        if (strcmp(arg, "-") == 0)
        {
            if (strlen(prev_dir) == 0)
            {
                // Per spec: do nothing with no output if no previous directory
                continue;
            }

            // Swap prev_dir and current cwd
            if (chdir(prev_dir) == 0)
            {
                strcpy(prev_dir, current_before);
                if (getcwd(cwd, sizeof(cwd)) == NULL)
                {
                    perror("getcwd");
                    return;
                }
            }
            else
            {
                printf("No such directory!\n");
            }
            continue;
        }

        // Determine the target directory
        char *next_dir = NULL;

        if (strcmp(arg, "~") == 0)
        {
            if (home_dir != NULL && strcmp(home_dir, "unknown") != 0)
                next_dir = (char *)home_dir;
            else
            {
                printf("No such directory!\n");
                continue;
            }
        }
        else if (strcmp(arg, ".") == 0)
        {
            // Stay in the same directory - no need to update prev_dir
            continue;
        }
        else if (strcmp(arg, "..") == 0)
        {
            next_dir = "..";
        }
        else
        {
            next_dir = arg;
        }

        // Try to change directory
        if (chdir(next_dir) == 0)
        {
            // Successfully changed - update prev_dir to where we were before this change
            strcpy(prev_dir, current_before);
            
            // Update current working directory
            if (getcwd(cwd, sizeof(cwd)) == NULL)
            {
                perror("getcwd");
                return;
            }
        }
        else
        {
            printf("No such directory!\n");
        }
    }
}
