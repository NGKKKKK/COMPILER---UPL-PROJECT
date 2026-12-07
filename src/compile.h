#ifndef COMPILE_H
#define COMPILE_H

#include "error.h"
#include "tac.h"

char *path_suffix(const char *base, const char *suffix);
char *path_in_parent(const char *path, const char *name);
const char *path_basename(const char *path);
int close_output(FILE *out, const char *path, ErrorCode code);
int compile_outputs(const char *base, const TacProgram *program, const SymbolTable *symbols);
int compile_legacy(const char *directory, const TacProgram *program, const SymbolTable *symbols);

#endif
