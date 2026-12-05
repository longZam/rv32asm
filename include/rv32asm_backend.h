#ifndef RV32ASM_BACKEND_H
#define RV32ASM_BACKEND_H

#include "rv32asm_types.h"

// Bit-level RV32 instruction format encoders
uint32_t rv32_encode_r(uint32_t opcode, uint32_t rd, uint32_t funct3, uint32_t rs1, uint32_t rs2, uint32_t funct7);
uint32_t rv32_encode_i(uint32_t opcode, uint32_t rd, uint32_t funct3, uint32_t rs1, int32_t imm12);
uint32_t rv32_encode_s(uint32_t opcode, uint32_t funct3, uint32_t rs1, uint32_t rs2, int32_t imm12);
uint32_t rv32_encode_b(uint32_t opcode, uint32_t funct3, uint32_t rs1, uint32_t rs2, int32_t imm13);
uint32_t rv32_encode_u(uint32_t opcode, uint32_t rd, uint32_t imm20);
uint32_t rv32_encode_j(uint32_t opcode, uint32_t rd, int32_t imm21);

// Instruction sizing (Pass 1) and encoding (Pass 2)
// Returns byte size (4 or 8), or 0 on error (sets prog->has_error).
uint32_t rv32_insn_size(const IrItem* item, AsmProgram* prog);

// Encodes an IR_INSN item into 1 or 2 32-bit machine words.
// Sets *out_count (1 or 2). Returns true on success, false on error (sets prog->has_error).
bool rv32_encode_insn(const IrItem* item, AsmProgram* prog, uint32_t out_words[2], size_t* out_count);

// Pass 1 + fixed-point `la` relaxation section layout
// Assigns addresses for .text (starting at prog->text_start), .data (immediately after .text), .bss.
// Updates predefined symbols TEXT_START, _data_start, _bss_start, _bss_end, _stack_top.
bool rv32_layout_program(AsmProgram* prog);

// Pass 2 raw binary generation (text || data; .bss excluded)
// Allocates *out_buf (caller frees) and sets *out_size. Returns false on error.
bool rv32_emit_binary(AsmProgram* prog, uint8_t** out_buf, size_t* out_size);

// Full end-to-end assembly: parses input_path, runs layout + emit, writes output_bin_path
// (and optional output_lst_path if non-NULL). Never creates output_bin_path if any error occurs.
bool rv32_assemble_file(const char* input_path, const char* output_bin_path, const char* output_lst_path, char* err_buf, size_t err_cap);

#endif  // RV32ASM_BACKEND_H
