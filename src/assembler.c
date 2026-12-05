#include "rv32asm_backend.h"

#include <stdio.h>

// Stub file owned by Codex (Backend: binary emitter & top-level assembler).
bool rv32_emit_binary(AsmProgram *prog, uint8_t **out_buf, size_t *out_size)
{
    (void)prog;
    (void)out_buf;
    (void)out_size;
    return false;
}

bool rv32_assemble_file(const char *input_path, const char *output_bin_path, const char *output_lst_path, char *err_buf, size_t err_cap)
{
    (void)input_path;
    (void)output_bin_path;
    (void)output_lst_path;
    if (err_buf != NULL && err_cap > 0)
    {
        snprintf(err_buf, err_cap, "rv32_assemble_file stub not implemented");
    }
    return false;
}
