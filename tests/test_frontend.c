#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rv32asm_frontend.h"

static void test_symtab(void)
{
    SymbolTable st;
    rv32_symtab_init(&st);
    assert(rv32_symtab_init_predefined(&st, 0x00000000U, 0x00040000U));

    Symbol* s_text = rv32_symtab_find(&st, "TEXT_START");
    assert(s_text != NULL && s_text->is_defined && s_text->value == 0x00000000U);

    Symbol* s_data = rv32_symtab_find(&st, "_data_start");
    assert(s_data != NULL && s_data->is_defined && s_data->section == SEC_DATA);

    Symbol* s_bss = rv32_symtab_find(&st, "_bss_start");
    assert(s_bss != NULL && s_bss->is_defined && s_bss->section == SEC_BSS);

    Symbol* s_bss_end = rv32_symtab_find(&st, "_bss_end");
    assert(s_bss_end != NULL && s_bss_end->is_defined && s_bss_end->section == SEC_BSS);

    Symbol* s_stack = rv32_symtab_find(&st, "_stack_top");
    assert(s_stack != NULL && s_stack->is_defined && s_stack->value == 0x00040000U);

    Symbol* foo = rv32_symtab_upsert(&st, "FOO", SYM_LABEL, SEC_TEXT, 10);
    assert(foo != NULL && !foo->is_defined);
    foo->is_defined = true;
    foo->value = 0x100U;

    Symbol* foo2 = rv32_symtab_upsert(&st, "FOO", SYM_EQU, SEC_DATA, 20);
    assert(foo2 == foo);
    assert(foo2->value == 0x100U);
    assert(rv32_symtab_find(&st, "foo") == NULL);  // case-sensitive

    rv32_symtab_free(&st);
}

static void test_registers_and_csrs(void)
{
    assert(rv32_parse_register("x0") == 0);
    assert(rv32_parse_register("x1") == 1);
    assert(rv32_parse_register("x9") == 9);
    assert(rv32_parse_register("x10") == 10);
    assert(rv32_parse_register("x31") == 31);
    assert(rv32_parse_register("zero") == 0);
    assert(rv32_parse_register("ra") == 1);
    assert(rv32_parse_register("sp") == 2);
    assert(rv32_parse_register("gp") == 3);
    assert(rv32_parse_register("tp") == 4);
    assert(rv32_parse_register("t0") == 5);
    assert(rv32_parse_register("t2") == 7);
    assert(rv32_parse_register("s0") == 8);
    assert(rv32_parse_register("fp") == 8);
    assert(rv32_parse_register("s1") == 9);
    assert(rv32_parse_register("a0") == 10);
    assert(rv32_parse_register("a7") == 17);
    assert(rv32_parse_register("s2") == 18);
    assert(rv32_parse_register("s11") == 27);
    assert(rv32_parse_register("t3") == 28);
    assert(rv32_parse_register("t6") == 31);

    // Invalid register names
    assert(rv32_parse_register(NULL) == -1);
    assert(rv32_parse_register("") == -1);
    assert(rv32_parse_register("x32") == -1);
    assert(rv32_parse_register("x-1") == -1);
    assert(rv32_parse_register("x00") == -1);
    assert(rv32_parse_register("x01") == -1);
    assert(rv32_parse_register("r0") == -1);
    assert(rv32_parse_register("t7") == -1);
    assert(rv32_parse_register("a8") == -1);
    assert(rv32_parse_register("s12") == -1);
    assert(rv32_parse_register("SP") == -1);

    SymbolTable st;
    rv32_symtab_init(&st);
    Symbol* mycsr = rv32_symtab_upsert(&st, "MY_CSR", SYM_EQU, SEC_TEXT, 1);
    mycsr->equ_value = 0x305;
    mycsr->is_defined = true;

    assert(rv32_parse_csr("mstatus", &st) == 0x300);
    assert(rv32_parse_csr("MSTATUS", &st) == 0x300);
    assert(rv32_parse_csr("mie", &st) == 0x304);
    assert(rv32_parse_csr("mtvec", &st) == 0x305);
    assert(rv32_parse_csr("mscratch", &st) == 0x340);
    assert(rv32_parse_csr("mepc", &st) == 0x341);
    assert(rv32_parse_csr("mcause", &st) == 0x342);
    assert(rv32_parse_csr("mtval", &st) == 0x343);
    assert(rv32_parse_csr("mip", &st) == 0x344);
    assert(rv32_parse_csr("mhartid", &st) == 0xF14);
    assert(rv32_parse_csr("0x300", &st) == 0x300);
    assert(rv32_parse_csr("0", &st) == 0);
    assert(rv32_parse_csr("0xFFF", &st) == 0xFFF);
    assert(rv32_parse_csr("MY_CSR", &st) == 0x305);
    assert(rv32_parse_csr("0x1000", &st) == -1);
    assert(rv32_parse_csr("-1", &st) == -1);
    assert(rv32_parse_csr("not_a_csr", &st) == -1);

    rv32_symtab_free(&st);
}

static void test_expr_eval(void)
{
    SymbolTable st;
    rv32_symtab_init(&st);
    Symbol* irq_t = rv32_symtab_upsert(&st, "IRQ_TIMER", SYM_EQU, SEC_TEXT, 1);
    irq_t->equ_value = 16;
    irq_t->is_defined = true;
    Symbol* irq_k = rv32_symtab_upsert(&st, "IRQ_KEY", SYM_EQU, SEC_TEXT, 2);
    irq_k->equ_value = 18;
    irq_k->is_defined = true;
    Symbol* scr_h = rv32_symtab_upsert(&st, "SCREEN_H", SYM_EQU, SEC_TEXT, 3);
    scr_h->equ_value = 120;
    scr_h->is_defined = true;

    int64_t val = 0;
    char err[256] = {0};

    assert(rv32_eval_expr("42", &st, 1, &val, err, sizeof(err)) && val == 42);
    assert(rv32_eval_expr("-42", &st, 1, &val, err, sizeof(err)) && val == -42);
    assert(rv32_eval_expr("0xFF202000", &st, 1, &val, err, sizeof(err)) && val == 0xFF202000LL);
    assert(rv32_eval_expr("0b101010", &st, 1, &val, err, sizeof(err)) && val == 42);
    assert(rv32_eval_expr("1 + 2 * 3", &st, 1, &val, err, sizeof(err)) && val == 7);
    assert(rv32_eval_expr("(1 + 2) * 3", &st, 1, &val, err, sizeof(err)) && val == 9);
    assert(rv32_eval_expr("(1 << IRQ_TIMER) | (1 << IRQ_KEY)", &st, 1, &val, err, sizeof(err)) && val == 0x50000LL);
    assert(rv32_eval_expr("0x80000000 | IRQ_TIMER", &st, 1, &val, err, sizeof(err)) && val == 0x80000010LL);
    assert(rv32_eval_expr("SCREEN_H * 512 / 4", &st, 1, &val, err, sizeof(err)) && val == 15360LL);
    assert(rv32_eval_expr("-'0'", &st, 1, &val, err, sizeof(err)) && val == -48);
    assert(rv32_eval_expr("-'a' + 10", &st, 1, &val, err, sizeof(err)) && val == -87);
    assert(rv32_eval_expr("'\\r'", &st, 1, &val, err, sizeof(err)) && val == '\r');
    assert(rv32_eval_expr("'\\n'", &st, 1, &val, err, sizeof(err)) && val == '\n');
    assert(rv32_eval_expr("'\\0'", &st, 1, &val, err, sizeof(err)) && val == 0);
    assert(rv32_eval_expr("'\\b'", &st, 1, &val, err, sizeof(err)) && val == '\b');
    assert(rv32_eval_expr("'\\t'", &st, 1, &val, err, sizeof(err)) && val == '\t');
    assert(rv32_eval_expr("'\\x41'", &st, 1, &val, err, sizeof(err)) && val == 0x41);
    assert(rv32_eval_expr("'\\\\'", &st, 1, &val, err, sizeof(err)) && val == '\\');
    assert(rv32_eval_expr("'\\''", &st, 1, &val, err, sizeof(err)) && val == '\'');
    assert(rv32_eval_expr("~0", &st, 1, &val, err, sizeof(err)) && val == -1);
    assert(rv32_eval_expr("~-1", &st, 1, &val, err, sizeof(err)) && val == 0);
    assert(rv32_eval_expr("--5", &st, 1, &val, err, sizeof(err)) && val == 5);
    assert(rv32_eval_expr("+-3", &st, 1, &val, err, sizeof(err)) && val == -3);
    assert(rv32_eval_expr("(-16) >> 2", &st, 1, &val, err, sizeof(err)) && val == -4);
    assert(rv32_eval_expr("(-9223372036854775807 - 1) % -1", &st, 1, &val, err, sizeof(err)) && val == 0);
    assert(rv32_eval_expr("(0xF0 & 0x3C) ^ 0x0F | 0x100", &st, 1, &val, err, sizeof(err)) && val == ((0x30 ^ 0x0F) | 0x100));
    assert(rv32_eval_expr("100 % 7 + (64 >> 2)", &st, 1, &val, err, sizeof(err)) && val == 18);

    // Invalid expressions
    assert(!rv32_eval_expr("(-9223372036854775807 - 1) / -1", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("UNKNOWN_SYM + 1", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("10 / 0", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("10 % 0", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("1 << 64", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("1 << -1", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("(1 + 2", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("1 2", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("0x", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("0b12", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("123abc", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("0x12G", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("1 + * 2", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("''", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("'ab'", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("'\\", &st, 1, &val, err, sizeof(err)));
    assert(!rv32_eval_expr("'\\x", &st, 1, &val, err, sizeof(err)));

    rv32_symtab_free(&st);
}

static void test_parser_valid(void)
{
    const char* src =
        "# comment line\n"
        ".equ BASE, 0x1000\n"
        ".equ OFF, BASE + 16\n"
        ".globl _start\n"
        "_start:\n"
        "L1: L2: addi x1, x0, 'A' # inline comment\n"
        "        lw t0, (sp)\n"
        "        sw t0, -4(sp)\n"
        "        li t1, '#' # hash char\n"
        ".data\n"
        "MSG:    .asciz \"a#b\\n\\t\\r\\b\\0\\\\\\\"\\'\"\n"
        "RAW:    .ascii \"XY\"\n"
        "ARR:    .byte 1, -2, 0xFF\n"
        "HALF:   .half 0x1234, -1\n"
        "WORD:   .word _start, OFF\n"
        "PAD:    .space 8\n"
        "        .align 2\n"
        ".bss\n"
        "BUF:    .space 32\n"
        "        .align 4\n";

    AsmProgram prog;
    rv32_program_init(&prog);
    assert(rv32_parse_source(src, &prog));
    assert(!prog.has_error);

    Symbol* s_start = rv32_symtab_find(&prog.symtab, "_start");
    assert(s_start != NULL && s_start->is_defined && s_start->is_global && s_start->section == SEC_TEXT);

    Symbol* s_off = rv32_symtab_find(&prog.symtab, "OFF");
    assert(s_off != NULL && s_off->kind == SYM_EQU && s_off->equ_value == 0x1010);

    // Find lw t0, (sp) and verify omitted imm becomes "0"
    bool found_lw = false;
    bool found_msg = false;
    for (size_t i = 0; i < prog.item_count; ++i)
    {
        const IrItem* it = &prog.items[i];
        if (it->kind == IR_INSN && strcmp(it->text, "lw") == 0)
        {
            found_lw = true;
            assert(it->op_count == 2);
            assert(it->ops[0].kind == OP_REG && it->ops[0].reg == 5);
            assert(it->ops[1].kind == OP_MEM && it->ops[1].reg == 2 && strcmp(it->ops[1].expr_text, "0") == 0);
        }
        if (it->kind == IR_DIR_ASCIZ)
        {
            found_msg = true;
            assert(it->op_count == 1 && it->ops[0].kind == OP_STRING);
            const uint8_t expected[] = {'a', '#', 'b', '\n', '\t', '\r', '\b', '\0', '\\', '"', '\''};
            assert(it->ops[0].str_len == sizeof(expected));
            assert(memcmp(it->ops[0].str_bytes, expected, sizeof(expected)) == 0);
        }
    }
    assert(found_lw);
    assert(found_msg);

    rv32_program_free(&prog);

    // Valid memory operand expressions and jalr forms
    const char* valid_mem_src =
        ".text\n"
        "  lw t0, (1+2)(sp)\n"
        "  lw t0, ((1+2)*4)(t1)\n"
        "  lw t0, -(4)(sp)\n"
        "  lw t0, 4 ( sp )\n"
        "  lw t0, ( sp )\n"
        "  addi a0, a1, (1+2)\n"
        "  addi a0, a1, -(1+2)\n"
        "  jalr ra, 0(sp)\n"
        "  jalr ra, sp\n"
        "  jalr sp\n"
        "  li t0, '\\''\n"
        "  li t0, '\\\\'\n"
        ".data\n"
        "  .ascii \"a\", \"b\"\n"
        "  .asciz \"a\", \"b\"\n"
        ".text\n"
        ".L0:\n"
        "  nop\n";
    AsmProgram valid_mem_prog;
    rv32_program_init(&valid_mem_prog);
    assert(rv32_parse_source(valid_mem_src, &valid_mem_prog));
    assert(!valid_mem_prog.has_error);
    rv32_program_free(&valid_mem_prog);

    // CRLF line endings parsing
    const char* crlf_src = ".text\r\n.globl _start\r\n_start:\r\n  nop\r\n";
    AsmProgram crlf_prog;
    rv32_program_init(&crlf_prog);
    assert(rv32_parse_source(crlf_src, &crlf_prog));
    assert(!crlf_prog.has_error);
    rv32_program_free(&crlf_prog);
}

static void assert_parse_fails(const char* src)
{
    AsmProgram prog;
    rv32_program_init(&prog);
    bool ok = rv32_parse_source(src, &prog);
    assert(!ok && prog.has_error);
    rv32_program_free(&prog);

    // Valid memory operand expressions and jalr forms
    const char* valid_mem_src =
        ".text\n"
        "  lw t0, (1+2)(sp)\n"
        "  lw t0, ((1+2)*4)(t1)\n"
        "  lw t0, -(4)(sp)\n"
        "  lw t0, 4 ( sp )\n"
        "  lw t0, ( sp )\n"
        "  addi a0, a1, (1+2)\n"
        "  addi a0, a1, -(1+2)\n"
        "  jalr ra, 0(sp)\n"
        "  jalr ra, sp\n"
        "  jalr sp\n"
        "  li t0, '\\''\n"
        "  li t0, '\\\\'\n"
        ".data\n"
        "  .ascii \"a\", \"b\"\n"
        "  .asciz \"a\", \"b\"\n"
        ".text\n"
        ".L0:\n"
        "  nop\n";
    AsmProgram valid_mem_prog;
    rv32_program_init(&valid_mem_prog);
    assert(rv32_parse_source(valid_mem_src, &valid_mem_prog));
    assert(!valid_mem_prog.has_error);
    rv32_program_free(&valid_mem_prog);

    // CRLF line endings parsing
    const char* crlf_src = ".text\r\n.globl _start\r\n_start:\r\n  nop\r\n";
    AsmProgram crlf_prog;
    rv32_program_init(&crlf_prog);
    assert(rv32_parse_source(crlf_src, &crlf_prog));
    assert(!crlf_prog.has_error);
    rv32_program_free(&crlf_prog);
}

static void test_parser_errors(void)
{
    // Duplicate label
    assert_parse_fails("L1:\n  nop\nL1:\n  nop\n");
    // .equ redefinition
    assert_parse_fails(".equ X, 1\n.equ X, 2\n");
    // .equ colliding with label
    assert_parse_fails("FOO:\n.equ FOO, 1\n");
    // Unknown directive
    assert_parse_fails(".section .rodata\n");
    assert_parse_fails(".float 1.0\n");
    // Invalid items in .bss
    assert_parse_fails(".bss\n.word 1\n");
    assert_parse_fails(".bss\n.byte 0\n");
    assert_parse_fails(".bss\n.half 0\n");
    assert_parse_fails(".bss\n.ascii \"a\"\n");
    assert_parse_fails(".bss\n.asciz \"a\"\n");
    assert_parse_fails(".bss\nnop\n");
    // Invalid memory operand & base register
    assert_parse_fails("lw t0, 0(x32)\n");
    assert_parse_fails("lw t0, 12\n");
    assert_parse_fails("lw t0, (1+2)\n");
    assert_parse_fails("lw t0, 0()\n");
    assert_parse_fails("lw t0, ()\n");
    // Predefined symbol redefinition
    assert_parse_fails("TEXT_START: nop\n");
    assert_parse_fails(".equ _stack_top, 0x1000\n");
    // Directive name used as label
    assert_parse_fails(".text: nop\n");
    assert_parse_fails(".data: nop\n");
    // Label starting with digit
    assert_parse_fails("123: nop\n");
    // Directive operand count / format checks
    assert_parse_fails(".text 123\n");
    assert_parse_fails(".data 123\n");
    assert_parse_fails(".bss 123\n");
    assert_parse_fails(".align\n");
    assert_parse_fails(".align 2, 0\n");
    assert_parse_fails(".space\n");
    assert_parse_fails(".space 1, 2, 3\n");
    assert_parse_fails(".globl\n");
    assert_parse_fails(".globl 123\n");
    assert_parse_fails(".equ A\n");
    assert_parse_fails(".equ A, 1, 2\n");
    assert_parse_fails(".data\n.byte\n");
    assert_parse_fails(".data\n.half\n");
    assert_parse_fails(".data\n.word\n");
    assert_parse_fails(".data\n.ascii\n");
    assert_parse_fails(".data\n.asciz\n");
    // Syntax errors
    assert_parse_fails("add x1, , x2\n");
    assert_parse_fails("add x1, x2,\n");
    assert_parse_fails(".data\n.asciz \"unterminated\n");
}

int main(void)
{
    test_symtab();
    test_registers_and_csrs();
    test_expr_eval();
    test_parser_valid();
    test_parser_errors();
    printf("test_frontend: ALL PASSED\n");
    return 0;
}
