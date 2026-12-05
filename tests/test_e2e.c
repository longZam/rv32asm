#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rv32asm_backend.h"

static uint8_t* read_entire_file(const char* path, size_t* out_len)
{
    FILE* fp = fopen(path, "rb");
    if (fp == NULL)
    {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0)
    {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    uint8_t* buf = malloc((size_t)sz + 1U);
    if (buf == NULL)
    {
        fclose(fp);
        return NULL;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz)
    {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

static bool file_exists(const char* path)
{
    FILE* fp = fopen(path, "rb");
    if (fp == NULL)
    {
        return false;
    }
    fclose(fp);
    return true;
}

static const char* find_examples_prefix(void)
{
    if (file_exists("examples/asm_example1/asm_example1.s"))
    {
        return "examples";
    }
    if (file_exists("../examples/asm_example1/asm_example1.s"))
    {
        return "../examples";
    }
    return NULL;
}

static void verify_example(const char* prefix, int idx, bool allow_trailing_zero_word)
{
    char src_path[512];
    char ref_path[512];
    char out_path[512];
    snprintf(src_path, sizeof(src_path), "%s/asm_example%d/asm_example%d.s", prefix, idx, idx);
    snprintf(ref_path, sizeof(ref_path), "%s/asm_example%d/asm_example%d.cpulator.bin", prefix, idx, idx);
    snprintf(out_path, sizeof(out_path), "/tmp/rv32asm_ctest_ex%d.bin", idx);
    remove(out_path);

    char err_buf[RV32_ERR_BUF_SIZE] = {0};
    bool ok = rv32_assemble_file(src_path, out_path, NULL, err_buf, sizeof(err_buf));
    if (!ok)
    {
        fprintf(stderr, "Failed assembling example %d: %s\n", idx, err_buf);
    }
    assert(ok);

    size_t got_len = 0;
    size_t ref_len = 0;
    uint8_t* got = read_entire_file(out_path, &got_len);
    uint8_t* ref = read_entire_file(ref_path, &ref_len);
    remove(out_path);
    assert(got != NULL && ref != NULL);

    if (allow_trailing_zero_word)
    {
        assert(ref_len == 736);
        assert(got_len == 740);
        assert(memcmp(got, ref, ref_len) == 0);
        assert(got[736] == 0 && got[737] == 0 && got[738] == 0 && got[739] == 0);
    }
    else
    {
        if (got_len != ref_len)
        {
            fprintf(stderr, "Example %d length mismatch: got %zu, ref %zu\n", idx, got_len, ref_len);
        }
        assert(got_len == ref_len);
        for (size_t i = 0; i < ref_len; ++i)
        {
            if (got[i] != ref[i])
            {
                fprintf(stderr, "Example %d byte mismatch at 0x%zX: got 0x%02X, ref 0x%02X\n", idx, i, got[i], ref[i]);
                assert(got[i] == ref[i]);
            }
        }
    }

    free(got);
    free(ref);
    printf("test_e2e: asm_example%d VERIFIED (%zu bytes)\n", idx, got_len);
}

static void verify_error_creates_no_bin(void)
{
    const char* bad_src = "/tmp/rv32asm_ctest_bad.s";
    const char* bad_bin = "/tmp/rv32asm_ctest_bad.bin";
    remove(bad_src);
    remove(bad_bin);

    FILE* fp = fopen(bad_src, "wb");
    assert(fp != NULL);
    fputs("_start:\n  j UNDEFINED_TARGET\n", fp);
    fclose(fp);

    char err_buf[RV32_ERR_BUF_SIZE] = {0};
    bool ok = rv32_assemble_file(bad_src, bad_bin, NULL, err_buf, sizeof(err_buf));
    assert(!ok);
    assert(err_buf[0] != '\0');
    assert(!file_exists(bad_bin));

    // Verify stale pre-existing .bin file is removed on assembly error.
    FILE* stale_fp = fopen(bad_bin, "wb");
    assert(stale_fp != NULL);
    const char stale_data[] = "STALE_DATA_SHOULD_BE_REMOVED";
    assert(fwrite(stale_data, 1, sizeof(stale_data), stale_fp) == sizeof(stale_data));
    fclose(stale_fp);
    assert(file_exists(bad_bin));

    memset(err_buf, 0, sizeof(err_buf));
    ok = rv32_assemble_file(bad_src, bad_bin, NULL, err_buf, sizeof(err_buf));
    assert(!ok);
    assert(!file_exists(bad_bin));

    remove(bad_src);
    remove(bad_bin);
}

int main(void)
{
    const char* prefix = find_examples_prefix();
    assert(prefix != NULL);

    verify_example(prefix, 1, false);
    verify_example(prefix, 2, true);
    verify_example(prefix, 3, false);
    verify_example(prefix, 4, false);
    verify_error_creates_no_bin();

    printf("test_e2e: ALL PASSED\n");
    return 0;
}
