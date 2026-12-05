#include "rv32asm_backend.h"

// Stub file owned by Codex (Backend: RV32IM + Zicsr instruction encoder).
uint32_t rv32_encode_r(uint32_t opcode, uint32_t rd, uint32_t funct3, uint32_t rs1, uint32_t rs2, uint32_t funct7)
{
    (void)opcode;
    (void)rd;
    (void)funct3;
    (void)rs1;
    (void)rs2;
    (void)funct7;
    return 0;
}

uint32_t rv32_encode_i(uint32_t opcode, uint32_t rd, uint32_t funct3, uint32_t rs1, int32_t imm12)
{
    (void)opcode;
    (void)rd;
    (void)funct3;
    (void)rs1;
    (void)imm12;
    return 0;
}

uint32_t rv32_encode_s(uint32_t opcode, uint32_t funct3, uint32_t rs1, uint32_t rs2, int32_t imm12)
{
    (void)opcode;
    (void)funct3;
    (void)rs1;
    (void)rs2;
    (void)imm12;
    return 0;
}

uint32_t rv32_encode_b(uint32_t opcode, uint32_t funct3, uint32_t rs1, uint32_t rs2, int32_t imm13)
{
    (void)opcode;
    (void)funct3;
    (void)rs1;
    (void)rs2;
    (void)imm13;
    return 0;
}

uint32_t rv32_encode_u(uint32_t opcode, uint32_t rd, uint32_t imm20)
{
    (void)opcode;
    (void)rd;
    (void)imm20;
    return 0;
}

uint32_t rv32_encode_j(uint32_t opcode, uint32_t rd, int32_t imm21)
{
    (void)opcode;
    (void)rd;
    (void)imm21;
    return 0;
}

uint32_t rv32_insn_size(const IrItem *item, AsmProgram *prog)
{
    (void)item;
    (void)prog;
    return 0;
}

bool rv32_encode_insn(const IrItem *item, AsmProgram *prog, uint32_t out_words[2], size_t *out_count)
{
    (void)item;
    (void)prog;
    (void)out_words;
    (void)out_count;
    return false;
}
