#ifndef RV32ASM_TYPES_H
#define RV32ASM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RV32_DEFAULT_TEXT_START 0x00000000U
#define RV32_DEFAULT_STACK_TOP 0x00040000U
#define RV32_ERR_BUF_SIZE 1024

typedef enum
{
    SEC_TEXT = 0,
    SEC_DATA = 1,
    SEC_BSS = 2
} SectionKind;

typedef enum
{
    SYM_LABEL = 0,
    SYM_EQU = 1,
    SYM_PREDEFINED = 2
} SymbolKind;

typedef struct
{
    char* name;
    SymbolKind kind;
    SectionKind section;
    uint32_t value;
    int64_t equ_value;
    bool is_global;
    bool is_defined;
    int line;
} Symbol;

typedef struct
{
    Symbol* items;
    size_t count;
    size_t capacity;
} SymbolTable;

typedef enum
{
    OP_NONE = 0,
    OP_REG = 1,
    OP_EXPR = 2,
    OP_MEM = 3,
    OP_STRING = 4
} OperandKind;

typedef struct
{
    OperandKind kind;
    int reg;             // OP_REG: 0..31, OP_MEM: base register 0..31
    char* expr_text;     // OP_EXPR: expression/symbol/CSR text; OP_MEM: offset expression ("0" if omitted)
    uint8_t* str_bytes;  // OP_STRING: decoded bytes (without trailing NUL even for .asciz)
    size_t str_len;      // OP_STRING: byte length
} Operand;

typedef enum
{
    IR_LABEL = 0,
    IR_INSN = 1,
    IR_DIR_BYTE = 2,
    IR_DIR_HALF = 3,
    IR_DIR_WORD = 4,
    IR_DIR_ASCII = 5,
    IR_DIR_ASCIZ = 6,
    IR_DIR_SPACE = 7,
    IR_DIR_ALIGN = 8
} IrKind;

typedef struct
{
    IrKind kind;
    SectionKind section;
    int line;
    char* source_line;  // Original trimmed source text for diagnostics / optional listing
    char* text;         // IR_LABEL: label name; IR_INSN: lowercased mnemonic; else NULL
    Operand* ops;
    size_t op_count;
    uint32_t addr;    // Computed by backend layout
    uint32_t size;    // Computed by backend layout (bytes)
    bool la_relaxed;  // True if `la rd, sym` relaxed to `addi rd, x0, addr`
} IrItem;

typedef struct
{
    IrItem* items;
    size_t item_count;
    size_t item_capacity;
    SymbolTable symtab;
    uint32_t text_start;
    uint32_t text_size;
    uint32_t data_start;
    uint32_t data_size;
    uint32_t bss_start;
    uint32_t bss_size;
    bool has_error;
    int error_line;
    char error_msg[RV32_ERR_BUF_SIZE];
} AsmProgram;

#endif  // RV32ASM_TYPES_H
