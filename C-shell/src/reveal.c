
#include "../include/shell.h"

extern char prev_dir[PATH_MAX];

// Parse flags from argument string (e.g., "-la")
// Return a struct; if invalid, set a special flag
RevealFlags parse_reveal_flags(const char *flag_str)
{
    RevealFlags flags = {false, false, true}; // assume valid

    if (flag_str == NULL)
    {
        return flags;
    }

    for (size_t i = 0; flag_str[i] != '\0'; i++)
    {
        if (flag_str[i] == 'a')
        {
            flags.a_flag = true;
        }
        else if (flag_str[i] == 'l')
        {
            flags.l_flag = true;
        }
        else
        {
            // Invalid character
            flags.valid = false;
            return flags;
        }
    }
    return flags;
}

// Resolve the directory path based on argument
char *resolve_reveal_path(const char *arg, const char *cwd, const char *home_dir)
{
    if (arg == NULL)
    {
        return strdup(cwd); // Default to current working directory
    }
    if (strcmp(arg, "~") == 0)
    {
        return strdup(home_dir); // Home directory
    }
    if (strcmp(arg, ".") == 0)
    {
        return strdup(cwd); // Current directory
    }
    if (strcmp(arg, "..") == 0)
    {
        char *parent = strdup(cwd);
        char *last_slash = strrchr(parent, '/');
        if (last_slash != NULL && last_slash != parent)
        {
            *last_slash = '\0'; // Remove last component
        }
        else
        {
            strcpy(parent, "/"); // Root directory
        }
        return parent;
    }
    if (strcmp(arg, "-") == 0)
    {
        if (strlen(prev_dir) == 0)
        {
            printf("No such directory!\n");
            return NULL;
        }
        return strdup(prev_dir); // Previous directory
    }

    // Handle absolute paths (starting with /)
    if (arg[0] == '/')
    {
        struct stat statbuf;
        if (stat(arg, &statbuf) != 0 || !S_ISDIR(statbuf.st_mode))
        {
            printf("No such directory!\n");
            return NULL;
        }
        return strdup(arg);
    }

    // Construct path relative to CWD and validate
    char *path = malloc(strlen(cwd) + strlen(arg) + 2);
    sprintf(path, "%s/%s", cwd, arg);
    struct stat statbuf;
    if (stat(path, &statbuf) != 0 || !S_ISDIR(statbuf.st_mode))
    {
        free(path);
        printf("No such directory!\n");
        return NULL;
    }
    return path;
}

// Comparison function for lexicographic sorting
int compare_names(const void *a, const void *b)
{
    return strcmp(*(const char **)a, *(const char **)b);
}

// List directory contents based on flags and path
void list_directory(const char *path, RevealFlags flags)
{
    DIR *dir = opendir(path);
    if (dir == NULL)
    {
        printf("No such directory!\n");
        return;
    }

    // Collect file names
    char **names = NULL;
    size_t count = 0, capacity = 10;
    names = malloc(capacity * sizeof(char *));
    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL)
    {
        // Skip hidden files unless -a flag is set
        if (!flags.a_flag && entry->d_name[0] == '.')
        {
            continue;
        }
        if (count >= capacity)
        {
            capacity *= 2;
            names = realloc(names, capacity * sizeof(char *));
        }
        names[count] = strdup(entry->d_name);
        count++;
    }
    closedir(dir);

    // Sort names lexicographically
    qsort(names, count, sizeof(char *), compare_names);

    // Print files based on flags
    if (flags.l_flag)
    {
        for (size_t i = 0; i < count; i++)
        {
            printf("%s\n", names[i]);
        }
    }
    else
    {
        for (size_t i = 0; i < count; i++)
        {
            printf("%s", names[i]);
            if (i < count - 1)
            {
                printf(" ");
            }
        }
        printf("\n");
    }

    // Clean up
    for (size_t i = 0; i < count; i++)
    {
        free(names[i]);
    }
    free(names);
}

void reveal_command(int argc, char *argv[], const char *cwd, const char *home_dir)
{
    RevealFlags flags = {false, false, true};
    const char *path_arg = NULL;

    // Loop through all arguments
    for (int i = 1; i < argc; i++)
    {
        if (argv[i][0] == '-' && strcmp(argv[i], "-") != 0) // it's a flag (but not lone "-")
        {
            RevealFlags temp = parse_reveal_flags(argv[i] + 1);
            if (!temp.valid)
            {
                printf("reveal: Invalid Syntax!\n");
                return;
            }
            // Merge flags
            flags.a_flag = flags.a_flag || temp.a_flag;
            flags.l_flag = flags.l_flag || temp.l_flag;
        }
        else
        {
            // First non-flag argument is path
            if (path_arg == NULL)
                path_arg = argv[i];
            else
            {
                // More than one path given → invalid
                printf("reveal: Invalid Syntax!\n");
                return;
            }
        }
    }

    // Resolve the directory path
    char *path = resolve_reveal_path(path_arg, cwd, home_dir);
    if (path == NULL)
    {
        return; // Error already printed
    }

    // List directory contents
    list_directory(path, flags);
    free(path);
}
