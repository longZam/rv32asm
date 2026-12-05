#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frontend_internal.h"
#include "rv32asm_frontend.h"

typedef struct
{
    const char* name;
    int reg_num;
} RegAlias;

static const RegAlias kRegAliases[] = {
    {"zero", 0},
    {"ra", 1},
    {"sp", 2},
    {"gp", 3},
    {"tp", 4},
    {"t0", 5},
    {"t1", 6},
    {"t2", 7},
    {"s0", 8},
    {"fp", 8},
    {"s1", 9},
    {"a0", 10},
    {"a1", 11},
    {"a2", 12},
    {"a3", 13},
    {"a4", 14},
    {"a5", 15},
    {"a6", 16},
    {"a7", 17},
    {"s2", 18},
    {"s3", 19},
    {"s4", 20},
    {"s5", 21},
    {"s6", 22},
    {"s7", 23},
    {"s8", 24},
    {"s9", 25},
    {"s10", 26},
    {"s11", 27},
    {"t3", 28},
    {"t4", 29},
    {"t5", 30},
    {"t6", 31},
};

typedef struct
{
    const char* name;
    int csr_num;
} CsrAlias;

static const CsrAlias kCsrAliases[] = {
    {"mstatus", 0x300},
    {"mie", 0x304},
    {"mtvec", 0x305},
    {"mscratch", 0x340},
    {"mepc", 0x341},
    {"mcause", 0x342},
    {"mtval", 0x343},
    {"mip", 0x344},
    {"mhartid", 0xF14},
};

int rv32_parse_register(const char* token)
{
    if (token == NULL)
    {
        return -1;
    }
    const char* s = NULL;
    size_t len = 0;
    rv32_trim_range(token, strlen(token), &s, &len);
    if (len == 0 || len > 4)
    {
        return -1;
    }
    char buf[8];
    memcpy(buf, s, len);
    buf[len] = '\0';

    if (buf[0] == 'x' && len >= 2 && len <= 3)
    {
        if (len == 2 && buf[1] >= '0' && buf[1] <= '9')
        {
            return buf[1] - '0';
        }
        if (len == 3 && buf[1] >= '1' && buf[1] <= '3' && buf[2] >= '0' && buf[2] <= '9')
        {
            int num = (buf[1] - '0') * 10 + (buf[2] - '0');
            if (num <= 31)
            {
                return num;
            }
        }
        return -1;
    }

    for (size_t i = 0; i < sizeof(kRegAliases) / sizeof(kRegAliases[0]); ++i)
    {
        if (strcmp(buf, kRegAliases[i].name) == 0)
        {
            return kRegAliases[i].reg_num;
        }
    }
    return -1;
}

int rv32_parse_csr(const char* token, const SymbolTable* symtab)
{
    if (token == NULL)
    {
        return -1;
    }
    const char* s = NULL;
    size_t len = 0;
    rv32_trim_range(token, strlen(token), &s, &len);
    if (len == 0)
    {
        return -1;
    }
    char* copy = rv32_strndup(s, len);
    if (copy == NULL)
    {
        return -1;
    }
    for (size_t i = 0; i < sizeof(kCsrAliases) / sizeof(kCsrAliases[0]); ++i)
    {
        if (rv32_str_eq_ci(copy, kCsrAliases[i].name))
        {
            free(copy);
            return kCsrAliases[i].csr_num;
        }
    }
    int64_t val = 0;
    bool ok = rv32_eval_expr(copy, symtab, 0, &val, NULL, 0);
    free(copy);
    if (!ok || val < 0 || val > 0xFFF)
    {
        return -1;
    }
    return (int)val;
}

static IrItem* rv32_append_item(AsmProgram* prog, IrKind kind, SectionKind section, int line, const char* source_line, const char* text)
{
    if (prog->item_count == prog->item_capacity)
    {
        size_t new_cap = (prog->item_capacity == 0) ? 64 : (prog->item_capacity * 2);
        IrItem* next = realloc(prog->items, new_cap * sizeof(IrItem));
        if (next == NULL)
        {
            rv32_program_set_error(prog, line, "out of memory allocating IR item");
            return NULL;
        }
        prog->items = next;
        prog->item_capacity = new_cap;
    }
    IrItem* item = &prog->items[prog->item_count++];
    memset(item, 0, sizeof(*item));
    item->kind = kind;
    item->section = section;
    item->line = line;
    if (source_line != NULL)
    {
        item->source_line = rv32_strdup(source_line);
        if (item->source_line == NULL)
        {
            rv32_program_set_error(prog, line, "out of memory copying source line");
            return NULL;
        }
    }
    if (text != NULL)
    {
        item->text = rv32_strdup(text);
        if (item->text == NULL)
        {
            rv32_program_set_error(prog, line, "out of memory copying item text");
            return NULL;
        }
    }
    return item;
}

static bool rv32_is_load_store_mnemonic(const char* m)
{
    return strcmp(m, "lb") == 0 || strcmp(m, "lh") == 0 || strcmp(m, "lw") == 0 || strcmp(m, "lbu") == 0 || strcmp(m, "lhu") == 0 || strcmp(m, "sb") == 0 || strcmp(m, "sh") == 0 || strcmp(m, "sw") == 0;
}

static bool rv32_parse_mem_operand(const char* raw, Operand* out_op, AsmProgram* prog, int line)
{
    size_t len = strlen(raw);
    if (len < 3 || raw[len - 1] != ')')
    {
        rv32_program_set_error(prog, line, "invalid memory operand '%s' (expected imm(rs1))", raw);
        return false;
    }

    int depth = 0;
    size_t open_idx = SIZE_MAX;
    for (size_t i = len; i > 0; --i)
    {
        char c = raw[i - 1];
        if (c == ')')
        {
            ++depth;
        }
        else if (c == '(')
        {
            --depth;
            if (depth == 0)
            {
                open_idx = i - 1;
                break;
            }
        }
    }
    if (open_idx == SIZE_MAX)
    {
        rv32_program_set_error(prog, line, "unmatched parenthesis in memory operand '%s'", raw);
        return false;
    }

    const char* reg_start = NULL;
    size_t reg_len = 0;
    rv32_trim_range(raw + open_idx + 1, (len - 1) - (open_idx + 1), &reg_start, &reg_len);
    char* reg_tok = rv32_strndup(reg_start, reg_len);
    if (reg_tok == NULL)
    {
        rv32_program_set_error(prog, line, "out of memory parsing memory base register");
        return false;
    }
    int base_reg = rv32_parse_register(reg_tok);
    if (base_reg < 0)
    {
        rv32_program_set_error(prog, line, "invalid base register '%s' in memory operand '%s'", reg_tok, raw);
        free(reg_tok);
        return false;
    }
    free(reg_tok);

    const char* off_start = NULL;
    size_t off_len = 0;
    rv32_trim_range(raw, open_idx, &off_start, &off_len);
    char* off_expr = (off_len == 0) ? rv32_strdup("0") : rv32_strndup(off_start, off_len);
    if (off_expr == NULL)
    {
        rv32_program_set_error(prog, line, "out of memory copying memory offset expression");
        return false;
    }

    out_op->kind = OP_MEM;
    out_op->reg = base_reg;
    out_op->expr_text = off_expr;
    out_op->str_bytes = NULL;
    out_op->str_len = 0;
    return true;
}

static bool rv32_parse_directive(const char* dir_lower, const char* rest, SectionKind* cur_section, int line, const char* trimmed_line, AsmProgram* prog)
{
    char err_buf[256] = {0};
    StrList ops = {0};
    if (!rv32_split_operands(rest, &ops, err_buf, sizeof(err_buf)))
    {
        rv32_program_set_error(prog, line, "%s", err_buf);
        return false;
    }

    if (strcmp(dir_lower, ".text") == 0)
    {
        if (ops.count != 0)
        {
            rv32_program_set_error(prog, line, ".text directive does not take operands");
            rv32_strlist_free(&ops);
            return false;
        }
        *cur_section = SEC_TEXT;
        rv32_strlist_free(&ops);
        return true;
    }
    if (strcmp(dir_lower, ".data") == 0)
    {
        if (ops.count != 0)
        {
            rv32_program_set_error(prog, line, ".data directive does not take operands");
            rv32_strlist_free(&ops);
            return false;
        }
        *cur_section = SEC_DATA;
        rv32_strlist_free(&ops);
        return true;
    }
    if (strcmp(dir_lower, ".bss") == 0)
    {
        if (ops.count != 0)
        {
            rv32_program_set_error(prog, line, ".bss directive does not take operands");
            rv32_strlist_free(&ops);
            return false;
        }
        *cur_section = SEC_BSS;
        rv32_strlist_free(&ops);
        return true;
    }
    if (strcmp(dir_lower, ".globl") == 0 || strcmp(dir_lower, ".global") == 0)
    {
        if (ops.count == 0)
        {
            rv32_program_set_error(prog, line, "%s directive requires at least one symbol", dir_lower);
            rv32_strlist_free(&ops);
            return false;
        }
        for (size_t i = 0; i < ops.count; ++i)
        {
            if (!rv32_is_valid_ident(ops.items[i]))
            {
                rv32_program_set_error(prog, line, "invalid symbol name '%s' in %s", ops.items[i], dir_lower);
                rv32_strlist_free(&ops);
                return false;
            }
            Symbol* sym = rv32_symtab_upsert(&prog->symtab, ops.items[i], SYM_LABEL, *cur_section, line);
            if (sym == NULL)
            {
                rv32_program_set_error(prog, line, "out of memory registering global symbol '%s'", ops.items[i]);
                rv32_strlist_free(&ops);
                return false;
            }
            sym->is_global = true;
        }
        rv32_strlist_free(&ops);
        return true;
    }
    if (strcmp(dir_lower, ".equ") == 0)
    {
        if (ops.count != 2)
        {
            rv32_program_set_error(prog, line, ".equ directive requires exactly 2 operands (name, expr)");
            rv32_strlist_free(&ops);
            return false;
        }
        if (!rv32_is_valid_ident(ops.items[0]))
        {
            rv32_program_set_error(prog, line, "invalid .equ symbol name '%s'", ops.items[0]);
            rv32_strlist_free(&ops);
            return false;
        }
        Symbol* existing = rv32_symtab_find(&prog->symtab, ops.items[0]);
        if (existing != NULL && existing->is_defined)
        {
            rv32_program_set_error(prog, line, "redefinition of symbol '%s' in .equ", ops.items[0]);
            rv32_strlist_free(&ops);
            return false;
        }
        int64_t val = 0;
        if (!rv32_eval_expr(ops.items[1], &prog->symtab, line, &val, err_buf, sizeof(err_buf)))
        {
            rv32_program_set_error(prog, line, "invalid .equ expression for '%s': %s", ops.items[0], err_buf);
            rv32_strlist_free(&ops);
            return false;
        }
        Symbol* sym = rv32_symtab_upsert(&prog->symtab, ops.items[0], SYM_EQU, *cur_section, line);
        if (sym == NULL)
        {
            rv32_program_set_error(prog, line, "out of memory inserting .equ symbol '%s'", ops.items[0]);
            rv32_strlist_free(&ops);
            return false;
        }
        sym->kind = SYM_EQU;
        sym->section = *cur_section;
        sym->equ_value = val;
        sym->value = (uint32_t)val;
        sym->is_defined = true;
        sym->line = line;
        rv32_strlist_free(&ops);
        return true;
    }

    IrKind kind;
    bool is_string_dir = false;
    if (strcmp(dir_lower, ".byte") == 0)
    {
        kind = IR_DIR_BYTE;
    }
    else if (strcmp(dir_lower, ".half") == 0)
    {
        kind = IR_DIR_HALF;
    }
    else if (strcmp(dir_lower, ".word") == 0)
    {
        kind = IR_DIR_WORD;
    }
    else if (strcmp(dir_lower, ".ascii") == 0)
    {
        kind = IR_DIR_ASCII;
        is_string_dir = true;
    }
    else if (strcmp(dir_lower, ".asciz") == 0)
    {
        kind = IR_DIR_ASCIZ;
        is_string_dir = true;
    }
    else if (strcmp(dir_lower, ".space") == 0)
    {
        kind = IR_DIR_SPACE;
    }
    else if (strcmp(dir_lower, ".align") == 0)
    {
        kind = IR_DIR_ALIGN;
    }
    else
    {
        rv32_program_set_error(prog, line, "unsupported directive '%s'", dir_lower);
        rv32_strlist_free(&ops);
        return false;
    }

    if (*cur_section == SEC_BSS && kind != IR_DIR_SPACE && kind != IR_DIR_ALIGN)
    {
        rv32_program_set_error(prog, line, "directive '%s' is not allowed in .bss section", dir_lower);
        rv32_strlist_free(&ops);
        return false;
    }

    if (kind == IR_DIR_ALIGN && ops.count != 1)
    {
        rv32_program_set_error(prog, line, ".align directive requires exactly 1 operand");
        rv32_strlist_free(&ops);
        return false;
    }
    if (kind == IR_DIR_SPACE && (ops.count < 1 || ops.count > 2))
    {
        rv32_program_set_error(prog, line, ".space directive requires 1 or 2 operands");
        rv32_strlist_free(&ops);
        return false;
    }
    if (ops.count == 0)
    {
        rv32_program_set_error(prog, line, "directive '%s' requires at least 1 operand", dir_lower);
        rv32_strlist_free(&ops);
        return false;
    }

    IrItem* item = rv32_append_item(prog, kind, *cur_section, line, trimmed_line, NULL);
    if (item == NULL)
    {
        rv32_strlist_free(&ops);
        return false;
    }
    item->ops = calloc(ops.count, sizeof(Operand));
    if (item->ops == NULL)
    {
        rv32_program_set_error(prog, line, "out of memory allocating directive operands");
        rv32_strlist_free(&ops);
        return false;
    }
    item->op_count = ops.count;

    for (size_t i = 0; i < ops.count; ++i)
    {
        if (is_string_dir)
        {
            uint8_t* bytes = NULL;
            size_t blen = 0;
            if (!rv32_parse_string_literal(ops.items[i], &bytes, &blen, err_buf, sizeof(err_buf)))
            {
                rv32_program_set_error(prog, line, "%s in %s", err_buf, dir_lower);
                rv32_strlist_free(&ops);
                return false;
            }
            item->ops[i].kind = OP_STRING;
            item->ops[i].str_bytes = bytes;
            item->ops[i].str_len = blen;
        }
        else
        {
            item->ops[i].kind = OP_EXPR;
            item->ops[i].expr_text = rv32_strdup(ops.items[i]);
            if (item->ops[i].expr_text == NULL)
            {
                rv32_program_set_error(prog, line, "out of memory copying operand expression");
                rv32_strlist_free(&ops);
                return false;
            }
        }
    }

    rv32_strlist_free(&ops);
    return true;
}

static bool rv32_parse_instruction(const char* mnem_lower, const char* rest, SectionKind cur_section, int line, const char* trimmed_line, AsmProgram* prog)
{
    if (cur_section == SEC_BSS)
    {
        rv32_program_set_error(prog, line, "instruction '%s' is not allowed in .bss section", mnem_lower);
        return false;
    }

    char err_buf[256] = {0};
    StrList ops = {0};
    if (!rv32_split_operands(rest, &ops, err_buf, sizeof(err_buf)))
    {
        rv32_program_set_error(prog, line, "%s", err_buf);
        return false;
    }

    IrItem* item = rv32_append_item(prog, IR_INSN, cur_section, line, trimmed_line, mnem_lower);
    if (item == NULL)
    {
        rv32_strlist_free(&ops);
        return false;
    }

    if (ops.count > 0)
    {
        item->ops = calloc(ops.count, sizeof(Operand));
        if (item->ops == NULL)
        {
            rv32_program_set_error(prog, line, "out of memory allocating instruction operands");
            rv32_strlist_free(&ops);
            return false;
        }
        item->op_count = ops.count;
    }

    bool is_mem_insn = rv32_is_load_store_mnemonic(mnem_lower);
    bool is_jalr = (strcmp(mnem_lower, "jalr") == 0);

    for (size_t i = 0; i < ops.count; ++i)
    {
        const char* tok = ops.items[i];
        bool parse_as_mem = false;
        if (is_mem_insn && i == 1)
        {
            parse_as_mem = true;
        }
        else if (is_jalr && ops.count == 2 && i == 1 && strchr(tok, '(') != NULL)
        {
            parse_as_mem = true;
        }

        if (parse_as_mem)
        {
            if (!rv32_parse_mem_operand(tok, &item->ops[i], prog, line))
            {
                rv32_strlist_free(&ops);
                return false;
            }
            continue;
        }

        int reg = rv32_parse_register(tok);
        if (reg >= 0)
        {
            item->ops[i].kind = OP_REG;
            item->ops[i].reg = reg;
        }
        else
        {
            item->ops[i].kind = OP_EXPR;
            item->ops[i].expr_text = rv32_strdup(tok);
            if (item->ops[i].expr_text == NULL)
            {
                rv32_program_set_error(prog, line, "out of memory copying operand");
                rv32_strlist_free(&ops);
                return false;
            }
        }
    }

    rv32_strlist_free(&ops);
    return true;
}

static bool is_reserved_directive_name(const char* name)
{
    if (name == NULL)
    {
        return false;
    }
    static const char* const kReservedDirectives[] = {
        ".text", ".data", ".bss", ".globl", ".global",
        ".equ", ".byte", ".half", ".word", ".ascii",
        ".asciz", ".space", ".align"};
    for (size_t i = 0; i < sizeof(kReservedDirectives) / sizeof(kReservedDirectives[0]); ++i)
    {
        if (strcasecmp(name, kReservedDirectives[i]) == 0)
        {
            return true;
        }
    }
    return false;
}

static bool rv32_parse_line(const char* raw_line, size_t raw_len, int line_num, SectionKind* cur_section, AsmProgram* prog)
{
    size_t code_len = rv32_strip_comment_len(raw_line, raw_len);
    const char* s = NULL;
    size_t len = 0;
    rv32_trim_range(raw_line, code_len, &s, &len);
    if (len == 0)
    {
        return true;
    }

    char* trimmed_line = rv32_strndup(s, len);
    if (trimmed_line == NULL)
    {
        rv32_program_set_error(prog, line_num, "out of memory copying line");
        return false;
    }

    const char* p = trimmed_line;
    // Consume zero or more leading labels on this line.
    while (*p != '\0')
    {
        while (*p != '\0' && isspace((unsigned char)*p))
        {
            ++p;
        }
        if (*p == '\0')
        {
            break;
        }
        if (!rv32_is_ident_start(*p))
        {
            break;
        }
        const char* ident_end = p + 1;
        while (*ident_end != '\0' && rv32_is_ident_cont(*ident_end))
        {
            ++ident_end;
        }
        const char* after_ws = ident_end;
        while (*after_ws != '\0' && isspace((unsigned char)*after_ws))
        {
            ++after_ws;
        }
        if (*after_ws != ':')
        {
            break;
        }

        char* label_name = rv32_strndup(p, (size_t)(ident_end - p));
        if (label_name == NULL)
        {
            free(trimmed_line);
            rv32_program_set_error(prog, line_num, "out of memory copying label");
            return false;
        }
        if (is_reserved_directive_name(label_name))
        {
            rv32_program_set_error(prog, line_num, "reserved directive name '%s' cannot be used as a label", label_name);
            free(label_name);
            free(trimmed_line);
            return false;
        }
        Symbol* existing = rv32_symtab_find(&prog->symtab, label_name);
        if (existing != NULL && existing->is_defined)
        {
            rv32_program_set_error(prog, line_num, "duplicate label '%s' (previously defined at line %d)", label_name, existing->line);
            free(label_name);
            free(trimmed_line);
            return false;
        }
        Symbol* sym = rv32_symtab_upsert(&prog->symtab, label_name, SYM_LABEL, *cur_section, line_num);
        if (sym == NULL)
        {
            rv32_program_set_error(prog, line_num, "out of memory inserting label '%s'", label_name);
            free(label_name);
            free(trimmed_line);
            return false;
        }
        sym->kind = SYM_LABEL;
        sym->section = *cur_section;
        sym->is_defined = true;
        sym->line = line_num;

        IrItem* lbl_item = rv32_append_item(prog, IR_LABEL, *cur_section, line_num, trimmed_line, label_name);
        free(label_name);
        if (lbl_item == NULL)
        {
            free(trimmed_line);
            return false;
        }
        p = after_ws + 1;
    }

    while (*p != '\0' && isspace((unsigned char)*p))
    {
        ++p;
    }
    if (*p == '\0')
    {
        free(trimmed_line);
        return true;
    }

    // Parse mnemonic or directive token.
    const char* tok_start = p;
    while (*p != '\0' && !isspace((unsigned char)*p))
    {
        ++p;
    }
    size_t tok_len = (size_t)(p - tok_start);
    char* tok_lower = rv32_strndup(tok_start, tok_len);
    if (tok_lower == NULL)
    {
        free(trimmed_line);
        rv32_program_set_error(prog, line_num, "out of memory copying token");
        return false;
    }
    for (size_t i = 0; i < tok_len; ++i)
    {
        tok_lower[i] = (char)tolower((unsigned char)tok_lower[i]);
    }

    bool ok = false;
    if (tok_lower[0] == '.')
    {
        ok = rv32_parse_directive(tok_lower, p, cur_section, line_num, trimmed_line, prog);
    }
    else
    {
        if (!rv32_is_ident_start(tok_lower[0]))
        {
            rv32_program_set_error(prog, line_num, "unexpected token '%s'", tok_lower);
            ok = false;
        }
        else
        {
            ok = rv32_parse_instruction(tok_lower, p, *cur_section, line_num, trimmed_line, prog);
        }
    }

    free(tok_lower);
    free(trimmed_line);
    return ok;
}

bool rv32_parse_source(const char* source, AsmProgram* prog)
{
    if (prog == NULL)
    {
        return false;
    }
    if (source == NULL)
    {
        rv32_program_set_error(prog, 0, "null source input");
        return false;
    }
    if (rv32_symtab_find(&prog->symtab, "TEXT_START") == NULL)
    {
        if (!rv32_symtab_init_predefined(&prog->symtab, prog->text_start, RV32_DEFAULT_STACK_TOP))
        {
            rv32_program_set_error(prog, 0, "failed to initialize predefined symbols");
            return false;
        }
    }

    SectionKind cur_section = SEC_TEXT;
    int line_num = 1;
    const char* p = source;
    while (*p != '\0')
    {
        const char* line_start = p;
        while (*p != '\0' && *p != '\n')
        {
            ++p;
        }
        size_t line_len = (size_t)(p - line_start);
        if (line_len > 0 && line_start[line_len - 1] == '\r')
        {
            --line_len;
        }
        if (!rv32_parse_line(line_start, line_len, line_num, &cur_section, prog))
        {
            return false;
        }
        if (*p == '\n')
        {
            ++p;
        }
        ++line_num;
    }
    return !prog->has_error;
}

bool rv32_parse_file(const char* filepath, AsmProgram* prog)
{
    if (prog == NULL)
    {
        return false;
    }
    if (filepath == NULL || filepath[0] == '\0')
    {
        rv32_program_set_error(prog, 0, "invalid input file path");
        return false;
    }
    FILE* fp = fopen(filepath, "rb");
    if (fp == NULL)
    {
        rv32_program_set_error(prog, 0, "cannot open input file '%s'", filepath);
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        rv32_program_set_error(prog, 0, "failed to seek input file '%s'", filepath);
        return false;
    }
    long fsize = ftell(fp);
    if (fsize < 0)
    {
        fclose(fp);
        rv32_program_set_error(prog, 0, "failed to determine size of '%s'", filepath);
        return false;
    }
    if (fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        rv32_program_set_error(prog, 0, "failed to rewind input file '%s'", filepath);
        return false;
    }
    char* buf = malloc((size_t)fsize + 1);
    if (buf == NULL)
    {
        fclose(fp);
        rv32_program_set_error(prog, 0, "out of memory reading '%s'", filepath);
        return false;
    }
    if (fsize > 0)
    {
        size_t nread = fread(buf, 1, (size_t)fsize, fp);
        if (nread != (size_t)fsize)
        {
            free(buf);
            fclose(fp);
            rv32_program_set_error(prog, 0, "failed to read input file '%s'", filepath);
            return false;
        }
    }
    buf[fsize] = '\0';
    fclose(fp);

    bool ok = rv32_parse_source(buf, prog);
    free(buf);
    return ok;
}
