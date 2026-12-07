#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "compile.h"
#include "jvm.h"

const char *path_basename(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

char *path_suffix(const char *base, const char *suffix) {
    char *path = malloc(strlen(base) + strlen(suffix) + 1);
    if (path) {
        strcpy(path, base);
        strcat(path, suffix);
    } else {
        error_report(ERROR_OTH, 0, 0, "Out of memory while building an output path");
    }
    return path;
}

char *path_in_parent(const char *path, const char *name) {
    size_t parent_length = path_basename(path) - path;
    char *result = malloc(parent_length + strlen(name) + 1);
    if (!result) {
        error_report(ERROR_OTH, 0, 0, "Out of memory while building an output path");
        return NULL;
    }
    memcpy(result, path, parent_length);
    strcpy(result + parent_length, name);
    return result;
}

int close_output(FILE *out, const char *path, ErrorCode code) {
    int write_failed = ferror(out);
    if (fclose(out) != 0) {
        error_report_io(code, path, errno);
        return -1;
    }
    if (write_failed) {
        error_report(code, 0, 0, "Could not write compilation output");
        return -1;
    }
    return 0;
}

static FILE *open_output(const char *path, ErrorCode code) {
    FILE *out = fopen(path, "w");
    if (!out) error_report_io(code, path, errno);
    return out;
}

static int publish(const char *temporary, const char *base, const char *extension, ErrorCode code) {
    char *path = path_suffix(base, extension);
    if (!path) return -1;
    int status = rename(temporary, path);
    if (status != 0) error_report_io(code, path, errno);
    free(path);
    return status;
}

static int emit_tac(const char *temporary, const char *base,
                    const TacProgram *program, const SymbolTable *symbols) {
    FILE *out = open_output(temporary, ERROR_TAC);
    if (!out) return -1;
    tac_write(out, program, symbols);
    if (close_output(out, temporary, ERROR_TAC) != 0) return -1;
    return publish(temporary, base, ".tac", ERROR_TAC);
}

static int emit_jvm(const char *temporary, const char *base, const char *directory,
                    const TacProgram *program) {
    char *assembly = path_suffix(temporary, ".j");
    char *bytecode = path_suffix(temporary, ".class");
    int status = -1;
    if (!assembly || !bytecode) goto done;

    FILE *out = open_output(assembly, ERROR_JVM);
    if (!out) goto done;
    int written = jvm_write_jasmin(out, program, path_basename(base));
    if (close_output(out, assembly, ERROR_JVM) != 0 || written != 0) goto done;

    int assembled = jvm_assemble(directory, assembly, bytecode);
    if (publish(assembly, base, ".j", ERROR_JVM) == 0 && assembled == 0)
        status = publish(bytecode, base, ".class", ERROR_JVM);

done:
    if (assembly) unlink(assembly);
    if (bytecode) unlink(bytecode);
    free(assembly);
    free(bytecode);
    return status;
}

int compile_outputs(const char *base, const TacProgram *program, const SymbolTable *symbols) {
    const char *name = path_basename(base);
    char *directory = path_in_parent(base, ".upl-XXXXXX");
    if (!directory) return -1;
    if (!mkdtemp(directory)) {
        error_report_io(ERROR_TAC, directory, errno);
        free(directory);
        return -1;
    }

    char *temporary = path_suffix(directory, "/");
    char *temporary_base = temporary ? path_suffix(temporary, name) : NULL;
    char *tac = temporary_base ? path_suffix(temporary_base, ".tac") : NULL;
    int status = -1;
    if (tac && emit_tac(tac, base, program, symbols) == 0)
        status = emit_jvm(temporary_base, base, directory, program);
    if (tac) unlink(tac);
    rmdir(directory);
    free(tac);
    free(temporary_base);
    free(temporary);
    free(directory);
    return status;
}

int compile_legacy(const char *directory, const TacProgram *program, const SymbolTable *symbols) {
    if (mkdir(directory, 0777) != 0) {
        error_report_io(ERROR_OTH, directory, errno);
        return -1;
    }
    char *base = path_suffix(directory, "/UplProgram");
    int status = base ? compile_outputs(base, program, symbols) : -1;
    if (status != 0) {
        static const char *const suffixes[] = {".tac", ".j", ".class"};
        for (size_t i = 0; base && i < sizeof suffixes / sizeof *suffixes; i++) {
            char *path = path_suffix(base, suffixes[i]);
            if (path) unlink(path);
            free(path);
        }
        rmdir(directory);
    }
    free(base);
    return status;
}
