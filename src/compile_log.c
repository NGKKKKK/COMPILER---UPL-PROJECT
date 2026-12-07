#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "compile.h"
#include "compile_log.h"
#include "error.h"

/* Preserve well-formed UTF-8, including paths outside ASCII. */
static size_t utf8_length(const unsigned char *s) {
    size_t length;
    if (*s >= 0xc2 && *s <= 0xdf) length = 2;
    else if (*s >= 0xe0 && *s <= 0xef) length = 3;
    else if (*s >= 0xf0 && *s <= 0xf4) length = 4;
    else return 0;

    if ((*s == 0xe0 && s[1] < 0xa0) || (*s == 0xed && s[1] >= 0xa0) ||
        (*s == 0xf0 && s[1] < 0x90) || (*s == 0xf4 && s[1] >= 0x90))
        return 0;
    for (size_t i = 1; i < length; i++)
        if ((s[i] & 0xc0) != 0x80) return 0;
    return length;
}

void json_string(FILE *out, const char *value) {
    fputc('"', out);
    for (const unsigned char *s = (const unsigned char *)value; *s;) {
        if (*s == '"' || *s == '\\') {
            fputc('\\', out);
            fputc(*s++, out);
        } else if (*s >= 0x20 && *s < 0x80) {
            fputc(*s++, out);
        } else {
            size_t length = *s < 0x20 ? 0 : utf8_length(s);
            if (length) {
                fwrite(s, 1, length, out);
                s += length;
            } else {
                fprintf(out, "\\u%04x", (unsigned)*s++);
            }
        }
    }
    fputc('"', out);
}

static void write_symbols(FILE *out, const SymbolTable *symbols) {
    if (!symbols) {
        fputs("null", out);
        return;
    }
    fputc('[', out);
    for (int i = 0; i < symbols->count; i++) {
        const Symbol *symbol = &symbols->entries[i];
        fputs(i ? ",\n" : "\n", out);
        fprintf(out, "    {\"id\": \"v%d\", \"name\": ", i + 1);
        json_string(out, symbol->name);
        fprintf(out, ", \"type\": \"%s\", \"scope\": \"S%d\", \"line\": %d}",
                symbol->type == TYPE_INT ? "int" : "bool",
                symbol->scope_id, symbol->declaration.line);
    }
    if (symbols->count) fputs("\n  ", out);
    fputc(']', out);
}

static void write_operand(FILE *out, TacOperand operand) {
    switch (operand.kind) {
        case TAC_NONE: fputs("null", out); break;
        case TAC_CONSTANT:
            if (operand.type == TYPE_BOOL) fputs(operand.value ? "true" : "false", out);
            else fprintf(out, "%d", operand.value);
            break;
        case TAC_VARIABLE: fprintf(out, "\"v%d\"", operand.value + 1); break;
        case TAC_TEMPORARY: fprintf(out, "\"t%d\"", operand.value + 1); break;
        case TAC_LABEL_REF: fprintf(out, "\"L%d\"", operand.value); break;
    }
}

static void write_tac(FILE *out, const TacProgram *program) {
    static const char *const ops[] = {
        [TAC_COPY] = "ASSIGN", [TAC_ADD] = "ADD", [TAC_MUL] = "MUL",
        [TAC_GT] = "GT", [TAC_GE] = "GE", [TAC_EQ] = "EQ",
        [TAC_LABEL] = "LABEL", [TAC_GOTO] = "GOTO",
        [TAC_IF_TRUE] = "IF_TRUE", [TAC_IF_FALSE] = "IF_FALSE", [TAC_PRINT] = "PRINT",
    };
    if (!program) {
        fputs("null", out);
        return;
    }
    fputc('[', out);
    for (int i = 0; i < program->count; i++) {
        const Quad *q = &program->quads[i];
        fprintf(out, "%s    [\"%s\", ", i ? ",\n" : "\n", ops[q->op]);
        write_operand(out, q->arg1);
        fputs(", ", out);
        write_operand(out, q->arg2);
        fputs(", ", out);
        write_operand(out, q->result);
        fputc(']', out);
    }
    if (program->count) fputs("\n  ", out);
    fputc(']', out);
}

int compile_log_write(const char *path, const char *source, int status,
                      const SymbolTable *symbols, const TacProgram *program) {
    char *temporary = path_in_parent(path, ".upl-log-XXXXXX");
    if (!temporary) return -1;

    int result = -1;
    int fd = mkstemp(temporary);
    if (fd < 0) {
        error_report_io(ERROR_OTH, path, errno);
        free(temporary);
        return -1;
    }

    FILE *out = fdopen(fd, "w");
    if (out) {
        fputs("{\n  \"source\": ", out);
        json_string(out, source);
        fprintf(out, ",\n  \"status\": \"%s\",\n  \"errors\": ", status ? "failed" : "success");
        error_write_json(out);
        fputs(",\n  \"symbols\": ", out);
        write_symbols(out, symbols);
        fputs(",\n  \"tac\": ", out);
        write_tac(out, program);
        fputs("\n}\n", out);

        if (close_output(out, path, ERROR_OTH) == 0) {
            if (rename(temporary, path) == 0) result = 0;
            else error_report_io(ERROR_OTH, path, errno);
        }
    } else {
        error_report_io(ERROR_OTH, path, errno);
        close(fd);
    }

    if (result != 0) unlink(temporary);
    free(temporary);
    return result;
}
