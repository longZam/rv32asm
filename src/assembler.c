#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rv32asm_backend.h"
#include "rv32asm_frontend.h"

static void write_le16(uint8_t* dst, uint16_t v)
{
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void write_le32(uint8_t* dst, uint32_t v)
{
    dst[0] = (uint8_t)(v & 0xFFU);
    dst[1] = (uint8_t)((v >> 8) & 0xFFU);
    dst[2] = (uint8_t)((v >> 16) & 0xFFU);
    dst[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static bool emit_section_items(AsmProgram* prog, SectionKind sec, uint8_t* buf, size_t total_size)
{
    char err_buf[256] = {0};
    for (size_t i = 0; i < prog->item_count; ++i)
    {
        const IrItem* item = &prog->items[i];
        if (item->section != sec)
        {
            continue;
        }
        if (item->kind == IR_LABEL || item->size == 0)
        {
            continue;
        }

        if (item->addr < prog->text_start)
        {
            rv32_program_set_error(prog, item->line, "item address 0x%08X below text_start 0x%08X", item->addr, prog->text_start);
            return false;
        }
        size_t offset = (size_t)(item->addr - prog->text_start);
        if (offset > total_size || item->size > total_size - offset)
        {
            rv32_program_set_error(prog, item->line, "binary buffer overflow at address 0x%08X", item->addr);
            return false;
        }

        switch (item->kind)
        {
            case IR_INSN: {
                uint32_t words[2] = {0, 0};
                size_t word_count = 0;
                if (!rv32_encode_insn(item, prog, words, &word_count))
                {
                    return false;
                }
                if (word_count * 4U != item->size)
                {
                    rv32_program_set_error(prog, item->line, "instruction '%s' encoded size mismatch (layout=%u, encoded=%zu)", item->text, item->size, word_count * 4U);
                    return false;
                }
                for (size_t w = 0; w < word_count; ++w)
                {
                    write_le32(buf + offset + w * 4U, words[w]);
                }
                break;
            }

            case IR_DIR_BYTE:
                for (size_t k = 0; k < item->op_count; ++k)
                {
                    int64_t val = 0;
                    if (!rv32_eval_expr(item->ops[k].expr_text, &prog->symtab, item->line, &val, err_buf, sizeof(err_buf)))
                    {
                        rv32_program_set_error(prog, item->line, ".byte operand %zu: %s", k + 1, err_buf);
                        return false;
                    }
                    if (val < -128 || val > 255)
                    {
                        rv32_program_set_error(prog, item->line, ".byte value %lld out of range [-128, 255]", (long long)val);
                        return false;
                    }
                    buf[offset + k] = (uint8_t)(val & 0xFF);
                }
                break;

            case IR_DIR_HALF:
                for (size_t k = 0; k < item->op_count; ++k)
                {
                    int64_t val = 0;
                    if (!rv32_eval_expr(item->ops[k].expr_text, &prog->symtab, item->line, &val, err_buf, sizeof(err_buf)))
                    {
                        rv32_program_set_error(prog, item->line, ".half operand %zu: %s", k + 1, err_buf);
                        return false;
                    }
                    if (val < -32768 || val > 65535)
                    {
                        rv32_program_set_error(prog, item->line, ".half value %lld out of range [-32768, 65535]", (long long)val);
                        return false;
                    }
                    write_le16(buf + offset + k * 2U, (uint16_t)(val & 0xFFFF));
                }
                break;

            case IR_DIR_WORD:
                for (size_t k = 0; k < item->op_count; ++k)
                {
                    int64_t val = 0;
                    if (!rv32_eval_expr(item->ops[k].expr_text, &prog->symtab, item->line, &val, err_buf, sizeof(err_buf)))
                    {
                        rv32_program_set_error(prog, item->line, ".word operand %zu: %s", k + 1, err_buf);
                        return false;
                    }
                    if (val < (int64_t)INT32_MIN || val > (int64_t)UINT32_MAX)
                    {
                        rv32_program_set_error(prog, item->line, ".word value %lld out of 32-bit range", (long long)val);
                        return false;
                    }
                    write_le32(buf + offset + k * 4U, (uint32_t)val);
                }
                break;

            case IR_DIR_ASCII:
            case IR_DIR_ASCIZ: {
                size_t cur = offset;
                for (size_t k = 0; k < item->op_count; ++k)
                {
                    if (item->ops[k].str_len > 0 && item->ops[k].str_bytes != NULL)
                    {
                        memcpy(buf + cur, item->ops[k].str_bytes, item->ops[k].str_len);
                        cur += item->ops[k].str_len;
                    }
                    if (item->kind == IR_DIR_ASCIZ)
                    {
                        buf[cur++] = 0;
                    }
                }
                break;
            }

            case IR_DIR_SPACE: {
                uint8_t fill = 0;
                if (item->op_count == 2)
                {
                    int64_t val = 0;
                    if (!rv32_eval_expr(item->ops[1].expr_text, &prog->symtab, item->line, &val, err_buf, sizeof(err_buf)))
                    {
                        rv32_program_set_error(prog, item->line, ".space fill operand: %s", err_buf);
                        return false;
                    }
                    if (val < -128 || val > 255)
                    {
                        rv32_program_set_error(prog, item->line, ".space fill value %lld out of range [-128, 255]", (long long)val);
                        return false;
                    }
                    fill = (uint8_t)(val & 0xFF);
                }
                memset(buf + offset, fill, item->size);
                break;
            }

            case IR_DIR_ALIGN:
                memset(buf + offset, 0, item->size);
                break;

            case IR_LABEL:
                break;
        }
    }
    return true;
}

static bool validate_bss_items(AsmProgram* prog)
{
    char err_buf[256] = {0};
    for (size_t i = 0; i < prog->item_count; ++i)
    {
        const IrItem* item = &prog->items[i];
        if (item->section != SEC_BSS)
        {
            continue;
        }
        if (item->kind == IR_DIR_SPACE && item->op_count == 2)
        {
            int64_t val = 0;
            if (!rv32_eval_expr(item->ops[1].expr_text, &prog->symtab, item->line, &val, err_buf, sizeof(err_buf)))
            {
                rv32_program_set_error(prog, item->line, ".space fill operand in .bss: %s", err_buf);
                return false;
            }
            if (val != 0)
            {
                rv32_program_set_error(prog, item->line, "non-zero .space fill value %lld not allowed in .bss", (long long)val);
                return false;
            }
        }
        else if (item->kind != IR_LABEL && item->kind != IR_DIR_SPACE && item->kind != IR_DIR_ALIGN)
        {
            rv32_program_set_error(prog, item->line, "initialized data or instruction not allowed in .bss");
            return false;
        }
    }
    return true;
}

bool rv32_emit_binary(AsmProgram* prog, uint8_t** out_buf, size_t* out_size)
{
    if (prog == NULL || out_buf == NULL || out_size == NULL)
    {
        return false;
    }
    *out_buf = NULL;
    *out_size = 0;
    if (prog->has_error)
    {
        return false;
    }

    if (!validate_bss_items(prog))
    {
        return false;
    }

    size_t total_size = (size_t)prog->text_size + (size_t)prog->data_size;
    uint8_t* buf = calloc(total_size > 0 ? total_size : 1U, 1U);
    if (buf == NULL)
    {
        rv32_program_set_error(prog, 0, "out of memory allocating %zu-byte output binary", total_size);
        return false;
    }

    if (!emit_section_items(prog, SEC_TEXT, buf, total_size) || !emit_section_items(prog, SEC_DATA, buf, total_size))
    {
        free(buf);
        return false;
    }

    *out_buf = buf;
    *out_size = total_size;
    return true;
}

static bool write_listing_file(const AsmProgram* prog, const uint8_t* buf, size_t buf_size, const char* lst_path)
{
    FILE* fp = fopen(lst_path, "wb");
    if (fp == NULL)
    {
        return false;
    }
    for (size_t i = 0; i < prog->item_count; ++i)
    {
        const IrItem* item = &prog->items[i];
        const char* src = (item->source_line != NULL) ? item->source_line : "";
        if (item->section == SEC_BSS || item->size == 0)
        {
            fprintf(fp, "%08X  %-18s  %s\n", item->addr, "", src);
            continue;
        }
        size_t offset = (size_t)(item->addr - prog->text_start);
        if (item->kind == IR_INSN && offset + item->size <= buf_size)
        {
            if (item->size == 4)
            {
                uint32_t w = (uint32_t)buf[offset] | ((uint32_t)buf[offset + 1] << 8) | ((uint32_t)buf[offset + 2] << 16) | ((uint32_t)buf[offset + 3] << 24);
                fprintf(fp, "%08X  %08X            %s\n", item->addr, w, src);
            }
            else if (item->size == 8)
            {
                uint32_t w0 = (uint32_t)buf[offset] | ((uint32_t)buf[offset + 1] << 8) | ((uint32_t)buf[offset + 2] << 16) | ((uint32_t)buf[offset + 3] << 24);
                uint32_t w1 = (uint32_t)buf[offset + 4] | ((uint32_t)buf[offset + 5] << 8) | ((uint32_t)buf[offset + 6] << 16) | ((uint32_t)buf[offset + 7] << 24);
                fprintf(fp, "%08X  %08X %08X   %s\n", item->addr, w0, w1, src);
            }
        }
        else
        {
            fprintf(fp, "%08X  (%u bytes)         %s\n", item->addr, item->size, src);
        }
    }
    return fclose(fp) == 0;
}

static void format_prog_error(const AsmProgram* prog, const char* input_path, char* err_buf, size_t err_cap)
{
    if (err_buf == NULL || err_cap == 0)
    {
        return;
    }
    const char* path = (input_path != NULL) ? input_path : "<input>";
    if (prog->error_line > 0)
    {
        snprintf(err_buf, err_cap, "%s:%d: error: %s", path, prog->error_line, prog->error_msg);
    }
    else
    {
        snprintf(err_buf, err_cap, "%s: error: %s", path, prog->error_msg);
    }
}

static void remove_stale_output_bin(const char* input_path, const char* output_bin_path)
{
    if (output_bin_path == NULL || output_bin_path[0] == '\0')
    {
        return;
    }
    if (input_path != NULL && strcmp(input_path, output_bin_path) == 0)
    {
        return;
    }
    remove(output_bin_path);
}

bool rv32_assemble_file(const char* input_path, const char* output_bin_path, const char* output_lst_path, char* err_buf, size_t err_cap)
{
    if (input_path == NULL || output_bin_path == NULL)
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "invalid input or output path");
        }
        remove_stale_output_bin(input_path, output_bin_path);
        return false;
    }

    AsmProgram prog;
    rv32_program_init(&prog);

    if (!rv32_parse_file(input_path, &prog))
    {
        format_prog_error(&prog, input_path, err_buf, err_cap);
        rv32_program_free(&prog);
        remove_stale_output_bin(input_path, output_bin_path);
        return false;
    }

    if (!rv32_layout_program(&prog))
    {
        format_prog_error(&prog, input_path, err_buf, err_cap);
        rv32_program_free(&prog);
        remove_stale_output_bin(input_path, output_bin_path);
        return false;
    }

    uint8_t* bin_buf = NULL;
    size_t bin_size = 0;
    if (!rv32_emit_binary(&prog, &bin_buf, &bin_size))
    {
        format_prog_error(&prog, input_path, err_buf, err_cap);
        rv32_program_free(&prog);
        remove_stale_output_bin(input_path, output_bin_path);
        return false;
    }

    FILE* fp = fopen(output_bin_path, "wb");
    if (fp == NULL)
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "cannot create output file '%s'", output_bin_path);
        }
        free(bin_buf);
        rv32_program_free(&prog);
        remove_stale_output_bin(input_path, output_bin_path);
        return false;
    }

    bool write_ok = true;
    if (bin_size > 0 && fwrite(bin_buf, 1, bin_size, fp) != bin_size)
    {
        write_ok = false;
    }
    if (fclose(fp) != 0)
    {
        write_ok = false;
    }

    if (!write_ok)
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "failed to write output file '%s'", output_bin_path);
        }
        free(bin_buf);
        rv32_program_free(&prog);
        remove_stale_output_bin(input_path, output_bin_path);
        return false;
    }

    if (output_lst_path != NULL)
    {
        if (!write_listing_file(&prog, bin_buf, bin_size, output_lst_path))
        {
            if (err_buf != NULL && err_cap > 0)
            {
                snprintf(err_buf, err_cap, "failed to write listing file '%s'", output_lst_path);
            }
            free(bin_buf);
            rv32_program_free(&prog);
            remove_stale_output_bin(input_path, output_bin_path);
            return false;
        }
    }

    free(bin_buf);
    rv32_program_free(&prog);
    return true;
}
