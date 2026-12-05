#include "rv32asm_frontend.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Stub file owned by Claude Code (Frontend: symbol table & program lifecycle).
void rv32_program_init(AsmProgram *prog)
{
    memset(prog, 0, sizeof(*prog));
    prog->text_start = RV32_DEFAULT_TEXT_START;
}

void rv32_program_free(AsmProgram *prog)
{
    (void)prog;
}

void rv32_program_set_error(AsmProgram *prog, int line, const char *fmt, ...)
{
    if (prog == NULL || prog->has_error)
    {
        return;
    }
    prog->has_error = true;
    prog->error_line = line;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(prog->error_msg, sizeof(prog->error_msg), fmt, ap);
    va_end(ap);
}

void rv32_symtab_init(SymbolTable *symtab)
{
    memset(symtab, 0, sizeof(*symtab));
}

void rv32_symtab_free(SymbolTable *symtab)
{
    (void)symtab;
}

Symbol *rv32_symtab_find(const SymbolTable *symtab, const char *name)
{
    (void)symtab;
    (void)name;
    return NULL;
}

Symbol *rv32_symtab_upsert(SymbolTable *symtab, const char *name, SymbolKind kind, SectionKind section, int line)
{
    (void)symtab;
    (void)name;
    (void)kind;
    (void)section;
    (void)line;
    return NULL;
}

bool rv32_symtab_init_predefined(SymbolTable *symtab, uint32_t text_start, uint32_t stack_top)
{
    (void)symtab;
    (void)text_start;
    (void)stack_top;
    return false;
}
