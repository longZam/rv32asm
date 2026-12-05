#ifndef RV32ASM_FRONTEND_H
#define RV32ASM_FRONTEND_H

#include "rv32asm_types.h"

// Program & symbol table lifecycle
void rv32_program_init(AsmProgram* prog);
void rv32_program_free(AsmProgram* prog);
void rv32_program_set_error(AsmProgram* prog, int line, const char* fmt, ...);

void rv32_symtab_init(SymbolTable* symtab);
void rv32_symtab_free(SymbolTable* symtab);
Symbol* rv32_symtab_find(const SymbolTable* symtab, const char* name);
Symbol* rv32_symtab_upsert(SymbolTable* symtab, const char* name, SymbolKind kind, SectionKind section, int line);
bool rv32_symtab_init_predefined(SymbolTable* symtab, uint32_t text_start, uint32_t stack_top);

// Register & CSR parsing helpers
// Returns 0..31 on success, -1 if invalid
int rv32_parse_register(const char* token);

// Parses CSR name (mstatus, mie, mtvec, mscratch, mepc, mcause, mtval, mip, mhartid) or numeric expression (0..0xFFF)
// Returns 0..4095 on success, -1 if invalid
int rv32_parse_csr(const char* token, const SymbolTable* symtab);

// Constant/symbol integer expression evaluator
// Supports: decimal, 0x hex, 0b binary, char literals ('A', '\r', '\n', '\0', '\\', '\''),
// defined symbols (SYM_EQU, SYM_LABEL, SYM_PREDEFINED), parentheses,
// unary (+, -, ~), binary (*, /, %, +, -, <<, >>, &, ^, |).
// Returns true on success and stores result in *out_val; false on error with message in err_buf.
bool rv32_eval_expr(const char* expr_text, const SymbolTable* symtab, int line, int64_t* out_val, char* err_buf, size_t err_cap);

// Parses full assembly source text into AsmProgram (IR items + symbol table).
// Populates .equ constants, .globl flags, IR_LABEL, IR_INSN, IR_DIR_* items.
// Returns true on success; false if any syntax/semantic parse error occurred (prog->has_error set).
bool rv32_parse_source(const char* source, AsmProgram* prog);

// Convenience wrapper that reads file from disk and calls rv32_parse_source.
bool rv32_parse_file(const char* filepath, AsmProgram* prog);

#endif  // RV32ASM_FRONTEND_H
