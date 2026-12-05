#ifndef RV32ASM_FRONTEND_INTERNAL_H
#define RV32ASM_FRONTEND_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rv32asm_frontend.h"

typedef struct
{
    char** items;
    size_t count;
} StrList;

// String allocation & ASCII helpers
char* rv32_strdup(const char* s);
char* rv32_strndup(const char* s, size_t n);
bool rv32_str_eq_ci(const char* a, const char* b);
bool rv32_is_ident_start(char c);
bool rv32_is_ident_cont(char c);
bool rv32_is_valid_ident(const char* s);
void rv32_trim_range(const char* s, size_t len, const char** out_start, size_t* out_len);

// Lexing helpers (implemented in src/lexer.c)
size_t rv32_strip_comment_len(const char* line, size_t len);
bool rv32_parse_char_literal(const char* s, size_t* consumed, int64_t* out_val, char* err_buf, size_t err_cap);
bool rv32_parse_string_literal(const char* s, uint8_t** out_bytes, size_t* out_len, char* err_buf, size_t err_cap);
bool rv32_split_operands(const char* s, StrList* out_list, char* err_buf, size_t err_cap);
void rv32_strlist_free(StrList* list);

#endif  // RV32ASM_FRONTEND_INTERNAL_H
