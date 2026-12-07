#include <stdlib.h>
#include <string.h>
#include "error.h"
#include "compile_log.h"

typedef struct Diagnostic {
    struct Diagnostic *next;
    ErrorCode code;
    int line;
    char message[];
} Diagnostic;

static const char *filename = "<stdin>";
static int count;
static int lost_diagnostics;
static Diagnostic *first;
static Diagnostic **next = &first;

static const char *const codes[] = {
    [ERROR_LEX] = "LEX", [ERROR_SYN] = "SYN", [ERROR_AST] = "AST",
    [ERROR_SEM] = "SEM", [ERROR_TAC] = "TAC", [ERROR_JVM] = "JVM",
    [ERROR_OTH] = "OTH",
};

void error_set_file(const char *path) {
    filename = path;
}

void error_report(ErrorCode code, int line, int col, const char *message) {
    static const char *const kinds[] = {
        [ERROR_LEX] = "lexical error", [ERROR_SYN] = "syntax error",
        [ERROR_AST] = "AST error", [ERROR_SEM] = "semantic error",
        [ERROR_TAC] = "TAC error", [ERROR_JVM] = "JVM error", [ERROR_OTH] = "error",
    };
    if (line > 0)
        fprintf(stderr, "%s:%d:%d: %s: %s\n", filename, line, col, kinds[code], message);
    else
        fprintf(stderr, "%s: %s: %s\n", filename, kinds[code], message);
    count++;

    Diagnostic *entry = malloc(sizeof *entry + strlen(message) + 1);
    if (!entry) {
        lost_diagnostics = 1;
        return;
    }
    entry->next = NULL;
    entry->code = code;
    entry->line = line;
    strcpy(entry->message, message);
    *next = entry;
    next = &entry->next;
}

void error_report_io(ErrorCode code, const char *path, int reason) {
    char message[1024];
    snprintf(message, sizeof message, "%s: %s", path, strerror(reason));
    error_report(code, 0, 0, message);
}

int error_count(void) {
    return count;
}

static void write_diagnostic(FILE *out, ErrorCode code, int line, const char *message) {
    fprintf(out, "{\"code\": \"%s\", \"line\": ", codes[code]);
    if (line > 0) fprintf(out, "%d", line);
    else fputs("null", out);
    fputs(", \"message\": ", out);
    json_string(out, message);
    fputc('}', out);
}

void error_write_json(FILE *out) {
    fputc('[', out);
    for (const Diagnostic *entry = first; entry; entry = entry->next) {
        if (entry != first) fputs(", ", out);
        write_diagnostic(out, entry->code, entry->line, entry->message);
    }
    if (lost_diagnostics) {
        if (first) fputs(", ", out);
        write_diagnostic(out, ERROR_OTH, 0, "Out of memory while recording diagnostics");
    }
    fputc(']', out);
}

void error_free(void) {
    while (first) {
        Diagnostic *entry = first;
        first = entry->next;
        free(entry);
    }
    next = &first;
    count = lost_diagnostics = 0;
}
