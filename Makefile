CC     = gcc
CFLAGS = -Wall -Wextra -g -Isrc -Isrc/common -Isrc/ast -I$(BUILD)
DEPFLAGS = -MMD -MP
BUILD  = build
TARGET = $(BUILD)/upl

SRCS = src/main.c src/compile.c src/compile_log.c src/common/error.c src/common/token_name.c \
       src/ast/ast.c src/ast/ast_print.c src/semantic.c src/tac.c src/jvm.c
OBJS = $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS)) \
       $(BUILD)/parser.tab.o $(BUILD)/lex.yy.o

all: upl.exe

upl.exe: $(TARGET)
	ln -sfn "$(TARGET)" "$@"

-include $(OBJS:.o=.d)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

$(BUILD)/parser.tab.c $(BUILD)/parser.tab.h &: src/parser/upl.y
	@mkdir -p $(BUILD)
	bison -d -v -o $(BUILD)/parser.tab.c $<

$(BUILD)/lex.yy.c: src/lexer/upl.l $(BUILD)/parser.tab.h
	flex -o $@ $<

$(BUILD)/parser.tab.o: $(BUILD)/parser.tab.c
	$(CC) $(CFLAGS) $(DEPFLAGS) -Wno-unused-function -c $< -o $@

$(BUILD)/lex.yy.o: $(BUILD)/lex.yy.c
	$(CC) $(CFLAGS) $(DEPFLAGS) -Wno-unused-function -c $< -o $@

# Các file .c thường cần parser.tab.h (mã token) -> sinh header trước
$(BUILD)/%.o: src/%.c | $(BUILD)/parser.tab.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)
	rm -f upl.exe

test: all
	@bash tests/run_tests.sh

.PHONY: all clean test
