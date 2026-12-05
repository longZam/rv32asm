#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frontend_internal.h"

char* rv32_strdup(const char* s)
{
    if (s == NULL)
    {
        return NULL;
    }
    size_t len = strlen(s);
    char* out = malloc(len + 1);
    if (out == NULL)
    {
        return NULL;
    }
    memcpy(out, s, len + 1);
    return out;
}

char* rv32_strndup(const char* s, size_t n)
{
    if (s == NULL)
    {
        return NULL;
    }
    char* out = malloc(n + 1);
    if (out == NULL)
    {
        return NULL;
    }
    if (n > 0)
    {
        memcpy(out, s, n);
    }
    out[n] = '\0';
    return out;
}

bool rv32_str_eq_ci(const char* a, const char* b)
{
    if (a == NULL || b == NULL)
    {
        return false;
    }
    while (*a != '\0' && *b != '\0')
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
        {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

bool rv32_is_ident_start(char c)
{
    unsigned char uc = (unsigned char)c;
    return isalpha(uc) || c == '_' || c == '.';
}

bool rv32_is_ident_cont(char c)
{
    unsigned char uc = (unsigned char)c;
    return isalnum(uc) || c == '_' || c == '.';
}

bool rv32_is_valid_ident(const char* s)
{
    if (s == NULL || s[0] == '\0' || !rv32_is_ident_start(s[0]))
    {
        return false;
    }
    for (size_t i = 1; s[i] != '\0'; ++i)
    {
        if (!rv32_is_ident_cont(s[i]))
        {
            return false;
        }
    }
    return true;
}

void rv32_trim_range(const char* s, size_t len, const char** out_start, size_t* out_len)
{
    size_t start = 0;
    while (start < len && isspace((unsigned char)s[start]))
    {
        ++start;
    }
    size_t end = len;
    while (end > start && isspace((unsigned char)s[end - 1]))
    {
        --end;
    }
    *out_start = s + start;
    *out_len = end - start;
}

size_t rv32_strip_comment_len(const char* line, size_t len)
{
    bool in_double = false;
    bool in_single = false;
    for (size_t i = 0; i < len; ++i)
    {
        char c = line[i];
        if (in_double)
        {
            if (c == '\\' && i + 1 < len)
            {
                ++i;
            }
            else if (c == '"')
            {
                in_double = false;
            }
        }
        else if (in_single)
        {
            if (c == '\\' && i + 1 < len)
            {
                ++i;
            }
            else if (c == '\'')
            {
                in_single = false;
            }
        }
        else
        {
            if (c == '"')
            {
                in_double = true;
            }
            else if (c == '\'')
            {
                in_single = true;
            }
            else if (c == '#')
            {
                return i;
            }
        }
    }
    return len;
}

static int rv32_hex_digit_val(char c)
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f')
    {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F')
    {
        return 10 + (c - 'A');
    }
    return -1;
}

static bool rv32_decode_escape(const char* s, size_t* advance, uint8_t* out_byte, char* err_buf, size_t err_cap)
{
    if (s[0] == '\0')
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "unterminated escape sequence");
        }
        return false;
    }
    switch (s[0])
    {
        case 'n':
            *out_byte = '\n';
            *advance = 1;
            return true;
        case 't':
            *out_byte = '\t';
            *advance = 1;
            return true;
        case 'r':
            *out_byte = '\r';
            *advance = 1;
            return true;
        case 'b':
            *out_byte = '\b';
            *advance = 1;
            return true;
        case '0':
            *out_byte = '\0';
            *advance = 1;
            return true;
        case '\\':
            *out_byte = '\\';
            *advance = 1;
            return true;
        case '"':
            *out_byte = '"';
            *advance = 1;
            return true;
        case '\'':
            *out_byte = '\'';
            *advance = 1;
            return true;
        case 'a':
            *out_byte = '\a';
            *advance = 1;
            return true;
        case 'f':
            *out_byte = '\f';
            *advance = 1;
            return true;
        case 'v':
            *out_byte = '\v';
            *advance = 1;
            return true;
        case 'x': {
            int hi = rv32_hex_digit_val(s[1]);
            int lo = (hi >= 0) ? rv32_hex_digit_val(s[2]) : -1;
            if (hi < 0 || lo < 0)
            {
                if (err_buf != NULL && err_cap > 0)
                {
                    snprintf(err_buf, err_cap, "invalid hex escape sequence");
                }
                return false;
            }
            *out_byte = (uint8_t)((hi << 4) | lo);
            *advance = 3;
            return true;
        }
        default:
            if (err_buf != NULL && err_cap > 0)
            {
                snprintf(err_buf, err_cap, "unknown escape sequence '\\%c'", s[0]);
            }
            return false;
    }
}

bool rv32_parse_char_literal(const char* s, size_t* consumed, int64_t* out_val, char* err_buf, size_t err_cap)
{
    if (s == NULL || s[0] != '\'')
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "expected character literal");
        }
        return false;
    }
    if (s[1] == '\0' || s[1] == '\'')
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "empty or unterminated character literal");
        }
        return false;
    }
    uint8_t byte_val = 0;
    size_t pos = 1;
    if (s[pos] == '\\')
    {
        ++pos;
        size_t adv = 0;
        if (!rv32_decode_escape(s + pos, &adv, &byte_val, err_buf, err_cap))
        {
            return false;
        }
        pos += adv;
    }
    else
    {
        byte_val = (uint8_t)s[pos];
        ++pos;
    }
    if (s[pos] != '\'')
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "unterminated or multi-character literal");
        }
        return false;
    }
    *out_val = (int64_t)byte_val;
    if (consumed != NULL)
    {
        *consumed = pos + 1;
    }
    return true;
}

bool rv32_parse_string_literal(const char* s, uint8_t** out_bytes, size_t* out_len, char* err_buf, size_t err_cap)
{
    if (s == NULL || s[0] != '"')
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "expected string literal starting with '\"'");
        }
        return false;
    }
    size_t raw_len = strlen(s);
    uint8_t* buf = malloc(raw_len + 1);
    if (buf == NULL)
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "out of memory parsing string literal");
        }
        return false;
    }
    size_t len = 0;
    size_t i = 1;
    bool closed = false;
    while (s[i] != '\0')
    {
        if (s[i] == '"')
        {
            closed = true;
            ++i;
            break;
        }
        if (s[i] == '\\')
        {
            ++i;
            size_t adv = 0;
            uint8_t b = 0;
            if (!rv32_decode_escape(s + i, &adv, &b, err_buf, err_cap))
            {
                free(buf);
                return false;
            }
            buf[len++] = b;
            i += adv;
        }
        else
        {
            buf[len++] = (uint8_t)s[i];
            ++i;
        }
    }
    if (!closed)
    {
        free(buf);
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "unterminated string literal");
        }
        return false;
    }
    while (s[i] != '\0' && isspace((unsigned char)s[i]))
    {
        ++i;
    }
    if (s[i] != '\0')
    {
        free(buf);
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "unexpected trailing characters after string literal");
        }
        return false;
    }
    buf[len] = '\0';
    *out_bytes = buf;
    *out_len = len;
    return true;
}

void rv32_strlist_free(StrList* list)
{
    if (list == NULL)
    {
        return;
    }
    if (list->items != NULL)
    {
        for (size_t i = 0; i < list->count; ++i)
        {
            free(list->items[i]);
        }
        free(list->items);
        list->items = NULL;
    }
    list->count = 0;
}

static bool rv32_strlist_push(StrList* list, size_t* cap, const char* start, size_t len)
{
    if (list->count == *cap)
    {
        size_t new_cap = (*cap == 0) ? 8 : (*cap * 2);
        char** next = realloc(list->items, new_cap * sizeof(char*));
        if (next == NULL)
        {
            return false;
        }
        list->items = next;
        *cap = new_cap;
    }
    char* copy = rv32_strndup(start, len);
    if (copy == NULL)
    {
        return false;
    }
    list->items[list->count++] = copy;
    return true;
}

bool rv32_split_operands(const char* s, StrList* out_list, char* err_buf, size_t err_cap)
{
    out_list->items = NULL;
    out_list->count = 0;
    if (s == NULL)
    {
        return true;
    }
    const char* trimmed = NULL;
    size_t total_len = 0;
    rv32_trim_range(s, strlen(s), &trimmed, &total_len);
    if (total_len == 0)
    {
        return true;
    }

    size_t cap = 0;
    size_t seg_start = 0;
    int paren_depth = 0;
    bool in_double = false;
    bool in_single = false;

    for (size_t i = 0; i < total_len; ++i)
    {
        char c = trimmed[i];
        if (in_double)
        {
            if (c == '\\' && i + 1 < total_len)
            {
                ++i;
            }
            else if (c == '"')
            {
                in_double = false;
            }
        }
        else if (in_single)
        {
            if (c == '\\' && i + 1 < total_len)
            {
                ++i;
            }
            else if (c == '\'')
            {
                in_single = false;
            }
        }
        else
        {
            if (c == '"')
            {
                in_double = true;
            }
            else if (c == '\'')
            {
                in_single = true;
            }
            else if (c == '(')
            {
                ++paren_depth;
            }
            else if (c == ')')
            {
                if (paren_depth == 0)
                {
                    rv32_strlist_free(out_list);
                    if (err_buf != NULL && err_cap > 0)
                    {
                        snprintf(err_buf, err_cap, "unmatched ')' in operand list");
                    }
                    return false;
                }
                --paren_depth;
            }
            else if (c == ',' && paren_depth == 0)
            {
                const char* op_s = NULL;
                size_t op_len = 0;
                rv32_trim_range(trimmed + seg_start, i - seg_start, &op_s, &op_len);
                if (op_len == 0)
                {
                    rv32_strlist_free(out_list);
                    if (err_buf != NULL && err_cap > 0)
                    {
                        snprintf(err_buf, err_cap, "empty operand before ','");
                    }
                    return false;
                }
                if (!rv32_strlist_push(out_list, &cap, op_s, op_len))
                {
                    rv32_strlist_free(out_list);
                    if (err_buf != NULL && err_cap > 0)
                    {
                        snprintf(err_buf, err_cap, "out of memory splitting operands");
                    }
                    return false;
                }
                seg_start = i + 1;
            }
        }
    }

    if (in_double || in_single || paren_depth != 0)
    {
        rv32_strlist_free(out_list);
        if (err_buf != NULL && err_cap > 0)
        {
            if (in_double)
            {
                snprintf(err_buf, err_cap, "unterminated string literal");
            }
            else if (in_single)
            {
                snprintf(err_buf, err_cap, "unterminated character literal");
            }
            else
            {
                snprintf(err_buf, err_cap, "unmatched '(' in operand list");
            }
        }
        return false;
    }

    const char* last_s = NULL;
    size_t last_len = 0;
    rv32_trim_range(trimmed + seg_start, total_len - seg_start, &last_s, &last_len);
    if (last_len == 0)
    {
        rv32_strlist_free(out_list);
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "trailing ',' without operand");
        }
        return false;
    }
    if (!rv32_strlist_push(out_list, &cap, last_s, last_len))
    {
        rv32_strlist_free(out_list);
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "out of memory splitting operands");
        }
        return false;
    }
    return true;
}
