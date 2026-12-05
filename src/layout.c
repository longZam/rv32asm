#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rv32asm_backend.h"
#include "rv32asm_frontend.h"

static void update_predefined_symbols(AsmProgram* prog)
{
    Symbol* stack_sym = rv32_symtab_find(&prog->symtab, "_stack_top");
    uint32_t stack_top = (stack_sym != NULL && stack_sym->is_defined) ? stack_sym->value : RV32_DEFAULT_STACK_TOP;

    rv32_symtab_init_predefined(&prog->symtab, prog->text_start, stack_top);

    Symbol* s_text = rv32_symtab_find(&prog->symtab, "TEXT_START");
    if (s_text != NULL)
    {
        s_text->value = prog->text_start;
        s_text->equ_value = (int64_t)prog->text_start;
    }
    Symbol* s_data = rv32_symtab_find(&prog->symtab, "_data_start");
    if (s_data != NULL)
    {
        s_data->value = prog->data_start;
        s_data->equ_value = (int64_t)prog->data_start;
    }
    Symbol* s_bss = rv32_symtab_find(&prog->symtab, "_bss_start");
    if (s_bss != NULL)
    {
        s_bss->value = prog->bss_start;
        s_bss->equ_value = (int64_t)prog->bss_start;
    }
    Symbol* s_bss_end = rv32_symtab_find(&prog->symtab, "_bss_end");
    if (s_bss_end != NULL)
    {
        uint32_t bss_end = prog->bss_start + prog->bss_size;
        s_bss_end->value = bss_end;
        s_bss_end->equ_value = (int64_t)bss_end;
    }
}

static bool compute_item_size(IrItem* item, uint32_t cur_addr, AsmProgram* prog, uint32_t* out_size)
{
    char err_buf[256] = {0};
    switch (item->kind)
    {
        case IR_LABEL:
            *out_size = 0;
            return true;

        case IR_INSN: {
            if (item->section == SEC_BSS)
            {
                rv32_program_set_error(prog, item->line, "instruction '%s' not allowed in .bss section", item->text != NULL ? item->text : "");
                return false;
            }
            uint32_t sz = rv32_insn_size(item, prog);
            if (sz == 0)
            {
                return false;
            }
            *out_size = sz;
            return true;
        }

        case IR_DIR_BYTE:
            if (item->section == SEC_BSS)
            {
                rv32_program_set_error(prog, item->line, ".byte directive not allowed in .bss section");
                return false;
            }
            *out_size = (uint32_t)item->op_count;
            return true;

        case IR_DIR_HALF:
            if (item->section == SEC_BSS)
            {
                rv32_program_set_error(prog, item->line, ".half directive not allowed in .bss section");
                return false;
            }
            *out_size = (uint32_t)(item->op_count * 2U);
            return true;

        case IR_DIR_WORD:
            if (item->section == SEC_BSS)
            {
                rv32_program_set_error(prog, item->line, ".word directive not allowed in .bss section");
                return false;
            }
            *out_size = (uint32_t)(item->op_count * 4U);
            return true;

        case IR_DIR_ASCII: {
            if (item->section == SEC_BSS)
            {
                rv32_program_set_error(prog, item->line, ".ascii directive not allowed in .bss section");
                return false;
            }
            uint64_t total = 0;
            for (size_t i = 0; i < item->op_count; ++i)
            {
                if (item->ops[i].kind != OP_STRING)
                {
                    rv32_program_set_error(prog, item->line, ".ascii expects string operands");
                    return false;
                }
                total += item->ops[i].str_len;
            }
            if (total > UINT32_MAX)
            {
                rv32_program_set_error(prog, item->line, ".ascii size overflow");
                return false;
            }
            *out_size = (uint32_t)total;
            return true;
        }

        case IR_DIR_ASCIZ: {
            if (item->section == SEC_BSS)
            {
                rv32_program_set_error(prog, item->line, ".asciz directive not allowed in .bss section");
                return false;
            }
            uint64_t total = 0;
            for (size_t i = 0; i < item->op_count; ++i)
            {
                if (item->ops[i].kind != OP_STRING)
                {
                    rv32_program_set_error(prog, item->line, ".asciz expects string operands");
                    return false;
                }
                total += item->ops[i].str_len + 1U;
            }
            if (total > UINT32_MAX)
            {
                rv32_program_set_error(prog, item->line, ".asciz size overflow");
                return false;
            }
            *out_size = (uint32_t)total;
            return true;
        }

        case IR_DIR_SPACE: {
            if (item->op_count < 1 || item->op_count > 2 || item->ops[0].kind != OP_EXPR)
            {
                rv32_program_set_error(prog, item->line, ".space expects 1 or 2 expression operands");
                return false;
            }
            int64_t cnt = 0;
            if (!rv32_eval_expr(item->ops[0].expr_text, &prog->symtab, item->line, &cnt, err_buf, sizeof(err_buf)))
            {
                rv32_program_set_error(prog, item->line, ".space size error: %s", err_buf);
                return false;
            }
            if (cnt < 0 || cnt > (int64_t)0x10000000LL)
            {
                rv32_program_set_error(prog, item->line, ".space size %lld out of valid range", (long long)cnt);
                return false;
            }
            *out_size = (uint32_t)cnt;
            return true;
        }

        case IR_DIR_ALIGN: {
            if (item->op_count != 1 || item->ops[0].kind != OP_EXPR)
            {
                rv32_program_set_error(prog, item->line, ".align expects 1 expression operand");
                return false;
            }
            int64_t k = 0;
            if (!rv32_eval_expr(item->ops[0].expr_text, &prog->symtab, item->line, &k, err_buf, sizeof(err_buf)))
            {
                rv32_program_set_error(prog, item->line, ".align exponent error: %s", err_buf);
                return false;
            }
            if (k < 0 || k > 20)
            {
                rv32_program_set_error(prog, item->line, ".align exponent %lld out of range [0, 20]", (long long)k);
                return false;
            }
            uint32_t align = 1U << (uint32_t)k;
            uint32_t rem = cur_addr % align;
            *out_size = (rem == 0) ? 0U : (align - rem);
            return true;
        }
    }

    rv32_program_set_error(prog, item->line, "unknown IR item kind");
    return false;
}

static bool layout_section(AsmProgram* prog, SectionKind sec, uint32_t start_addr, uint32_t* out_size, bool* changed)
{
    uint32_t cur = start_addr;
    for (size_t i = 0; i < prog->item_count; ++i)
    {
        IrItem* item = &prog->items[i];
        if (item->section != sec)
        {
            continue;
        }

        uint32_t sz = 0;
        if (!compute_item_size(item, cur, prog, &sz))
        {
            return false;
        }
        if (item->addr != cur || item->size != sz)
        {
            *changed = true;
        }
        item->addr = cur;
        item->size = sz;

        if (item->kind == IR_LABEL && item->text != NULL)
        {
            Symbol* sym = rv32_symtab_find(&prog->symtab, item->text);
            if (sym != NULL)
            {
                if (sym->value != cur)
                {
                    *changed = true;
                }
                sym->value = cur;
                sym->section = sec;
                sym->is_defined = true;
            }
        }

        cur += sz;
    }

    uint32_t sec_size = cur - start_addr;
    *out_size = sec_size;
    return true;
}

static Symbol* find_trimmed_symbol(const SymbolTable* symtab, const char* expr)
{
    if (expr == NULL)
    {
        return NULL;
    }
    while (*expr != '\0' && isspace((unsigned char)*expr))
    {
        ++expr;
    }
    size_t len = strlen(expr);
    while (len > 0 && isspace((unsigned char)expr[len - 1]))
    {
        --len;
    }
    if (len == 0)
    {
        return NULL;
    }
    char* copy = malloc(len + 1);
    if (copy == NULL)
    {
        return NULL;
    }
    memcpy(copy, expr, len);
    copy[len] = '\0';
    Symbol* sym = rv32_symtab_find(symtab, copy);
    free(copy);
    return sym;
}

bool rv32_layout_program(AsmProgram* prog)
{
    if (prog == NULL)
    {
        return false;
    }
    if (prog->has_error)
    {
        return false;
    }

    // Start conservatively with all `la` instructions unrelaxed (8 bytes), matching GNU ld relaxation.
    for (size_t i = 0; i < prog->item_count; ++i)
    {
        prog->items[i].la_relaxed = false;
        prog->items[i].addr = 0;
        prog->items[i].size = 0;
    }

    update_predefined_symbols(prog);

    const int max_iters = 64;
    for (int iter = 0; iter < max_iters; ++iter)
    {
        bool changed = (iter == 0);
        uint32_t new_text_size = 0;
        uint32_t new_data_size = 0;
        uint32_t new_bss_size = 0;

        if (!layout_section(prog, SEC_TEXT, prog->text_start, &new_text_size, &changed))
        {
            return false;
        }
        // CPUlator rule: .data starts immediately after .text without extra 16-byte padding.
        uint32_t new_data_start = prog->text_start + new_text_size;
        if (!layout_section(prog, SEC_DATA, new_data_start, &new_data_size, &changed))
        {
            return false;
        }
        uint32_t new_bss_start = new_data_start + new_data_size;
        if (!layout_section(prog, SEC_BSS, new_bss_start, &new_bss_size, &changed))
        {
            return false;
        }

        if (prog->text_size != new_text_size || prog->data_start != new_data_start || prog->data_size != new_data_size || prog->bss_start != new_bss_start || prog->bss_size != new_bss_size)
        {
            changed = true;
        }
        prog->text_size = new_text_size;
        prog->data_start = new_data_start;
        prog->data_size = new_data_size;
        prog->bss_start = new_bss_start;
        prog->bss_size = new_bss_size;

        update_predefined_symbols(prog);

        // Update `la` relaxation flags based on converged symbol addresses in this pass.
        for (size_t i = 0; i < prog->item_count; ++i)
        {
            IrItem* item = &prog->items[i];
            if (item->kind != IR_INSN || item->text == NULL || strcmp(item->text, "la") != 0)
            {
                continue;
            }
            if (item->op_count != 2 || item->ops[1].kind != OP_EXPR)
            {
                continue;
            }
            Symbol* sym = find_trimmed_symbol(&prog->symtab, item->ops[1].expr_text);
            bool want_relax = false;
            if (sym != NULL && sym->is_defined && sym->kind != SYM_EQU && (sym->section == SEC_DATA || sym->section == SEC_BSS))
            {
                int32_t saddr = (int32_t)sym->value;
                if (saddr >= -2048 && saddr <= 2047)
                {
                    want_relax = true;
                }
            }
            if (item->la_relaxed != want_relax)
            {
                item->la_relaxed = want_relax;
                changed = true;
            }
        }

        if (!changed)
        {
            return true;
        }
    }

    rv32_program_set_error(prog, 0, "section layout failed to converge after %d iterations", max_iters);
    return false;
}
