#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <ctype.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "jvm.h"
#include "compile.h"

extern char **environ;

static int slot(const TacProgram *program, TacOperand operand) {
    /* Slot 0 là tham số String[] của main. */
    return 1 + operand.value + (operand.kind == TAC_TEMPORARY ? program->variable_count : 0);
}

static int load(FILE *out, const TacProgram *program, TacOperand operand) {
    if (operand.kind != TAC_CONSTANT) {
        int index = slot(program, operand);
        fprintf(out, "  iload %d\n", index);
        return index < 256 ? 2 : 4;
    }
    if (operand.value <= 5) {
        fprintf(out, "  iconst_%d\n", operand.value);
        return 1;
    }
    if (operand.value <= 127) {
        fprintf(out, "  bipush %d\n", operand.value);
        return 2;
    }
    if (operand.value <= 32767) {
        fprintf(out, "  sipush %d\n", operand.value);
        return 3;
    }
    fprintf(out, "  ldc_w %d\n", operand.value);
    return 3;
}

static int store(FILE *out, const TacProgram *program, TacOperand operand) {
    int index = slot(program, operand);
    fprintf(out, "  istore %d\n", index);
    return index < 256 ? 2 : 4;
}

/* Mỗi bộ bốn bắt đầu và kết thúc với stack rỗng. Giá trị trả về là
   cận trên số byte JVM của những lệnh vừa ghi. */
static int write_quad(FILE *out, const TacProgram *program, const Quad *q, int index) {
    int bytes;
    switch (q->op) {
        case TAC_COPY:
            bytes = load(out, program, q->arg1);
            return bytes + store(out, program, q->result);
        case TAC_ADD:
        case TAC_MUL:
            bytes = load(out, program, q->arg1);
            bytes += load(out, program, q->arg2);
            fputs(q->op == TAC_ADD ? "  iadd\n" : "  imul\n", out);
            return bytes + 1 + store(out, program, q->result);
        case TAC_GT:
        case TAC_GE:
        case TAC_EQ: {
            static const char *const branch[] = {
                [TAC_GT] = "if_icmpgt", [TAC_GE] = "if_icmpge", [TAC_EQ] = "if_icmpeq",
            };
            bytes = load(out, program, q->arg1);
            bytes += load(out, program, q->arg2);
            fprintf(out, "  %s C%dTrue\n"
                         "  iconst_0\n"
                         "  goto C%dEnd\n"
                         "C%dTrue:\n"
                         "  iconst_1\n"
                         "C%dEnd:\n",
                    branch[q->op], index, index, index, index);
            return bytes + 8 + store(out, program, q->result);
        }
        case TAC_LABEL:
            fprintf(out, "L%d:\n", q->result.value);
            return 0;
        case TAC_GOTO:
            fprintf(out, "  goto_w L%d\n", q->result.value);
            return 5;
        case TAC_IF_TRUE:
        case TAC_IF_FALSE:
            bytes = load(out, program, q->arg1);
            /* Nhánh có điều kiện chỉ nhảy gần. goto_w đi tới nhãn TAC. */
            fprintf(out, "  %s B%dNext\n"
                         "  goto_w L%d\n"
                         "B%dNext:\n",
                    q->op == TAC_IF_TRUE ? "ifeq" : "ifne", index, q->result.value, index);
            return bytes + 8;
        case TAC_PRINT:
            fputs("  getstatic java/lang/System/out Ljava/io/PrintStream;\n", out);
            bytes = load(out, program, q->arg1);
            fprintf(out, "  invokevirtual java/io/PrintStream/println(%c)V\n",
                    q->arg1.type == TYPE_BOOL ? 'Z' : 'I');
            return bytes + 6;
    }
    abort();
}

int jvm_write_jasmin(FILE *out, const TacProgram *program, const char *class_name) {
    for (const unsigned char *c = (const unsigned char *)class_name; *c; c++) {
        if (!isalpha(*c) && *c != '_' && *c != '$' &&
            !(c != (const unsigned char *)class_name && isdigit(*c))) {
            error_report(ERROR_JVM, 0, 0,
                         "Source basename must match [A-Za-z_$][A-Za-z0-9_$]* for JVM code generation");
            return -1;
        }
    }

    if (program->variable_count > 65534 - program->temporary_count) {
        error_report(ERROR_JVM, 0, 0, "JVM local variable limit exceeded");
        return -1;
    }

    fprintf(out, ".class public %s\n", class_name);
    fputs(".super java/lang/Object\n\n"
          ".method public static main([Ljava/lang/String;)V\n"
          "  .limit stack 2\n", out);
    fprintf(out, "  .limit locals %d\n", 1 + program->variable_count + program->temporary_count);
    int code_bytes = 1;   /* return */
    for (int i = 0; i < program->count; i++) {
        code_bytes += write_quad(out, program, &program->quads[i], i);
        if (code_bytes > 65535) {
            error_report(ERROR_JVM, 0, 0, "JVM main method exceeds 65535 bytes");
            return -1;
        }
    }
    fputs("  return\n"
          ".end method\n", out);
    return 0;
}

static int wait_for_child(pid_t child, int *status, ErrorCode code) {
    pid_t result;
    do {
        result = waitpid(child, status, 0);
    } while (result < 0 && errno == EINTR);
    if (result < 0) {
        error_report_io(code, "waitpid", errno);
        return -1;
    }
    return 0;
}

int jvm_assemble(const char *directory, const char *assembly, const char *bytecode) {
    pid_t child = fork();
    if (child < 0) {
        error_report_io(ERROR_JVM, "fork", errno);
        return -1;
    }
    if (child == 0) {
        execlp("jasmin", "jasmin", "-d", directory, assembly, (char *)NULL);
        perror("jasmin");
        _exit(127);
    }

    int status;
    if (wait_for_child(child, &status, ERROR_JVM) != 0) return -1;

    /* Một số phiên bản Jasmin trả 0 ngay cả khi assembly lỗi. */
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        static const unsigned char magic[] = {0xca, 0xfe, 0xba, 0xbe};
        unsigned char header[sizeof magic];
        int fd = open(bytecode, O_RDONLY);
        if (fd >= 0) {
            ssize_t count = read(fd, header, sizeof header);
            close(fd);
            if (count == (ssize_t)sizeof header && memcmp(header, magic, sizeof magic) == 0)
                return 0;
        }
    }
    const char *message = "Jasmin did not generate the expected class file";
    if (WIFEXITED(status) && WEXITSTATUS(status) == 127)
        message = "Could not execute Jasmin; check that it is available in PATH";
    error_report(ERROR_JVM, 0, 0, message);
    return -1;
}

static int show_class_hex(const char *path) {
    FILE *in = fopen(path, "rb");
    if (!in) {
        error_report_io(ERROR_OTH, path, errno);
        return -1;
    }
    unsigned char bytes[16];
    size_t count, offset = 0;
    do {
        count = fread(bytes, 1, sizeof bytes, in);
        if (count == 0) break;
        printf("%08zx:", offset);
        for (size_t i = 0; i < count; i++) printf(" %02x", (unsigned)bytes[i]);
        putchar('\n');
        offset += count;
    } while (!ferror(stdout));

    int status = 0;
    if (ferror(in)) {
        error_report_io(ERROR_OTH, path, errno);
        status = -1;
    } else if (ferror(stdout)) {
        error_report_io(ERROR_OTH, "stdout", errno);
        status = -1;
    }
    fclose(in);
    return status;
}

int jvm_show_bytecode(const char *path) {
    char *argument = path_suffix(*path == '/' ? "" : "./", path);
    if (!argument) return -1;
    char *argv[] = {"javap", "-c", argument, NULL};
    pid_t child;
    int result = posix_spawnp(&child, "javap", NULL, NULL, argv, environ);
    free(argument);
    if (result == ENOENT) return show_class_hex(path);
    if (result != 0) {
        error_report_io(ERROR_OTH, "javap", result);
        return -1;
    }

    int status;
    if (wait_for_child(child, &status, ERROR_OTH) != 0) return -1;
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return 0;
    error_report(ERROR_OTH, 0, 0, "javap could not display the class file");
    return -1;
}
