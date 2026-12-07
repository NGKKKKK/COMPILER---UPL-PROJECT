#ifndef JVM_H
#define JVM_H

#include "tac.h"

int jvm_write_jasmin(FILE *out, const TacProgram *program, const char *class_name);
int jvm_assemble(const char *directory, const char *assembly, const char *bytecode);
int jvm_show_bytecode(const char *path);

#endif
