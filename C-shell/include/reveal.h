#ifndef REVEAL_H
#define REVEAL_H

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include "../include/shell.h"
#include "../include/hop.h"
#include "shell.h"

// Structure to hold parsed flags
typedef struct
{
    bool a_flag; // Show hidden files
    bool l_flag; // Line-by-line output
    bool valid;  // Validity of flags
} RevealFlags;

// Parse flags from argument string (e.g., "-la")
RevealFlags parse_reveal_flags(const char *flag_str);

// Resolve the directory path based on argument (e.g., "~", ".", "..", "-", or name)
char *resolve_reveal_path(const char *arg, const char *cwd, const char *home_dir);

// List directory contents based on flags and path
void list_directory(const char *path, RevealFlags flags);

// Main reveal command function
void reveal_command(int argc, char *argv[], const char *cwd, const char *home_dir);

#endif