#ifndef PARSER_H
#define PARSER_H

#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include "shell.h"

#define MAX_TOKENS 100
typedef enum
{
    TOKEN_NAME,
    TOKEN_PIPE,
    TOKEN_AMPERSAND,
    TOKEN_SEMICOLON,
    TOKEN_LESS,
    TOKEN_GREATER,
    TOKEN_GREATER_GREATER
} TokenType;

typedef struct
{
    TokenType type;
    char *value; // For TOKEN_NAME, stores the name string
} Token;

typedef struct
{
    Token *tokens;   // Array of tokens
    int token_count; // Number of tokens
    bool is_valid;   // Validity flag
} ParseResult;

// Function to parse input and return tokens, count, and validity
ParseResult parse_input(const char *input);

// Function to free ParseResult memory
void free_parse_result(ParseResult *result);

#endif