#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frontend_internal.h"
#include "rv32asm_frontend.h"

typedef struct
{
    const char* src;
    size_t pos;
    const SymbolTable* symtab;
    int line;
    char* err_buf;
    size_t err_cap;
    bool has_error;
} ExprParser;

static void expr_set_err(ExprParser* p, const char* fmt, ...)
{
    if (p->has_error)
    {
        return;
    }
    p->has_error = true;
    if (p->err_buf == NULL || p->err_cap == 0)
    {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(p->err_buf, p->err_cap, fmt, ap);
    va_end(ap);
}

static void expr_skip_ws(ExprParser* p)
{
    while (p->src[p->pos] != '\0' && isspace((unsigned char)p->src[p->pos]))
    {
        ++p->pos;
    }
}

static int64_t parse_bitor(ExprParser* p);

static int64_t parse_number(ExprParser* p)
{
    const char* s = p->src + p->pos;
    uint64_t val = 0;
    size_t consumed = 0;

    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
    {
        consumed = 2;
        if (!isxdigit((unsigned char)s[consumed]))
        {
            expr_set_err(p, "invalid hexadecimal literal");
            return 0;
        }
        while (isxdigit((unsigned char)s[consumed]))
        {
            char c = s[consumed];
            uint64_t digit = 0;
            if (c >= '0' && c <= '9')
            {
                digit = (uint64_t)(c - '0');
            }
            else if (c >= 'a' && c <= 'f')
            {
                digit = (uint64_t)(10 + (c - 'a'));
            }
            else
            {
                digit = (uint64_t)(10 + (c - 'A'));
            }
            if (val > (UINT64_MAX - digit) / 16ULL)
            {
                expr_set_err(p, "hexadecimal literal overflow");
                return 0;
            }
            val = (val << 4) | digit;
            ++consumed;
        }
    }
    else if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B'))
    {
        consumed = 2;
        if (s[consumed] != '0' && s[consumed] != '1')
        {
            expr_set_err(p, "invalid binary literal");
            return 0;
        }
        while (s[consumed] == '0' || s[consumed] == '1')
        {
            uint64_t digit = (uint64_t)(s[consumed] - '0');
            if (val > (UINT64_MAX - digit) / 2ULL)
            {
                expr_set_err(p, "binary literal overflow");
                return 0;
            }
            val = (val << 1) | digit;
            ++consumed;
        }
    }
    else
    {
        while (isdigit((unsigned char)s[consumed]))
        {
            uint64_t digit = (uint64_t)(s[consumed] - '0');
            if (val > (UINT64_MAX - digit) / 10ULL)
            {
                expr_set_err(p, "decimal literal overflow");
                return 0;
            }
            val = val * 10ULL + digit;
            ++consumed;
        }
    }

    if (rv32_is_ident_cont(s[consumed]))
    {
        expr_set_err(p, "invalid numeric literal suffix near '%c'", s[consumed]);
        return 0;
    }

    p->pos += consumed;
    return (int64_t)val;
}

static int64_t parse_primary(ExprParser* p)
{
    expr_skip_ws(p);
    char c = p->src[p->pos];
    if (c == '\0')
    {
        expr_set_err(p, "unexpected end of expression");
        return 0;
    }
    if (c == '(')
    {
        ++p->pos;
        int64_t v = parse_bitor(p);
        if (p->has_error)
        {
            return 0;
        }
        expr_skip_ws(p);
        if (p->src[p->pos] != ')')
        {
            expr_set_err(p, "expected ')' in expression");
            return 0;
        }
        ++p->pos;
        return v;
    }
    if (c == '\'')
    {
        size_t consumed = 0;
        int64_t ch_val = 0;
        char local_err[128] = {0};
        if (!rv32_parse_char_literal(p->src + p->pos, &consumed, &ch_val, local_err, sizeof(local_err)))
        {
            expr_set_err(p, "%s", local_err);
            return 0;
        }
        p->pos += consumed;
        return ch_val;
    }
    if (isdigit((unsigned char)c))
    {
        return parse_number(p);
    }
    if (rv32_is_ident_start(c))
    {
        size_t start = p->pos;
        ++p->pos;
        while (rv32_is_ident_cont(p->src[p->pos]))
        {
            ++p->pos;
        }
        size_t len = p->pos - start;
        char* name = rv32_strndup(p->src + start, len);
        if (name == NULL)
        {
            expr_set_err(p, "out of memory resolving symbol");
            return 0;
        }
        Symbol* sym = rv32_symtab_find(p->symtab, name);
        if (sym == NULL || !sym->is_defined)
        {
            expr_set_err(p, "undefined symbol '%s'", name);
            free(name);
            return 0;
        }
        free(name);
        if (sym->kind == SYM_EQU)
        {
            return sym->equ_value;
        }
        return (int64_t)(uint64_t)sym->value;
    }

    expr_set_err(p, "unexpected character '%c' in expression", c);
    return 0;
}

static int64_t parse_unary(ExprParser* p)
{
    expr_skip_ws(p);
    char c = p->src[p->pos];
    if (c == '+')
    {
        ++p->pos;
        return parse_unary(p);
    }
    if (c == '-')
    {
        ++p->pos;
        int64_t v = parse_unary(p);
        if (p->has_error)
        {
            return 0;
        }
        return (int64_t)(0ULL - (uint64_t)v);
    }
    if (c == '~')
    {
        ++p->pos;
        int64_t v = parse_unary(p);
        if (p->has_error)
        {
            return 0;
        }
        return (int64_t)(~(uint64_t)v);
    }
    return parse_primary(p);
}

static int64_t parse_mul(ExprParser* p)
{
    int64_t lhs = parse_unary(p);
    while (!p->has_error)
    {
        expr_skip_ws(p);
        char op = p->src[p->pos];
        if (op != '*' && op != '/' && op != '%')
        {
            break;
        }
        ++p->pos;
        int64_t rhs = parse_unary(p);
        if (p->has_error)
        {
            return 0;
        }
        if (op == '*')
        {
            lhs = (int64_t)((uint64_t)lhs * (uint64_t)rhs);
        }
        else if (op == '/')
        {
            if (rhs == 0)
            {
                expr_set_err(p, "division by zero in expression");
                return 0;
            }
            if (lhs == INT64_MIN && rhs == -1)
            {
                expr_set_err(p, "integer overflow in division");
                return 0;
            }
            lhs /= rhs;
        }
        else
        {
            if (rhs == 0)
            {
                expr_set_err(p, "modulo by zero in expression");
                return 0;
            }
            if (lhs == INT64_MIN && rhs == -1)
            {
                lhs = 0;
            }
            else
            {
                lhs %= rhs;
            }
        }
    }
    return lhs;
}

static int64_t parse_add(ExprParser* p)
{
    int64_t lhs = parse_mul(p);
    while (!p->has_error)
    {
        expr_skip_ws(p);
        char op = p->src[p->pos];
        if (op != '+' && op != '-')
        {
            break;
        }
        ++p->pos;
        int64_t rhs = parse_mul(p);
        if (p->has_error)
        {
            return 0;
        }
        if (op == '+')
        {
            lhs = (int64_t)((uint64_t)lhs + (uint64_t)rhs);
        }
        else
        {
            lhs = (int64_t)((uint64_t)lhs - (uint64_t)rhs);
        }
    }
    return lhs;
}

static int64_t parse_shift(ExprParser* p)
{
    int64_t lhs = parse_add(p);
    while (!p->has_error)
    {
        expr_skip_ws(p);
        char c0 = p->src[p->pos];
        char c1 = (c0 != '\0') ? p->src[p->pos + 1] : '\0';
        if ((c0 == '<' && c1 == '<') || (c0 == '>' && c1 == '>'))
        {
            p->pos += 2;
            int64_t rhs = parse_add(p);
            if (p->has_error)
            {
                return 0;
            }
            if (rhs < 0 || rhs >= 64)
            {
                expr_set_err(p, "shift amount %lld out of range (0..63)", (long long)rhs);
                return 0;
            }
            if (c0 == '<')
            {
                lhs = (int64_t)((uint64_t)lhs << (unsigned int)rhs);
            }
            else
            {
                if (lhs >= 0)
                {
                    lhs = (int64_t)((uint64_t)lhs >> (unsigned int)rhs);
                }
                else
                {
                    uint64_t u = (uint64_t)lhs;
                    uint64_t mask = (rhs == 0) ? 0ULL : (~0ULL << (64U - (unsigned int)rhs));
                    lhs = (int64_t)((u >> (unsigned int)rhs) | mask);
                }
            }
        }
        else
        {
            break;
        }
    }
    return lhs;
}

static int64_t parse_bitand(ExprParser* p)
{
    int64_t lhs = parse_shift(p);
    while (!p->has_error)
    {
        expr_skip_ws(p);
        if (p->src[p->pos] != '&' || p->src[p->pos + 1] == '&')
        {
            break;
        }
        ++p->pos;
        int64_t rhs = parse_shift(p);
        if (p->has_error)
        {
            return 0;
        }
        lhs = (int64_t)((uint64_t)lhs & (uint64_t)rhs);
    }
    return lhs;
}

static int64_t parse_bitxor(ExprParser* p)
{
    int64_t lhs = parse_bitand(p);
    while (!p->has_error)
    {
        expr_skip_ws(p);
        if (p->src[p->pos] != '^')
        {
            break;
        }
        ++p->pos;
        int64_t rhs = parse_bitand(p);
        if (p->has_error)
        {
            return 0;
        }
        lhs = (int64_t)((uint64_t)lhs ^ (uint64_t)rhs);
    }
    return lhs;
}

static int64_t parse_bitor(ExprParser* p)
{
    int64_t lhs = parse_bitxor(p);
    while (!p->has_error)
    {
        expr_skip_ws(p);
        if (p->src[p->pos] != '|' || p->src[p->pos + 1] == '|')
        {
            break;
        }
        ++p->pos;
        int64_t rhs = parse_bitxor(p);
        if (p->has_error)
        {
            return 0;
        }
        lhs = (int64_t)((uint64_t)lhs | (uint64_t)rhs);
    }
    return lhs;
}

bool rv32_eval_expr(const char* expr_text, const SymbolTable* symtab, int line, int64_t* out_val, char* err_buf, size_t err_cap)
{
    if (expr_text == NULL || out_val == NULL)
    {
        if (err_buf != NULL && err_cap > 0)
        {
            snprintf(err_buf, err_cap, "null expression");
        }
        return false;
    }
    ExprParser p = {
        .src = expr_text,
        .pos = 0,
        .symtab = symtab,
        .line = line,
        .err_buf = err_buf,
        .err_cap = err_cap,
        .has_error = false,
    };
    int64_t result = parse_bitor(&p);
    if (p.has_error)
    {
        return false;
    }
    expr_skip_ws(&p);
    if (p.src[p.pos] != '\0')
    {
        expr_set_err(&p, "unexpected trailing token '%s' in expression", p.src + p.pos);
        return false;
    }
    *out_val = result;
    return true;
}
