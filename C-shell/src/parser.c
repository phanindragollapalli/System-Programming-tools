
#include "../include/shell.h"

static bool is_whitespace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static bool is_delimiter(char c)
{
    return c == '|' || c == '&' || c == ';' || c == '<' || c == '>';
}

static Token create_token(TokenType type, const char *value, int len)
{
    Token token;
    token.type = type;
    if (type == TOKEN_NAME)
    {
        token.value = strndup(value, len);
    }
    else
    {
        token.value = NULL;
    }
    return token;
}

static void free_token(Token *token)
{
    if (token->type == TOKEN_NAME && token->value)
    {
        free(token->value);
        // token->value = NULL;
    }
}

ParseResult parse_input(const char *input)
{
    ParseResult result = {NULL, 0, true};
    Token tokens[MAX_TOKENS];
    int token_index = 0;
    const char *p = input;

    // Tokenization
    while (*p && token_index < MAX_TOKENS)
    {
        // Skip whitespace
        while (is_whitespace(*p))
        {
            p++;
        }
        if (*p == '\0')
        {
            break;
        }
        if (*p == '|')
        {
            tokens[token_index++] = create_token(TOKEN_PIPE, NULL, 0);
            p++;
        }
        else if (*p == '&')
        {
            tokens[token_index++] = create_token(TOKEN_AMPERSAND, NULL, 0);
            p++;
        }
        else if (*p == ';')
        {
            tokens[token_index++] = create_token(TOKEN_SEMICOLON, NULL, 0);
            p++;
        }
        else if (*p == '<')
        {
            tokens[token_index++] = create_token(TOKEN_LESS, NULL, 0);
            p++;
        }
        else if (*p == '>')
        {
            if (*(p + 1) == '>')
            {
                tokens[token_index++] = create_token(TOKEN_GREATER_GREATER, NULL, 0);
                p += 2;
            }
            else
            {
                tokens[token_index++] = create_token(TOKEN_GREATER, NULL, 0);
                p++;
            }
        }
        else if (!is_delimiter(*p))
        {
            const char *start = p;
            while (*p && !is_delimiter(*p) && !is_whitespace(*p))
            {
                p++;
            }
            if (p > start)
            {
                tokens[token_index++] = create_token(TOKEN_NAME, start, p - start);
            }
            else
            {
                result.is_valid = false;
                break;
            }
        }
        else
        {
            result.is_valid = false;
            break;
        }
    }

    if (result.is_valid && token_index > 0)
    {
        int i = 0;
        bool expect_cmd_group = true;
        bool expect_name = true;
        bool in_cmd_group = false;

        while (i < token_index)
        {
            if (expect_cmd_group)
            {
                // Start of cmd_group: must be a name (atomic)
                if (tokens[i].type != TOKEN_NAME)
                {
                    result.is_valid = false;
                    break;
                }
                expect_cmd_group = false;
                expect_name = false;
                in_cmd_group = true;
                i++;
            }
            else if (tokens[i].type == TOKEN_NAME || tokens[i].type == TOKEN_LESS ||
                     tokens[i].type == TOKEN_GREATER || tokens[i].type == TOKEN_GREATER_GREATER)
            {
                if (tokens[i].type == TOKEN_LESS || tokens[i].type == TOKEN_GREATER ||
                    tokens[i].type == TOKEN_GREATER_GREATER)
                {
                    i++;
                    if (i >= token_index || tokens[i].type != TOKEN_NAME)
                    {
                        result.is_valid = false;
                        break;
                    }
                    i++;
                }
                else
                {
                    i++;
                }
            }

            else if (tokens[i].type == TOKEN_PIPE)
            {
                // Pipe starts a new atomic in cmd_group
                i++;
                if (i >= token_index || tokens[i].type != TOKEN_NAME)
                {
                    result.is_valid = false;
                    break;
                }
                expect_name = true;
                i++;
            }
            else if (tokens[i].type == TOKEN_SEMICOLON || tokens[i].type == TOKEN_AMPERSAND)
            {
                // End of cmd_group, expect new cmd_group or end
                in_cmd_group = false;
                expect_cmd_group = true;
                i++;
            }
            else
            {
                result.is_valid = false;
                break;
            }
        }

        // Check if ended in a valid state
        if (result.is_valid)
        {
            if (in_cmd_group && !expect_name)
            {
                // Last atomic must be complete
                if (i > 0 && (tokens[i - 1].type == TOKEN_LESS ||
                              tokens[i - 1].type == TOKEN_GREATER ||
                              tokens[i - 1].type == TOKEN_GREATER_GREATER))
                {
                    result.is_valid = false;
                }
            }
            else if (expect_cmd_group && i < token_index)
            {
                // Trailing tokens after & or ;
                result.is_valid = false;
            }
        }
    }
    else if (token_index == 0)
    {
        result.is_valid = false;
    }

    // Allocate memory for tokens in result ONLY if valid
    if (result.is_valid && token_index > 0)
    {
        result.tokens = malloc(token_index * sizeof(Token));
        for (int j = 0; j < token_index; j++)
        {
            result.tokens[j] = tokens[j];
        }
        result.token_count = token_index;
    }
    else
    {
        result.tokens = NULL;
        result.token_count = 0;
    }

    return result;
}

void free_parse_result(ParseResult *result)
{
    if (result->tokens)
    {
        for (int i = 0; i < result->token_count; i++)
        {
            free_token(&result->tokens[i]);
        }
        free(result->tokens);
        result->tokens = NULL;
    }
    result->token_count = 0;
    result->is_valid = false;
}
