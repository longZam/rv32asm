#include "rv32asm_frontend.h"

#include <stdio.h>

// Stub file owned by Claude Code (Frontend: expression evaluator).
bool rv32_eval_expr(const char *expr_text, const SymbolTable *symtab, int line, int64_t *out_val, char *err_buf, size_t err_cap)
{
    (void)expr_text;
    (void)symtab;
    (void)line;
    (void)out_val;
    if (err_buf != NULL && err_cap > 0)
    {
        snprintf(err_buf, err_cap, "rv32_eval_expr stub not implemented");
    }
    return false;
}
