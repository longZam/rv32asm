#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "rv32asm_backend.h"
#include "rv32asm_frontend.h"

// Bit-level RV32 instruction format encoders

uint32_t rv32_encode_r(uint32_t opcode, uint32_t rd, uint32_t funct3, uint32_t rs1, uint32_t rs2, uint32_t funct7)
{
    return ((funct7 & 0x7FU) << 25) |
           ((rs2 & 0x1FU) << 20) |
           ((rs1 & 0x1FU) << 15) |
           ((funct3 & 0x7U) << 12) |
           ((rd & 0x1FU) << 7) |
           (opcode & 0x7FU);
}

uint32_t rv32_encode_i(uint32_t opcode, uint32_t rd, uint32_t funct3, uint32_t rs1, int32_t imm12)
{
    return ((((uint32_t)imm12) & 0xFFFU) << 20) |
           ((rs1 & 0x1FU) << 15) |
           ((funct3 & 0x7U) << 12) |
           ((rd & 0x1FU) << 7) |
           (opcode & 0x7FU);
}

uint32_t rv32_encode_s(uint32_t opcode, uint32_t funct3, uint32_t rs1, uint32_t rs2, int32_t imm12)
{
    uint32_t imm = ((uint32_t)imm12) & 0xFFFU;
    return (((imm >> 5) & 0x7FU) << 25) |
           ((rs2 & 0x1FU) << 20) |
           ((rs1 & 0x1FU) << 15) |
           ((funct3 & 0x7U) << 12) |
           ((imm & 0x1FU) << 7) |
           (opcode & 0x7FU);
}

uint32_t rv32_encode_b(uint32_t opcode, uint32_t funct3, uint32_t rs1, uint32_t rs2, int32_t imm13)
{
    uint32_t imm = (uint32_t)imm13;
    return (((imm >> 12) & 0x1U) << 31) |
           (((imm >> 5) & 0x3FU) << 25) |
           ((rs2 & 0x1FU) << 20) |
           ((rs1 & 0x1FU) << 15) |
           ((funct3 & 0x7U) << 12) |
           (((imm >> 1) & 0xFU) << 8) |
           (((imm >> 11) & 0x1U) << 7) |
           (opcode & 0x7FU);
}

uint32_t rv32_encode_u(uint32_t opcode, uint32_t rd, uint32_t imm20)
{
    return ((imm20 & 0xFFFFFU) << 12) |
           ((rd & 0x1FU) << 7) |
           (opcode & 0x7FU);
}

uint32_t rv32_encode_j(uint32_t opcode, uint32_t rd, int32_t imm21)
{
    uint32_t imm = (uint32_t)imm21;
    return (((imm >> 20) & 0x1U) << 31) |
           (((imm >> 1) & 0x3FFU) << 21) |
           (((imm >> 11) & 0x1U) << 20) |
           (((imm >> 12) & 0xFFU) << 12) |
           ((rd & 0x1FU) << 7) |
           (opcode & 0x7FU);
}

// Descriptor tables for RV32I + M + Zicsr instructions

typedef struct
{
    const char* name;
    uint32_t funct3;
    uint32_t funct7;
} RTypeSpec;

static const RTypeSpec kRTypeTable[] = {
    {"add", 0x0, 0x00},
    {"sub", 0x0, 0x20},
    {"sll", 0x1, 0x00},
    {"slt", 0x2, 0x00},
    {"sltu", 0x3, 0x00},
    {"xor", 0x4, 0x00},
    {"srl", 0x5, 0x00},
    {"sra", 0x5, 0x20},
    {"or", 0x6, 0x00},
    {"and", 0x7, 0x00},
    {"mul", 0x0, 0x01},
    {"mulh", 0x1, 0x01},
    {"mulhsu", 0x2, 0x01},
    {"mulhu", 0x3, 0x01},
    {"div", 0x4, 0x01},
    {"divu", 0x5, 0x01},
    {"rem", 0x6, 0x01},
    {"remu", 0x7, 0x01},
};

typedef struct
{
    const char* name;
    uint32_t funct3;
    bool is_shift;
    uint32_t shift_funct7;
} IAluSpec;

static const IAluSpec kIAluTable[] = {
    {"addi", 0x0, false, 0x00},
    {"slti", 0x2, false, 0x00},
    {"sltiu", 0x3, false, 0x00},
    {"xori", 0x4, false, 0x00},
    {"ori", 0x6, false, 0x00},
    {"andi", 0x7, false, 0x00},
    {"slli", 0x1, true, 0x00},
    {"srli", 0x5, true, 0x00},
    {"srai", 0x5, true, 0x20},
};

typedef struct
{
    const char* name;
    uint32_t funct3;
} MemSpec;

static const MemSpec kLoadTable[] = {
    {"lb", 0x0},
    {"lh", 0x1},
    {"lw", 0x2},
    {"lbu", 0x4},
    {"lhu", 0x5},
};

static const MemSpec kStoreTable[] = {
    {"sb", 0x0},
    {"sh", 0x1},
    {"sw", 0x2},
};

typedef struct
{
    const char* name;
    uint32_t funct3;
    bool swap_regs;
} Branch3Spec;

static const Branch3Spec kBranch3Table[] = {
    {"beq", 0x0, false},
    {"bne", 0x1, false},
    {"blt", 0x4, false},
    {"bge", 0x5, false},
    {"bltu", 0x6, false},
    {"bgeu", 0x7, false},
    {"bgt", 0x4, true},
    {"ble", 0x5, true},
    {"bgtu", 0x6, true},
    {"bleu", 0x7, true},
};

typedef struct
{
    const char* name;
    uint32_t funct3;
    bool zero_is_rs1;
} Branch2Spec;

static const Branch2Spec kBranch2Table[] = {
    {"beqz", 0x0, false},
    {"bnez", 0x1, false},
    {"blez", 0x5, true},
    {"bgez", 0x5, false},
    {"bltz", 0x4, false},
    {"bgtz", 0x4, true},
};

typedef struct
{
    const char* name;
    uint32_t word;
} FixedInsnSpec;

static const FixedInsnSpec kFixedTable[] = {
    {"ecall", 0x00000073U},
    {"ebreak", 0x00100073U},
    {"fence", 0x0FF0000FU},
    {"mret", 0x30200073U},
    {"wfi", 0x10500073U},
    {"nop", 0x00000013U},
    {"ret", 0x00008067U},
};

typedef struct
{
    const char* name;
    uint32_t funct3;
    bool is_imm;
} Csr3Spec;

static const Csr3Spec kCsr3Table[] = {
    {"csrrw", 0x1, false},
    {"csrrs", 0x2, false},
    {"csrrc", 0x3, false},
    {"csrrwi", 0x5, true},
    {"csrrsi", 0x6, true},
    {"csrrci", 0x7, true},
};

typedef struct
{
    const char* name;
    uint32_t funct3;
    bool is_imm;
} Csr2WriteSpec;

static const Csr2WriteSpec kCsr2WriteTable[] = {
    {"csrw", 0x1, false},
    {"csrs", 0x2, false},
    {"csrc", 0x3, false},
    {"csrwi", 0x5, true},
    {"csrsi", 0x6, true},
    {"csrci", 0x7, true},
};

// Validation helpers

static bool expect_op_count(const IrItem* item, size_t expected, AsmProgram* prog)
{
    if (item->op_count != expected)
    {
        rv32_program_set_error(prog, item->line, "'%s' expects %zu operand(s), got %zu", item->text, expected, item->op_count);
        return false;
    }
    return true;
}

static bool expect_reg(const IrItem* item, size_t idx, uint32_t* out_reg, AsmProgram* prog)
{
    const Operand* op = &item->ops[idx];
    if (op->kind != OP_REG || op->reg < 0 || op->reg > 31)
    {
        const char* got = (op->expr_text != NULL) ? op->expr_text : "<non-register>";
        rv32_program_set_error(prog, item->line, "'%s' operand %zu expects a valid register, got '%s'", item->text, idx + 1, got);
        return false;
    }
    *out_reg = (uint32_t)op->reg;
    return true;
}

static bool eval_op_expr(const IrItem* item, size_t idx, const AsmProgram* prog_const, AsmProgram* prog_err, int64_t* out_val)
{
    const Operand* op = &item->ops[idx];
    if (op->kind != OP_EXPR || op->expr_text == NULL)
    {
        rv32_program_set_error(prog_err, item->line, "'%s' operand %zu expects an expression or symbol", item->text, idx + 1);
        return false;
    }
    char err_buf[256] = {0};
    if (!rv32_eval_expr(op->expr_text, &prog_const->symtab, item->line, out_val, err_buf, sizeof(err_buf)))
    {
        rv32_program_set_error(prog_err, item->line, "'%s' operand %zu (%s): %s", item->text, idx + 1, op->expr_text, err_buf);
        return false;
    }
    return true;
}

static bool eval_mem_offset(const IrItem* item, size_t idx, AsmProgram* prog, uint32_t* out_base, int32_t* out_imm12)
{
    const Operand* op = &item->ops[idx];
    if (op->kind != OP_MEM || op->reg < 0 || op->reg > 31 || op->expr_text == NULL)
    {
        rv32_program_set_error(prog, item->line, "'%s' operand %zu expects memory operand imm(rs1)", item->text, idx + 1);
        return false;
    }
    int64_t val = 0;
    char err_buf[256] = {0};
    if (!rv32_eval_expr(op->expr_text, &prog->symtab, item->line, &val, err_buf, sizeof(err_buf)))
    {
        rv32_program_set_error(prog, item->line, "'%s' memory offset (%s): %s", item->text, op->expr_text, err_buf);
        return false;
    }
    if (val < -2048 || val > 2047)
    {
        rv32_program_set_error(prog, item->line, "'%s' memory offset %lld out of 12-bit signed range [-2048, 2047]", item->text, (long long)val);
        return false;
    }
    *out_base = (uint32_t)op->reg;
    *out_imm12 = (int32_t)val;
    return true;
}

static bool parse_csr_op(const IrItem* item, size_t idx, AsmProgram* prog, uint32_t* out_csr)
{
    const Operand* op = &item->ops[idx];
    if (op->kind != OP_EXPR || op->expr_text == NULL)
    {
        rv32_program_set_error(prog, item->line, "'%s' operand %zu expects a CSR name or address (0..0xFFF)", item->text, idx + 1);
        return false;
    }
    int csr = rv32_parse_csr(op->expr_text, &prog->symtab);
    if (csr < 0)
    {
        rv32_program_set_error(prog, item->line, "'%s' invalid CSR '%s'", item->text, op->expr_text);
        return false;
    }
    *out_csr = (uint32_t)csr;
    return true;
}

static bool compute_branch_offset(const IrItem* item, size_t idx, AsmProgram* prog, int32_t* out_off)
{
    int64_t target = 0;
    if (!eval_op_expr(item, idx, prog, prog, &target))
    {
        return false;
    }
    int64_t delta = target - (int64_t)(uint64_t)item->addr;
    if ((delta & 1LL) != 0)
    {
        rv32_program_set_error(prog, item->line, "'%s' branch offset %lld is not 2-byte aligned", item->text, (long long)delta);
        return false;
    }
    if (delta < -4096 || delta > 4094)
    {
        rv32_program_set_error(prog, item->line, "'%s' branch offset %lld out of range [-4096, 4094]", item->text, (long long)delta);
        return false;
    }
    *out_off = (int32_t)delta;
    return true;
}

static bool compute_jump_offset(const IrItem* item, size_t idx, AsmProgram* prog, int32_t* out_off)
{
    int64_t target = 0;
    if (!eval_op_expr(item, idx, prog, prog, &target))
    {
        return false;
    }
    int64_t delta = target - (int64_t)(uint64_t)item->addr;
    if ((delta & 1LL) != 0)
    {
        rv32_program_set_error(prog, item->line, "'%s' jump offset %lld is not 2-byte aligned", item->text, (long long)delta);
        return false;
    }
    if (delta < -1048576 || delta > 1048574)
    {
        rv32_program_set_error(prog, item->line, "'%s' jump offset %lld out of range [-1048576, 1048574]", item->text, (long long)delta);
        return false;
    }
    *out_off = (int32_t)delta;
    return true;
}

static bool is_known_single_word_insn(const char* m)
{
    for (size_t i = 0; i < sizeof(kFixedTable) / sizeof(kFixedTable[0]); ++i)
    {
        if (strcmp(m, kFixedTable[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kRTypeTable) / sizeof(kRTypeTable[0]); ++i)
    {
        if (strcmp(m, kRTypeTable[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kIAluTable) / sizeof(kIAluTable[0]); ++i)
    {
        if (strcmp(m, kIAluTable[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kLoadTable) / sizeof(kLoadTable[0]); ++i)
    {
        if (strcmp(m, kLoadTable[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kStoreTable) / sizeof(kStoreTable[0]); ++i)
    {
        if (strcmp(m, kStoreTable[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kBranch3Table) / sizeof(kBranch3Table[0]); ++i)
    {
        if (strcmp(m, kBranch3Table[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kBranch2Table) / sizeof(kBranch2Table[0]); ++i)
    {
        if (strcmp(m, kBranch2Table[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kCsr3Table) / sizeof(kCsr3Table[0]); ++i)
    {
        if (strcmp(m, kCsr3Table[i].name) == 0)
        {
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kCsr2WriteTable) / sizeof(kCsr2WriteTable[0]); ++i)
    {
        if (strcmp(m, kCsr2WriteTable[i].name) == 0)
        {
            return true;
        }
    }
    return strcmp(m, "lui") == 0 || strcmp(m, "auipc") == 0 || strcmp(m, "jal") == 0 || strcmp(m, "jalr") == 0 || strcmp(m, "j") == 0 || strcmp(m, "jr") == 0 || strcmp(m, "call") == 0 || strcmp(m, "mv") == 0 || strcmp(m, "not") == 0 || strcmp(m, "neg") == 0 || strcmp(m, "seqz") == 0 || strcmp(m, "snez") == 0 || strcmp(m, "sltz") == 0 || strcmp(m, "sgtz") == 0 || strcmp(m, "csrr") == 0;
}

uint32_t rv32_insn_size(const IrItem* item, AsmProgram* prog)
{
    if (item == NULL || item->kind != IR_INSN || item->text == NULL || prog == NULL)
    {
        if (prog != NULL)
        {
            rv32_program_set_error(prog, (item != NULL) ? item->line : 0, "invalid instruction IR item");
        }
        return 0;
    }

    const char* m = item->text;
    if (strcmp(m, "li") == 0)
    {
        uint32_t rd = 0;
        int64_t val = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !eval_op_expr(item, 1, prog, prog, &val))
        {
            return 0;
        }
        if (val < (int64_t)INT32_MIN || val > (int64_t)UINT32_MAX)
        {
            rv32_program_set_error(prog, item->line, "'li' immediate %lld out of 32-bit range", (long long)val);
            return 0;
        }
        int32_t imm32 = (int32_t)(uint32_t)val;
        if (imm32 >= -2048 && imm32 <= 2047)
        {
            return 4;
        }
        uint32_t u = (uint32_t)imm32;
        uint32_t hi = (u + 0x800U) >> 12;
        int32_t lo = (int32_t)(u - (hi << 12));
        return (lo == 0) ? 4U : 8U;
    }

    if (strcmp(m, "la") == 0)
    {
        uint32_t rd = 0;
        int64_t target = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !eval_op_expr(item, 1, prog, prog, &target))
        {
            return 0;
        }
        return item->la_relaxed ? 4U : 8U;
    }

    if (!is_known_single_word_insn(m))
    {
        rv32_program_set_error(prog, item->line, "unsupported instruction '%s'", m);
        return 0;
    }
    return 4;
}

bool rv32_encode_insn(const IrItem* item, AsmProgram* prog, uint32_t out_words[2], size_t* out_count)
{
    if (item == NULL || item->kind != IR_INSN || item->text == NULL || prog == NULL || out_words == NULL || out_count == NULL)
    {
        if (prog != NULL)
        {
            rv32_program_set_error(prog, (item != NULL) ? item->line : 0, "invalid arguments to rv32_encode_insn");
        }
        return false;
    }

    const char* m = item->text;
    *out_count = 0;

    // Fixed 0-operand instructions
    for (size_t i = 0; i < sizeof(kFixedTable) / sizeof(kFixedTable[0]); ++i)
    {
        if (strcmp(m, kFixedTable[i].name) == 0)
        {
            if (!expect_op_count(item, 0, prog))
            {
                return false;
            }
            out_words[0] = kFixedTable[i].word;
            *out_count = 1;
            return true;
        }
    }

    // R-type instructions (RV32I + RV32M)
    for (size_t i = 0; i < sizeof(kRTypeTable) / sizeof(kRTypeTable[0]); ++i)
    {
        if (strcmp(m, kRTypeTable[i].name) == 0)
        {
            uint32_t rd = 0;
            uint32_t rs1 = 0;
            uint32_t rs2 = 0;
            if (!expect_op_count(item, 3, prog) || !expect_reg(item, 0, &rd, prog) || !expect_reg(item, 1, &rs1, prog) || !expect_reg(item, 2, &rs2, prog))
            {
                return false;
            }
            out_words[0] = rv32_encode_r(0x33U, rd, kRTypeTable[i].funct3, rs1, rs2, kRTypeTable[i].funct7);
            *out_count = 1;
            return true;
        }
    }

    // I-type ALU & shift instructions
    for (size_t i = 0; i < sizeof(kIAluTable) / sizeof(kIAluTable[0]); ++i)
    {
        if (strcmp(m, kIAluTable[i].name) == 0)
        {
            uint32_t rd = 0;
            uint32_t rs1 = 0;
            int64_t imm = 0;
            if (!expect_op_count(item, 3, prog) || !expect_reg(item, 0, &rd, prog) || !expect_reg(item, 1, &rs1, prog) || !eval_op_expr(item, 2, prog, prog, &imm))
            {
                return false;
            }
            if (kIAluTable[i].is_shift)
            {
                if (imm < 0 || imm > 31)
                {
                    rv32_program_set_error(prog, item->line, "'%s' shift amount %lld out of range [0, 31]", m, (long long)imm);
                    return false;
                }
                int32_t encoded_imm = (int32_t)((kIAluTable[i].shift_funct7 << 5) | ((uint32_t)imm & 0x1FU));
                out_words[0] = rv32_encode_i(0x13U, rd, kIAluTable[i].funct3, rs1, encoded_imm);
            }
            else
            {
                if (imm < -2048 || imm > 2047)
                {
                    rv32_program_set_error(prog, item->line, "'%s' immediate %lld out of 12-bit signed range [-2048, 2047]", m, (long long)imm);
                    return false;
                }
                out_words[0] = rv32_encode_i(0x13U, rd, kIAluTable[i].funct3, rs1, (int32_t)imm);
            }
            *out_count = 1;
            return true;
        }
    }

    // I-type Load instructions
    for (size_t i = 0; i < sizeof(kLoadTable) / sizeof(kLoadTable[0]); ++i)
    {
        if (strcmp(m, kLoadTable[i].name) == 0)
        {
            uint32_t rd = 0;
            uint32_t rs1 = 0;
            int32_t imm12 = 0;
            if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !eval_mem_offset(item, 1, prog, &rs1, &imm12))
            {
                return false;
            }
            out_words[0] = rv32_encode_i(0x03U, rd, kLoadTable[i].funct3, rs1, imm12);
            *out_count = 1;
            return true;
        }
    }

    // S-type Store instructions
    for (size_t i = 0; i < sizeof(kStoreTable) / sizeof(kStoreTable[0]); ++i)
    {
        if (strcmp(m, kStoreTable[i].name) == 0)
        {
            uint32_t rs2 = 0;
            uint32_t rs1 = 0;
            int32_t imm12 = 0;
            if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rs2, prog) || !eval_mem_offset(item, 1, prog, &rs1, &imm12))
            {
                return false;
            }
            out_words[0] = rv32_encode_s(0x23U, kStoreTable[i].funct3, rs1, rs2, imm12);
            *out_count = 1;
            return true;
        }
    }

    // B-type 3-operand branches & pseudos (bgt, ble, bgtu, bleu)
    for (size_t i = 0; i < sizeof(kBranch3Table) / sizeof(kBranch3Table[0]); ++i)
    {
        if (strcmp(m, kBranch3Table[i].name) == 0)
        {
            uint32_t r0 = 0;
            uint32_t r1 = 0;
            int32_t off = 0;
            if (!expect_op_count(item, 3, prog) || !expect_reg(item, 0, &r0, prog) || !expect_reg(item, 1, &r1, prog) || !compute_branch_offset(item, 2, prog, &off))
            {
                return false;
            }
            uint32_t rs1 = kBranch3Table[i].swap_regs ? r1 : r0;
            uint32_t rs2 = kBranch3Table[i].swap_regs ? r0 : r1;
            out_words[0] = rv32_encode_b(0x63U, kBranch3Table[i].funct3, rs1, rs2, off);
            *out_count = 1;
            return true;
        }
    }

    // B-type 2-operand zero-comparison pseudos (beqz, bnez, blez, bgez, bltz, bgtz)
    for (size_t i = 0; i < sizeof(kBranch2Table) / sizeof(kBranch2Table[0]); ++i)
    {
        if (strcmp(m, kBranch2Table[i].name) == 0)
        {
            uint32_t rs = 0;
            int32_t off = 0;
            if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rs, prog) || !compute_branch_offset(item, 1, prog, &off))
            {
                return false;
            }
            uint32_t rs1 = kBranch2Table[i].zero_is_rs1 ? 0U : rs;
            uint32_t rs2 = kBranch2Table[i].zero_is_rs1 ? rs : 0U;
            out_words[0] = rv32_encode_b(0x63U, kBranch2Table[i].funct3, rs1, rs2, off);
            *out_count = 1;
            return true;
        }
    }

    // U-type instructions (lui, auipc)
    if (strcmp(m, "lui") == 0 || strcmp(m, "auipc") == 0)
    {
        uint32_t rd = 0;
        int64_t imm = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !eval_op_expr(item, 1, prog, prog, &imm))
        {
            return false;
        }
        if (imm < -0x80000LL || imm > 0xFFFFFLL)
        {
            rv32_program_set_error(prog, item->line, "'%s' upper immediate %lld out of 20-bit range", m, (long long)imm);
            return false;
        }
        uint32_t opcode = (strcmp(m, "lui") == 0) ? 0x37U : 0x17U;
        out_words[0] = rv32_encode_u(opcode, rd, (uint32_t)imm & 0xFFFFFU);
        *out_count = 1;
        return true;
    }

    // J-type: jal (1-op or 2-op), j, call
    if (strcmp(m, "jal") == 0)
    {
        uint32_t rd = 1;  // default ra (x1) for 1-op `jal label`
        size_t target_idx = 0;
        if (item->op_count == 1)
        {
            target_idx = 0;
        }
        else if (item->op_count == 2)
        {
            if (!expect_reg(item, 0, &rd, prog))
            {
                return false;
            }
            target_idx = 1;
        }
        else
        {
            rv32_program_set_error(prog, item->line, "'jal' expects 1 or 2 operands, got %zu", item->op_count);
            return false;
        }
        int32_t off = 0;
        if (!compute_jump_offset(item, target_idx, prog, &off))
        {
            return false;
        }
        out_words[0] = rv32_encode_j(0x6FU, rd, off);
        *out_count = 1;
        return true;
    }

    if (strcmp(m, "j") == 0 || strcmp(m, "call") == 0)
    {
        int32_t off = 0;
        if (!expect_op_count(item, 1, prog) || !compute_jump_offset(item, 0, prog, &off))
        {
            return false;
        }
        uint32_t rd = (strcmp(m, "call") == 0) ? 1U : 0U;
        out_words[0] = rv32_encode_j(0x6FU, rd, off);
        *out_count = 1;
        return true;
    }

    // Indirect jumps: jr, jalr
    if (strcmp(m, "jr") == 0)
    {
        uint32_t rs1 = 0;
        if (!expect_op_count(item, 1, prog) || !expect_reg(item, 0, &rs1, prog))
        {
            return false;
        }
        out_words[0] = rv32_encode_i(0x67U, 0U, 0x0U, rs1, 0);
        *out_count = 1;
        return true;
    }

    if (strcmp(m, "jalr") == 0)
    {
        uint32_t rd = 1;
        uint32_t rs1 = 0;
        int32_t imm12 = 0;
        if (item->op_count == 1)
        {
            if (!expect_reg(item, 0, &rs1, prog))
            {
                return false;
            }
            rd = 1;
            imm12 = 0;
        }
        else if (item->op_count == 2)
        {
            if (!expect_reg(item, 0, &rd, prog))
            {
                return false;
            }
            if (item->ops[1].kind == OP_MEM)
            {
                if (!eval_mem_offset(item, 1, prog, &rs1, &imm12))
                {
                    return false;
                }
            }
            else if (item->ops[1].kind == OP_REG)
            {
                if (!expect_reg(item, 1, &rs1, prog))
                {
                    return false;
                }
                imm12 = 0;
            }
            else
            {
                rv32_program_set_error(prog, item->line, "'jalr' 2nd operand must be rs1 or imm(rs1)");
                return false;
            }
        }
        else if (item->op_count == 3)
        {
            int64_t val = 0;
            if (!expect_reg(item, 0, &rd, prog) || !expect_reg(item, 1, &rs1, prog) || !eval_op_expr(item, 2, prog, prog, &val))
            {
                return false;
            }
            if (val < -2048 || val > 2047)
            {
                rv32_program_set_error(prog, item->line, "'jalr' immediate %lld out of 12-bit signed range [-2048, 2047]", (long long)val);
                return false;
            }
            imm12 = (int32_t)val;
        }
        else
        {
            rv32_program_set_error(prog, item->line, "'jalr' expects 1, 2, or 3 operands, got %zu", item->op_count);
            return false;
        }
        out_words[0] = rv32_encode_i(0x67U, rd, 0x0U, rs1, imm12);
        *out_count = 1;
        return true;
    }

    // 2-register pseudos: mv, not, neg, seqz, snez, sltz, sgtz
    if (strcmp(m, "mv") == 0 || strcmp(m, "not") == 0 || strcmp(m, "neg") == 0 || strcmp(m, "seqz") == 0 || strcmp(m, "snez") == 0 || strcmp(m, "sltz") == 0 || strcmp(m, "sgtz") == 0)
    {
        uint32_t rd = 0;
        uint32_t rs = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !expect_reg(item, 1, &rs, prog))
        {
            return false;
        }
        if (strcmp(m, "mv") == 0)
        {
            out_words[0] = rv32_encode_i(0x13U, rd, 0x0U, rs, 0);
        }
        else if (strcmp(m, "not") == 0)
        {
            out_words[0] = rv32_encode_i(0x13U, rd, 0x4U, rs, -1);
        }
        else if (strcmp(m, "neg") == 0)
        {
            out_words[0] = rv32_encode_r(0x33U, rd, 0x0U, 0U, rs, 0x20U);
        }
        else if (strcmp(m, "seqz") == 0)
        {
            out_words[0] = rv32_encode_i(0x13U, rd, 0x3U, rs, 1);
        }
        else if (strcmp(m, "snez") == 0)
        {
            out_words[0] = rv32_encode_r(0x33U, rd, 0x3U, 0U, rs, 0x00U);
        }
        else if (strcmp(m, "sltz") == 0)
        {
            out_words[0] = rv32_encode_r(0x33U, rd, 0x2U, rs, 0U, 0x00U);
        }
        else
        {
            out_words[0] = rv32_encode_r(0x33U, rd, 0x2U, 0U, rs, 0x00U);
        }
        *out_count = 1;
        return true;
    }

    // CSR 3-operand instructions
    for (size_t i = 0; i < sizeof(kCsr3Table) / sizeof(kCsr3Table[0]); ++i)
    {
        if (strcmp(m, kCsr3Table[i].name) == 0)
        {
            uint32_t rd = 0;
            uint32_t csr = 0;
            if (!expect_op_count(item, 3, prog) || !expect_reg(item, 0, &rd, prog) || !parse_csr_op(item, 1, prog, &csr))
            {
                return false;
            }
            if (kCsr3Table[i].is_imm)
            {
                int64_t uimm = 0;
                if (!eval_op_expr(item, 2, prog, prog, &uimm))
                {
                    return false;
                }
                if (uimm < 0 || uimm > 31)
                {
                    rv32_program_set_error(prog, item->line, "'%s' uimm5 %lld out of range [0, 31]", m, (long long)uimm);
                    return false;
                }
                out_words[0] = rv32_encode_i(0x73U, rd, kCsr3Table[i].funct3, (uint32_t)uimm, (int32_t)csr);
            }
            else
            {
                uint32_t rs1 = 0;
                if (!expect_reg(item, 2, &rs1, prog))
                {
                    return false;
                }
                out_words[0] = rv32_encode_i(0x73U, rd, kCsr3Table[i].funct3, rs1, (int32_t)csr);
            }
            *out_count = 1;
            return true;
        }
    }

    // CSR pseudos: csrr rd, csr
    if (strcmp(m, "csrr") == 0)
    {
        uint32_t rd = 0;
        uint32_t csr = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !parse_csr_op(item, 1, prog, &csr))
        {
            return false;
        }
        out_words[0] = rv32_encode_i(0x73U, rd, 0x2U, 0U, (int32_t)csr);
        *out_count = 1;
        return true;
    }

    // CSR pseudos: csrw/csrs/csrc/csrwi/csrsi/csrci
    for (size_t i = 0; i < sizeof(kCsr2WriteTable) / sizeof(kCsr2WriteTable[0]); ++i)
    {
        if (strcmp(m, kCsr2WriteTable[i].name) == 0)
        {
            uint32_t csr = 0;
            if (!expect_op_count(item, 2, prog) || !parse_csr_op(item, 0, prog, &csr))
            {
                return false;
            }
            if (kCsr2WriteTable[i].is_imm)
            {
                int64_t uimm = 0;
                if (!eval_op_expr(item, 1, prog, prog, &uimm))
                {
                    return false;
                }
                if (uimm < 0 || uimm > 31)
                {
                    rv32_program_set_error(prog, item->line, "'%s' uimm5 %lld out of range [0, 31]", m, (long long)uimm);
                    return false;
                }
                out_words[0] = rv32_encode_i(0x73U, 0U, kCsr2WriteTable[i].funct3, (uint32_t)uimm, (int32_t)csr);
            }
            else
            {
                uint32_t rs1 = 0;
                if (!expect_reg(item, 1, &rs1, prog))
                {
                    return false;
                }
                out_words[0] = rv32_encode_i(0x73U, 0U, kCsr2WriteTable[i].funct3, rs1, (int32_t)csr);
            }
            *out_count = 1;
            return true;
        }
    }

    // Pseudo: li rd, imm (CPUlator exact rules)
    if (strcmp(m, "li") == 0)
    {
        uint32_t rd = 0;
        int64_t val = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !eval_op_expr(item, 1, prog, prog, &val))
        {
            return false;
        }
        if (val < (int64_t)INT32_MIN || val > (int64_t)UINT32_MAX)
        {
            rv32_program_set_error(prog, item->line, "'li' immediate %lld out of 32-bit range", (long long)val);
            return false;
        }
        int32_t imm32 = (int32_t)(uint32_t)val;
        if (imm32 >= -2048 && imm32 <= 2047)
        {
            out_words[0] = rv32_encode_i(0x13U, rd, 0x0U, 0U, imm32);
            *out_count = 1;
            return true;
        }
        uint32_t u = (uint32_t)imm32;
        uint32_t hi = (u + 0x800U) >> 12;
        int32_t lo = (int32_t)(u - (hi << 12));
        out_words[0] = rv32_encode_u(0x37U, rd, hi);
        if (lo == 0)
        {
            *out_count = 1;
        }
        else
        {
            out_words[1] = rv32_encode_i(0x13U, rd, 0x0U, rd, lo);
            *out_count = 2;
        }
        return true;
    }

    // Pseudo: la rd, symbol (relaxed 1-word addi or unrelaxed 2-word auipc + addi)
    if (strcmp(m, "la") == 0)
    {
        uint32_t rd = 0;
        int64_t target = 0;
        if (!expect_op_count(item, 2, prog) || !expect_reg(item, 0, &rd, prog) || !eval_op_expr(item, 1, prog, prog, &target))
        {
            return false;
        }
        if (target < (int64_t)INT32_MIN || target > (int64_t)UINT32_MAX)
        {
            rv32_program_set_error(prog, item->line, "'la' target address %lld out of 32-bit range", (long long)target);
            return false;
        }
        uint32_t target32 = (uint32_t)target;
        if (item->la_relaxed)
        {
            int32_t saddr = (int32_t)target32;
            if (saddr < -2048 || saddr > 2047)
            {
                rv32_program_set_error(prog, item->line, "'la' relaxed address %d out of 12-bit signed range", saddr);
                return false;
            }
            out_words[0] = rv32_encode_i(0x13U, rd, 0x0U, 0U, saddr);
            *out_count = 1;
            return true;
        }
        uint32_t delta = target32 - item->addr;
        uint32_t hi = (delta + 0x800U) >> 12;
        int32_t lo = (int32_t)(delta - (hi << 12));
        out_words[0] = rv32_encode_u(0x17U, rd, hi);
        out_words[1] = rv32_encode_i(0x13U, rd, 0x0U, rd, lo);
        *out_count = 2;
        return true;
    }

    rv32_program_set_error(prog, item->line, "unsupported instruction '%s'", m);
    return false;
}
