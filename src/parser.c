#include "rv32asm_frontend.h"

// Stub file owned by Claude Code (Frontend: parser, register & CSR helpers).
int rv32_parse_register(const char *token)
{
    (void)token;
    return -1;
}

int rv32_parse_csr(const char *token, const SymbolTable *symtab)
{
    (void)token;
    (void)symtab;
    return -1;
}

bool rv32_parse_source(const char *source, AsmProgram *prog)
{
    (void)source;
    rv32_program_set_error(prog, 0, "rv32_parse_source stub not implemented");
    return false;
}

bool rv32_parse_file(const char *filepath, AsmProgram *prog)
{
    (void)filepath;
    rv32_program_set_error(prog, 0, "rv32_parse_file stub not implemented");
    return false;
}
