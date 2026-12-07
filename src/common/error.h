#ifndef ERROR_H
#define ERROR_H

#include <stdio.h>

typedef enum {
    ERROR_LEX, ERROR_SYN, ERROR_AST, ERROR_SEM, ERROR_TAC, ERROR_JVM, ERROR_OTH
} ErrorCode;

void error_set_file(const char *filename);
void error_report(ErrorCode code, int line, int col, const char *message);
void error_report_io(ErrorCode code, const char *path, int reason);
int error_count(void);
void error_write_json(FILE *out);
void error_free(void);

#endif
