#ifndef COMPILE_LOG_H
#define COMPILE_LOG_H

#include "tac.h"

void json_string(FILE *out, const char *value);
int compile_log_write(const char *path, const char *source, int status,
                      const SymbolTable *symbols, const TacProgram *program);

#endif
