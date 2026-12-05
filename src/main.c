#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rv32asm_backend.h"

static bool derive_output_bin_name(const char* input_path, char* out_buf, size_t out_cap)
{
    if (input_path == NULL || input_path[0] == '\0')
    {
        return false;
    }
    const char* base = input_path;
    for (const char* p = input_path; *p != '\0'; ++p)
    {
        if (*p == '/' || *p == '\\')
        {
            base = p + 1;
        }
    }
    if (base[0] == '\0')
    {
        return false;
    }
    const char* dot = strrchr(base, '.');
    size_t stem_len = (dot != NULL && dot != base) ? (size_t)(dot - base) : strlen(base);
    if (stem_len == 0 || stem_len + 5U > out_cap)
    {
        return false;
    }
    memcpy(out_buf, base, stem_len);
    memcpy(out_buf + stem_len, ".bin", 5U);
    return true;
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "Usage: %s <input.s>\n", (argc > 0 && argv[0] != NULL) ? argv[0] : "program");
        return 1;
    }

    char out_bin[4096];
    if (!derive_output_bin_name(argv[1], out_bin, sizeof(out_bin)))
    {
        fprintf(stderr, "error: invalid input filename '%s'\n", argv[1]);
        return 1;
    }

    char err_buf[RV32_ERR_BUF_SIZE] = {0};
    if (!rv32_assemble_file(argv[1], out_bin, NULL, err_buf, sizeof(err_buf)))
    {
        fprintf(stderr, "%s\n", err_buf[0] != '\0' ? err_buf : "error: assembly failed");
        return 1;
    }
    return 0;
}
