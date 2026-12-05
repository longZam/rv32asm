#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frontend_internal.h"
#include "rv32asm_frontend.h"

static void rv32_operand_free(Operand* op)
{
    if (op == NULL)
    {
        return;
    }
    free(op->expr_text);
    free(op->str_bytes);
    op->expr_text = NULL;
    op->str_bytes = NULL;
    op->str_len = 0;
}

static void rv32_ir_item_free(IrItem* item)
{
    if (item == NULL)
    {
        return;
    }
    free(item->source_line);
    free(item->text);
    if (item->ops != NULL)
    {
        for (size_t i = 0; i < item->op_count; ++i)
        {
            rv32_operand_free(&item->ops[i]);
        }
        free(item->ops);
    }
    item->source_line = NULL;
    item->text = NULL;
    item->ops = NULL;
    item->op_count = 0;
}

void rv32_program_init(AsmProgram* prog)
{
    if (prog == NULL)
    {
        return;
    }
    memset(prog, 0, sizeof(*prog));
    prog->text_start = RV32_DEFAULT_TEXT_START;
    rv32_symtab_init(&prog->symtab);
    rv32_symtab_init_predefined(&prog->symtab, prog->text_start, RV32_DEFAULT_STACK_TOP);
}

void rv32_program_free(AsmProgram* prog)
{
    if (prog == NULL)
    {
        return;
    }
    if (prog->items != NULL)
    {
        for (size_t i = 0; i < prog->item_count; ++i)
        {
            rv32_ir_item_free(&prog->items[i]);
        }
        free(prog->items);
        prog->items = NULL;
    }
    prog->item_count = 0;
    prog->item_capacity = 0;
    rv32_symtab_free(&prog->symtab);
}

void rv32_program_set_error(AsmProgram* prog, int line, const char* fmt, ...)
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

void rv32_symtab_init(SymbolTable* symtab)
{
    if (symtab == NULL)
    {
        return;
    }
    memset(symtab, 0, sizeof(*symtab));
}

void rv32_symtab_free(SymbolTable* symtab)
{
    if (symtab == NULL)
    {
        return;
    }
    if (symtab->items != NULL)
    {
        for (size_t i = 0; i < symtab->count; ++i)
        {
            free(symtab->items[i].name);
            symtab->items[i].name = NULL;
        }
        free(symtab->items);
        symtab->items = NULL;
    }
    symtab->count = 0;
    symtab->capacity = 0;
}

Symbol* rv32_symtab_find(const SymbolTable* symtab, const char* name)
{
    if (symtab == NULL || name == NULL)
    {
        return NULL;
    }
    for (size_t i = 0; i < symtab->count; ++i)
    {
        if (symtab->items[i].name != NULL && strcmp(symtab->items[i].name, name) == 0)
        {
            return &symtab->items[i];
        }
    }
    return NULL;
}

Symbol* rv32_symtab_upsert(SymbolTable* symtab, const char* name, SymbolKind kind, SectionKind section, int line)
{
    if (symtab == NULL || name == NULL || name[0] == '\0')
    {
        return NULL;
    }
    Symbol* existing = rv32_symtab_find(symtab, name);
    if (existing != NULL)
    {
        return existing;
    }
    if (symtab->count == symtab->capacity)
    {
        size_t new_cap = (symtab->capacity == 0) ? 32 : (symtab->capacity * 2);
        Symbol* new_items = realloc(symtab->items, new_cap * sizeof(Symbol));
        if (new_items == NULL)
        {
            return NULL;
        }
        symtab->items = new_items;
        symtab->capacity = new_cap;
    }
    char* copy = rv32_strdup(name);
    if (copy == NULL)
    {
        return NULL;
    }
    Symbol* sym = &symtab->items[symtab->count++];
    memset(sym, 0, sizeof(*sym));
    sym->name = copy;
    sym->kind = kind;
    sym->section = section;
    sym->line = line;
    sym->is_defined = false;
    sym->is_global = false;
    return sym;
}

static bool rv32_set_predefined(SymbolTable* symtab, const char* name, SectionKind section, uint32_t value)
{
    Symbol* sym = rv32_symtab_upsert(symtab, name, SYM_PREDEFINED, section, 0);
    if (sym == NULL)
    {
        return false;
    }
    sym->kind = SYM_PREDEFINED;
    sym->section = section;
    sym->value = value;
    sym->equ_value = (int64_t)value;
    sym->is_defined = true;
    return true;
}

bool rv32_symtab_init_predefined(SymbolTable* symtab, uint32_t text_start, uint32_t stack_top)
{
    if (symtab == NULL)
    {
        return false;
    }
    if (!rv32_set_predefined(symtab, "TEXT_START", SEC_TEXT, text_start))
    {
        return false;
    }
    if (!rv32_set_predefined(symtab, "_data_start", SEC_DATA, text_start))
    {
        return false;
    }
    if (!rv32_set_predefined(symtab, "_bss_start", SEC_BSS, text_start))
    {
        return false;
    }
    if (!rv32_set_predefined(symtab, "_bss_end", SEC_BSS, text_start))
    {
        return false;
    }
    if (!rv32_set_predefined(symtab, "_stack_top", SEC_BSS, stack_top))
    {
        return false;
    }
    return true;
}
