#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "ast.h"
#include "compile.h"
#include "compile_log.h"
#include "error.h"
#include "jvm.h"
#include "parser.tab.h"
#include "token_name.h"

extern FILE *yyin;
extern char *yytext;
extern Node *ast_root;
int yylex(void);
int yylex_destroy(void);
int yyparse(void);

typedef enum { MODE_COMPILE, MODE_TOKENS, MODE_PARSE } Mode;
typedef enum { DISPLAY_NONE, DISPLAY_TAC, DISPLAY_BYTECODE } Display;

static void dump_tokens(void) {
    int tok;
    printf("%-8s %-10s %s\n", "LINE:COL", "TOKEN", "LEXEME");
    while ((tok = yylex()) != 0) {
        printf("%d:%-5d %-10s '%s'\n", yylloc.first_line, yylloc.first_column,
               token_name(tok), yytext);
        if (tok == T_ID) free(yylval.sval);
    }
}

static FILE *open_source(const char *path) {
    FILE *in = fopen(path, "r");
    if (!in) {
        error_report_io(ERROR_OTH, path, errno);
        return NULL;
    }

    struct stat st;
    int reason = 0;
    if (fstat(fileno(in), &st) != 0) reason = errno;
    else if (S_ISDIR(st.st_mode)) reason = EISDIR;
    if (reason) {
        fclose(in);
        error_report_io(ERROR_OTH, path, reason);
        return NULL;
    }
    return in;
}

static int analyze_source(const char *path, Mode mode) {
    FILE *in = open_source(path);
    if (!in) return 2;

    yyin = in;
    int parse_status = 0;
    if (mode == MODE_TOKENS) dump_tokens();
    else parse_status = yyparse();
    yylex_destroy();
    fclose(in);

    if (parse_status == 2) return 2;
    if (error_count()) return 1;
    if (mode != MODE_TOKENS && (parse_status != 0 || !ast_root)) {
        error_report(ERROR_AST, 0, 0, "No AST was generated");
        return 2;
    }
    return 0;
}

static int print_tac(const char *path) {
    FILE *in = fopen(path, "r");
    if (!in) {
        error_report_io(ERROR_OTH, path, errno);
        return -1;
    }
    char buffer[4096];
    size_t count;
    int status = 0;
    while ((count = fread(buffer, 1, sizeof buffer, in)) != 0) {
        if (fwrite(buffer, 1, count, stdout) != count) {
            error_report_io(ERROR_OTH, "stdout", errno);
            status = -1;
            break;
        }
    }
    if (ferror(in)) {
        error_report_io(ERROR_OTH, path, errno);
        status = -1;
    }
    fclose(in);
    return status;
}

static int display_output(const char *base, const char *directory, Display display) {
    const char *suffix = display == DISPLAY_TAC ? ".tac" : ".class";
    char *legacy_base = directory ? path_suffix(directory, "/UplProgram") : NULL;
    if (directory && !legacy_base) return -1;
    char *path = path_suffix(directory ? legacy_base : base, suffix);
    free(legacy_base);
    if (!path) return -1;
    int status = display == DISPLAY_TAC ? print_tac(path) : jvm_show_bytecode(path);
    free(path);
    if (status == 0 && fflush(stdout) == EOF) {
        error_report_io(ERROR_OTH, "stdout", errno);
        return -1;
    }
    return status;
}

static int compile_source(const char *path, const char *directory, int quiet, Display display) {
    const char *source = path_basename(path);
    const char *dot = strrchr(source, '.');
    if (!*source || (dot && !strcmp(dot, ".log"))) {
        error_report(ERROR_OTH, 0, 0, "Cannot derive a distinct log path from the input filename");
        return 2;
    }

    char *base = dot ? strndup(path, dot - path) : strdup(path);
    if (!base) {
        error_report(ERROR_OTH, 0, 0, "Out of memory while building an output path");
        return 2;
    }
    char *log = path_suffix(base, ".log");
    SymbolTable symbols = {0};
    TacProgram program = {0};
    int checked = 0, generated = 0;
    int status = 2;
    if (dot == source || (dot && (!strcmp(dot, ".tac") || !strcmp(dot, ".j") || !strcmp(dot, ".class"))))
        error_report(ERROR_OTH, 0, 0, "Source filename is missing a basename or uses an output extension");
    else
        status = analyze_source(path, MODE_COMPILE);

    if (status == 0) {
        semantic_check(ast_root, &symbols);
        checked = 1;
        if (error_count()) status = 1;
        else if (tac_generate(&program, ast_root, &symbols) != 0) status = 2;
        else {
            generated = 1;
            int result = directory ? compile_legacy(directory, &program, &symbols)
                                   : compile_outputs(base, &program, &symbols);
            if (result != 0) status = 2;
        }
    }

    if (!log || compile_log_write(log, source, status,
                                  checked ? &symbols : NULL, generated ? &program : NULL) != 0)
        status = 2;

    if (status == 0) {
        if (display != DISPLAY_NONE) {
            if (display_output(base, directory, display) != 0) status = 2;
        } else if (!quiet) {
            if (directory) printf("Compiled UplProgram to %s\n", directory);
            else printf("Compiled %s\n", path);
        }
    }

    tac_free(&program);
    symbol_table_free(&symbols);
    free(log);
    free(base);
    return status;
}

int main(int argc, char **argv) {
    Mode mode = MODE_COMPILE;
    Display display = DISPLAY_NONE;
    int quiet = 0;
    const char *path = NULL, *directory = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0 && !path && i == argc - 2) {
            path = argv[++i];
        } else if (strcmp(argv[i], "--tokens") == 0 && mode == MODE_COMPILE && !directory) {
            mode = MODE_TOKENS;
        } else if (strcmp(argv[i], "--parse") == 0 && mode == MODE_COMPILE && !directory) {
            mode = MODE_PARSE;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet = 1;
        } else if (strcmp(argv[i], "--tac") == 0 && display == DISPLAY_NONE) {
            display = DISPLAY_TAC;
        } else if ((strcmp(argv[i], "--bytecode") == 0 || strcmp(argv[i], "-bytecode") == 0) &&
                   display == DISPLAY_NONE) {
            display = DISPLAY_BYTECODE;
        } else if (strcmp(argv[i], "--compile") == 0 && mode == MODE_COMPILE && !directory && i + 1 < argc) {
            directory = argv[++i];
        } else if (!path && argv[i][0] != '-') {
            path = argv[i];
        } else {
            goto usage;
        }
    }
    if (!path || (mode != MODE_COMPILE && display != DISPLAY_NONE)) goto usage;
    error_set_file(path);

    int status;
    if (mode == MODE_COMPILE) {
        status = compile_source(path, directory, quiet, display);
    } else {
        status = analyze_source(path, mode);
        if (status == 0) {
            if (mode == MODE_TOKENS) puts("Lexing OK.");
            else {
                if (!quiet) ast_print_tree(ast_root);
                puts("OK: no errors.");
            }
        }
    }

    if (error_count()) printf("Found %d error(s).\n", error_count());
    error_free();
    ast_free(ast_root);
    return status;

usage:
    fprintf(stderr, "Usage: %s [--quiet] [--tac | --bytecode | -bytecode] <file.upl>\n"
                    "       %s --parse [--quiet] <file.upl>\n"
                    "       %s --tokens <file.upl>\n"
                    "       %s --compile <output-dir> [--tac | --bytecode] <file.upl>\n",
            argv[0], argv[0], argv[0], argv[0]);
    return 2;
}
