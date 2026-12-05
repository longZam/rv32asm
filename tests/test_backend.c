#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rv32asm_backend.h"
#include "rv32asm_frontend.h"

static uint32_t read_le32(const uint8_t* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool assemble_src(const char* src, uint8_t** out_buf, size_t* out_size, AsmProgram* out_prog)
{
    AsmProgram local;
    AsmProgram* prog = (out_prog != NULL) ? out_prog : &local;
    rv32_program_init(prog);

    bool ok = rv32_parse_source(src, prog) && rv32_layout_program(prog) && rv32_emit_binary(prog, out_buf, out_size);
    if (out_prog == NULL)
    {
        rv32_program_free(prog);
    }
    return ok;
}

static void assert_single_word(const char* src, uint32_t expected_word)
{
    uint8_t* buf = NULL;
    size_t sz = 0;
    assert(assemble_src(src, &buf, &sz, NULL));
    assert(sz == 4);
    uint32_t got = read_le32(buf);
    if (got != expected_word)
    {
        fprintf(stderr, "Mismatch for '%s': got 0x%08X expected 0x%08X\n", src, got, expected_word);
        free(buf);
        assert(got == expected_word);
    }
    free(buf);
}

static void assert_assemble_fails(const char* src)
{
    uint8_t* buf = NULL;
    size_t sz = 0;
    AsmProgram prog;
    bool ok = assemble_src(src, &buf, &sz, &prog);
    assert(!ok && prog.has_error);
    assert(buf == NULL && sz == 0);
    rv32_program_free(&prog);
}

static void test_format_encoders(void)
{
    // add x1, x2, x3 -> 0x003100B3
    assert(rv32_encode_r(0x33, 1, 0, 2, 3, 0x00) == 0x003100B3U);
    // sub x1, x2, x3 -> 0x403100B3
    assert(rv32_encode_r(0x33, 1, 0, 2, 3, 0x20) == 0x403100B3U);
    // addi sp, sp, -32 -> 0xFE010113
    assert(rv32_encode_i(0x13, 2, 0, 2, -32) == 0xFE010113U);
    // sw ra, 28(sp) -> 0x00112E23
    assert(rv32_encode_s(0x23, 2, 2, 1, 28) == 0x00112E23U);
    // beq x1, x2, -4 -> imm13 = -4 (0x1FFC)
    assert(rv32_encode_b(0x63, 0, 1, 2, -4) == 0xFE208EE3U);
    // lui sp, 0x04000 -> 0x04000137
    assert(rv32_encode_u(0x37, 2, 0x04000U) == 0x04000137U);
    // jal x0, -4 -> 0xFFDFF06F
    assert(rv32_encode_j(0x6F, 0, -4) == 0xFFDFF06FU);
}

static void test_all_56_cpu_instructions(void)
{
    // 18 R-type (RV32I + RV32M)
    assert_single_word("add x1, x2, x3\n", rv32_encode_r(0x33, 1, 0, 2, 3, 0x00));
    assert_single_word("sub x1, x2, x3\n", rv32_encode_r(0x33, 1, 0, 2, 3, 0x20));
    assert_single_word("sll x1, x2, x3\n", rv32_encode_r(0x33, 1, 1, 2, 3, 0x00));
    assert_single_word("slt x1, x2, x3\n", rv32_encode_r(0x33, 1, 2, 2, 3, 0x00));
    assert_single_word("sltu x1, x2, x3\n", rv32_encode_r(0x33, 1, 3, 2, 3, 0x00));
    assert_single_word("xor x1, x2, x3\n", rv32_encode_r(0x33, 1, 4, 2, 3, 0x00));
    assert_single_word("srl x1, x2, x3\n", rv32_encode_r(0x33, 1, 5, 2, 3, 0x00));
    assert_single_word("sra x1, x2, x3\n", rv32_encode_r(0x33, 1, 5, 2, 3, 0x20));
    assert_single_word("or x1, x2, x3\n", rv32_encode_r(0x33, 1, 6, 2, 3, 0x00));
    assert_single_word("and x1, x2, x3\n", rv32_encode_r(0x33, 1, 7, 2, 3, 0x00));
    assert_single_word("mul x1, x2, x3\n", rv32_encode_r(0x33, 1, 0, 2, 3, 0x01));
    assert_single_word("mulh x1, x2, x3\n", rv32_encode_r(0x33, 1, 1, 2, 3, 0x01));
    assert_single_word("mulhsu x1, x2, x3\n", rv32_encode_r(0x33, 1, 2, 2, 3, 0x01));
    assert_single_word("mulhu x1, x2, x3\n", rv32_encode_r(0x33, 1, 3, 2, 3, 0x01));
    assert_single_word("div x1, x2, x3\n", rv32_encode_r(0x33, 1, 4, 2, 3, 0x01));
    assert_single_word("divu x1, x2, x3\n", rv32_encode_r(0x33, 1, 5, 2, 3, 0x01));
    assert_single_word("rem x1, x2, x3\n", rv32_encode_r(0x33, 1, 6, 2, 3, 0x01));
    assert_single_word("remu x1, x2, x3\n", rv32_encode_r(0x33, 1, 7, 2, 3, 0x01));

    // 15 I-type (ALU + shifts + loads + jalr)
    assert_single_word("addi a0, a1, -2048\n", rv32_encode_i(0x13, 10, 0, 11, -2048));
    assert_single_word("slti a0, a1, 2047\n", rv32_encode_i(0x13, 10, 2, 11, 2047));
    assert_single_word("sltiu a0, a1, 1\n", rv32_encode_i(0x13, 10, 3, 11, 1));
    assert_single_word("xori a0, a1, -1\n", rv32_encode_i(0x13, 10, 4, 11, -1));
    assert_single_word("ori a0, a1, 0x20\n", rv32_encode_i(0x13, 10, 6, 11, 0x20));
    assert_single_word("andi a0, a1, 0xFF\n", rv32_encode_i(0x13, 10, 7, 11, 0xFF));
    assert_single_word("slli a0, a1, 16\n", rv32_encode_i(0x13, 10, 1, 11, 16));
    assert_single_word("srli a0, a1, 31\n", rv32_encode_i(0x13, 10, 5, 11, 31));
    assert_single_word("srai a0, a1, 5\n", rv32_encode_i(0x13, 10, 5, 11, (0x20 << 5) | 5));
    assert_single_word("lb t0, -4(sp)\n", rv32_encode_i(0x03, 5, 0, 2, -4));
    assert_single_word("lh t0, 8(sp)\n", rv32_encode_i(0x03, 5, 1, 2, 8));
    assert_single_word("lw t0, (sp)\n", rv32_encode_i(0x03, 5, 2, 2, 0));
    assert_single_word("lbu t0, 1(a0)\n", rv32_encode_i(0x03, 5, 4, 10, 1));
    assert_single_word("lhu t0, 2(a0)\n", rv32_encode_i(0x03, 5, 5, 10, 2));
    assert_single_word("jalr t0\n", rv32_encode_i(0x67, 1, 0, 5, 0));
    assert_single_word("jalr x0, 0(ra)\n", rv32_encode_i(0x67, 0, 0, 1, 0));
    assert_single_word("jalr ra, t0\n", rv32_encode_i(0x67, 1, 0, 5, 0));
    assert_single_word("jalr ra, t0, 12\n", rv32_encode_i(0x67, 1, 0, 5, 12));

    // 3 S-type
    assert_single_word("sb t1, -1(t0)\n", rv32_encode_s(0x23, 0, 5, 6, -1));
    assert_single_word("sh t1, 2(t0)\n", rv32_encode_s(0x23, 1, 5, 6, 2));
    assert_single_word("sw t1, 12(t0)\n", rv32_encode_s(0x23, 2, 5, 6, 12));

    // 6 B-type
    assert_single_word("L: beq t0, t1, L\n", rv32_encode_b(0x63, 0, 5, 6, 0));
    assert_single_word("L: bne t0, t1, L\n", rv32_encode_b(0x63, 1, 5, 6, 0));
    assert_single_word("L: blt t0, t1, L\n", rv32_encode_b(0x63, 4, 5, 6, 0));
    assert_single_word("L: bge t0, t1, L\n", rv32_encode_b(0x63, 5, 5, 6, 0));
    assert_single_word("L: bltu t0, t1, L\n", rv32_encode_b(0x63, 6, 5, 6, 0));
    assert_single_word("L: bgeu t0, t1, L\n", rv32_encode_b(0x63, 7, 5, 6, 0));

    // U/J/System
    assert_single_word("lui t0, 0x12345\n", rv32_encode_u(0x37, 5, 0x12345U));
    assert_single_word("auipc t0, 0x1\n", rv32_encode_u(0x17, 5, 1U));
    assert_single_word("L: jal t0, L\n", rv32_encode_j(0x6F, 5, 0));
    assert_single_word("L: jal L\n", rv32_encode_j(0x6F, 1, 0));  // rd = ra (x1)
    assert_single_word("ecall\n", 0x00000073U);
    assert_single_word("ebreak\n", 0x00100073U);
    assert_single_word("fence\n", 0x0FF0000FU);

    // 8 CSR/Privileged
    assert_single_word("csrrw t0, mstatus, t1\n", rv32_encode_i(0x73, 5, 1, 6, 0x300));
    assert_single_word("csrrs t0, mie, t1\n", rv32_encode_i(0x73, 5, 2, 6, 0x304));
    assert_single_word("csrrc t0, mtvec, t1\n", rv32_encode_i(0x73, 5, 3, 6, 0x305));
    assert_single_word("csrrwi t0, mscratch, 7\n", rv32_encode_i(0x73, 5, 5, 7, 0x340));
    assert_single_word("csrrsi t0, mstatus, 8\n", rv32_encode_i(0x73, 5, 6, 8, 0x300));
    assert_single_word("csrrci t0, mip, 31\n", rv32_encode_i(0x73, 5, 7, 31, 0x344));
    assert_single_word("mret\n", 0x30200073U);
    assert_single_word("wfi\n", 0x10500073U);
}

static void test_pseudoinstructions(void)
{
    // Single-word pseudos
    assert_single_word("nop\n", 0x00000013U);
    assert_single_word("ret\n", 0x00008067U);
    assert_single_word("mv a0, s0\n", rv32_encode_i(0x13, 10, 0, 8, 0));
    assert_single_word("not a0, s0\n", rv32_encode_i(0x13, 10, 4, 8, -1));
    assert_single_word("neg a0, s0\n", rv32_encode_r(0x33, 10, 0, 0, 8, 0x20));
    assert_single_word("L: j L\n", rv32_encode_j(0x6F, 0, 0));
    assert_single_word("jr t0\n", rv32_encode_i(0x67, 0, 0, 5, 0));
    assert_single_word("L: call L\n", rv32_encode_j(0x6F, 1, 0));
    assert_single_word("L: beqz t0, L\n", rv32_encode_b(0x63, 0, 5, 0, 0));
    assert_single_word("L: bnez t0, L\n", rv32_encode_b(0x63, 1, 5, 0, 0));
    assert_single_word("L: blez t0, L\n", rv32_encode_b(0x63, 5, 0, 5, 0));
    assert_single_word("L: bgez t0, L\n", rv32_encode_b(0x63, 5, 5, 0, 0));
    assert_single_word("L: bltz t0, L\n", rv32_encode_b(0x63, 4, 5, 0, 0));
    assert_single_word("L: bgtz t0, L\n", rv32_encode_b(0x63, 4, 0, 5, 0));
    assert_single_word("L: bgt t0, t1, L\n", rv32_encode_b(0x63, 4, 6, 5, 0));
    assert_single_word("L: ble t0, t1, L\n", rv32_encode_b(0x63, 5, 6, 5, 0));
    assert_single_word("L: bgtu t0, t1, L\n", rv32_encode_b(0x63, 6, 6, 5, 0));
    assert_single_word("L: bleu t0, t1, L\n", rv32_encode_b(0x63, 7, 6, 5, 0));
    assert_single_word("seqz a0, t0\n", rv32_encode_i(0x13, 10, 3, 5, 1));
    assert_single_word("snez a0, t0\n", rv32_encode_r(0x33, 10, 3, 0, 5, 0x00));
    assert_single_word("sltz a0, t0\n", rv32_encode_r(0x33, 10, 2, 5, 0, 0x00));
    assert_single_word("sgtz a0, t0\n", rv32_encode_r(0x33, 10, 2, 0, 5, 0x00));
    assert_single_word("csrr t0, mcause\n", rv32_encode_i(0x73, 5, 2, 0, 0x342));
    assert_single_word("csrw mtvec, t0\n", rv32_encode_i(0x73, 0, 1, 5, 0x305));
    assert_single_word("csrs mie, t0\n", rv32_encode_i(0x73, 0, 2, 5, 0x304));
    assert_single_word("csrc mie, t0\n", rv32_encode_i(0x73, 0, 3, 5, 0x304));
    assert_single_word("csrwi mscratch, 5\n", rv32_encode_i(0x73, 0, 5, 5, 0x340));
    assert_single_word("csrsi mstatus, 8\n", rv32_encode_i(0x73, 0, 6, 8, 0x300));
    assert_single_word("csrci mstatus, 8\n", rv32_encode_i(0x73, 0, 7, 8, 0x300));

    // `li` 3 cases: small addi (4B), upper-only lui (4B), full lui+addi (8B)
    assert_single_word("li a0, -2048\n", rv32_encode_i(0x13, 10, 0, 0, -2048));
    assert_single_word("li a0, 2047\n", rv32_encode_i(0x13, 10, 0, 0, 2047));
    assert_single_word("li a0, -1\n", rv32_encode_i(0x13, 10, 0, 0, -1));
    assert_single_word("li a0, 0xFFFFF800\n", rv32_encode_i(0x13, 10, 0, 0, -2048));
    assert_single_word("li sp, 0x04000000\n", rv32_encode_u(0x37, 2, 0x04000U));
    assert_single_word("li t0, 0xFF202000\n", rv32_encode_u(0x37, 5, 0xFF202U));
    assert_single_word("li t0, 0x8000\n", rv32_encode_u(0x37, 5, 0x00008U));
    assert_single_word("li a0, 0x80000000\n", rv32_encode_u(0x37, 10, 0x80000U));
    assert_single_word("li a1, 0x12345000\n", rv32_encode_u(0x37, 11, 0x12345U));

    {
        uint8_t* buf = NULL;
        size_t sz = 0;
        assert(assemble_src("li t0, 0x80000010\n", &buf, &sz, NULL));
        assert(sz == 8);
        assert(read_le32(buf) == rv32_encode_u(0x37, 5, 0x80000U));
        assert(read_le32(buf + 4) == rv32_encode_i(0x13, 5, 0, 5, 0x10));
        free(buf);
    }
    {
        uint8_t* buf = NULL;
        size_t sz = 0;
        assert(assemble_src("li t0, 0x7FFFF800\n", &buf, &sz, NULL));
        assert(sz == 8);
        assert(read_le32(buf) == rv32_encode_u(0x37, 5, 0x80000U));
        assert(read_le32(buf + 4) == rv32_encode_i(0x13, 5, 0, 5, -2048));
        free(buf);
    }

    // `jalr` shorthand and format combinations
    assert_single_word("jalr t0\n", rv32_encode_i(0x67, 1, 0, 5, 0));
    assert_single_word("jalr x0, t0\n", rv32_encode_i(0x67, 0, 0, 5, 0));
    assert_single_word("jalr a0, t1\n", rv32_encode_i(0x67, 10, 0, 6, 0));
    assert_single_word("jalr ra, 12(sp)\n", rv32_encode_i(0x67, 1, 0, 2, 12));
    assert_single_word("jalr a0, a1, -4\n", rv32_encode_i(0x67, 10, 0, 11, -4));
}

static void test_layout_and_la_relaxation(void)
{
    // Verify:
    // 1. la to .text label stays 8B (auipc+addi) even when addr < 2048
    // 2. la to .data label < 2048 relaxes to 4B (addi rd, x0, addr)
    // 3. la to .data label >= 2048 stays 8B (auipc+addi)
    // 4. .data starts immediately after .text without 16B padding
    // 5. .bss is excluded from output binary and _data_start/_bss_start/_bss_end are accurate
    const char* src =
        ".text\n"
        "  la t0, HANDLER\n"  // 0x00: 8B (.text label -> unrelaxed)
        "  la t1, NEAR_D\n"   // 0x08: 4B (.data < 2048 -> relaxed)
        "  la t2, FAR_D\n"    // 0x0C: 8B (.data >= 2048 -> unrelaxed)
        "HANDLER:\n"          // 0x14
        "  mret\n"            // 0x14: 4B
        ".data\n"             // 0x18 (no extra padding!)
        "NEAR_D:\n"           // 0x18
        "  .word 0xAABBCCDD\n"
        "  .space 2048\n"
        "FAR_D:\n"  // 0x18 + 4 + 2048 = 0x81C (2076 >= 2048)
        "  .word 0x11223344\n"
        ".bss\n"  // 0x820
        "BSS_BUF:\n"
        "  .space 64\n";

    uint8_t* buf = NULL;
    size_t sz = 0;
    AsmProgram prog;
    assert(assemble_src(src, &buf, &sz, &prog));

    assert(prog.text_start == 0x00000000U);
    assert(prog.text_size == 0x18U);
    assert(prog.data_start == 0x18U);
    assert(prog.data_size == 4U + 2048U + 4U);
    assert(prog.bss_start == prog.data_start + prog.data_size);
    assert(prog.bss_size == 64U);
    assert(sz == (size_t)(prog.text_size + prog.data_size));  // .bss excluded!

    assert(rv32_symtab_find(&prog.symtab, "_data_start")->value == 0x18U);
    assert(rv32_symtab_find(&prog.symtab, "_bss_start")->value == 0x820U);
    assert(rv32_symtab_find(&prog.symtab, "_bss_end")->value == 0x860U);
    assert(rv32_symtab_find(&prog.symtab, "_stack_top")->value == 0x00040000U);

    // 0x00: la t0, HANDLER (0x14 - 0x00 = 0x14) -> auipc t0, 0; addi t0, t0, 0x14
    assert(read_le32(buf + 0x00) == rv32_encode_u(0x17, 5, 0));
    assert(read_le32(buf + 0x04) == rv32_encode_i(0x13, 5, 0, 5, 0x14));
    // 0x08: la t1, NEAR_D (0x18) -> relaxed addi t1, x0, 0x18
    assert(read_le32(buf + 0x08) == rv32_encode_i(0x13, 6, 0, 0, 0x18));
    // 0x0C: la t2, FAR_D (0x81C - 0x0C = 0x810 -> hi=1, lo=-0x7F0)
    assert(read_le32(buf + 0x0C) == rv32_encode_u(0x17, 7, 1));
    assert(read_le32(buf + 0x10) == rv32_encode_i(0x13, 7, 0, 7, (int32_t)(0x810 - 0x1000)));
    // 0x14: mret
    assert(read_le32(buf + 0x14) == 0x30200073U);
    // 0x18: NEAR_D
    assert(read_le32(buf + 0x18) == 0xAABBCCDDU);
    // 0x81C: FAR_D
    assert(read_le32(buf + 0x81C) == 0x11223344U);

    free(buf);
    rv32_program_free(&prog);
}

static void test_backend_errors(void)
{
    // Undefined label / symbol
    assert_assemble_fails("j MISSING_LABEL\n");
    assert_assemble_fails("la t0, MISSING_DATA\n");
    assert_assemble_fails("li t0, MISSING_CONST\n");
    // Immediate out of range
    assert_assemble_fails("addi t0, t1, 2048\n");
    assert_assemble_fails("addi t0, t1, -2049\n");
    assert_assemble_fails("lw t0, 2048(sp)\n");
    assert_assemble_fails("sw t0, -2049(sp)\n");
    assert_assemble_fails("slli t0, t1, 32\n");
    assert_assemble_fails("srli t0, t1, -1\n");
    assert_assemble_fails("csrrsi t0, mstatus, 32\n");
    assert_assemble_fails("csrsi mstatus, -1\n");
    assert_assemble_fails("lui t0, 0x100000\n");
    assert_assemble_fails("li t0, 0x100000000\n");
    assert_assemble_fails(".data\n.byte 256\n");
    assert_assemble_fails(".data\n.byte -129\n");
    assert_assemble_fails(".data\n.half 65536\n");
    assert_assemble_fails(".data\n.half -32769\n");
    assert_assemble_fails(".data\n.word 0x100000000\n");
    // Branch out of range (> 4094) and odd branch offset
    assert_assemble_fails("beq x1, x2, FAR\n.space 4096\nFAR: nop\n");
    assert_assemble_fails("beq x1, x2, ODD\n.byte 0\nODD: .byte 0\n");
    // Jump out of range (> 1048574) and odd jump offset
    assert_assemble_fails("jal x1, FAR\n.space 1048576\nFAR: nop\n");
    assert_assemble_fails("j ODD\n.byte 0\nODD: .byte 0\n");
    // Invalid register / operand count / unsupported instructions
    assert_assemble_fails("add x32, x1, x2\n");
    assert_assemble_fails("add x1, x2\n");
    assert_assemble_fails("nop x1\n");
    assert_assemble_fails("fadd.s f0, f1, f2\n");
    assert_assemble_fails("lr.w t0, 0(t1)\n");
    assert_assemble_fails("c.addi a0, 1\n");
    assert_assemble_fails("unknown_op x1, x2\n");
    // Non-zero .space fill in .bss
    assert_assemble_fails(".bss\n.space 16, 1\n");
}

int main(void)
{
    test_format_encoders();
    test_all_56_cpu_instructions();
    test_pseudoinstructions();
    test_layout_and_la_relaxation();
    test_backend_errors();
    printf("test_backend: ALL PASSED\n");
    return 0;
}
