# UPL Compiler

Trình biên dịch **UPL** dùng **Flex** và **Bison** để phân tích từ vựng, cú pháp
và dựng AST. Giai đoạn 2 kiểm tra ngữ nghĩa, sinh mã ba địa chỉ (TAC) và
dịch TAC sang bytecode JVM qua **Jasmin**.

Nhóm thực hiện:

| MSSV     | Họ tên           |
| -------- | ---------------- |
| 24021485 | Lã Việt Hoàng    |
| 24021533 | Nguyễn Đức Khiêm |

## Mục lục

1. [Tính năng](#1-tính-năng)
2. [Yêu cầu cài đặt](#2-yêu-cầu-cài-đặt)
3. [Biên dịch và chạy chương trình UPL](#3-biên-dịch-và-chạy-chương-trình-upl)
4. [Ngôn ngữ UPL](#4-ngôn-ngữ-upl)
5. [Kiến trúc](#5-kiến-trúc)
6. [Phân chia nhiệm vụ lexer và parser](#6-phân-chia-nhiệm-vụ-lexer-và-parser)
7. [Xử lý lỗi](#7-xử-lý-lỗi)
8. [AST](#8-ast)
9. [Kiểm thử](#9-kiểm-thử)
10. [Cấu trúc thư mục](#10-cấu-trúc-thư-mục)
11. [Biên dịch và chạy trên JVM](#11-biên-dịch-và-chạy-trên-jvm)

---

## 1. Tính năng

- **Lexer** (Flex): nhận dạng từ khóa, định danh, hằng số, toán tử; bỏ qua khoảng
  trắng và comment kiểu Java (`//` và `/* ... */`); theo dõi vị trí dòng/cột.
- **Parser** (Bison): kiểm tra chương trình theo văn phạm phi ngữ cảnh của UPL,
  dựng AST, **báo được nhiều lỗi trong một lần chạy** nhờ phục hồi lỗi.
- **AST**: định nghĩa node, hàm tạo, in cây và giải phóng bộ nhớ.
- **Biên dịch JVM**: kiểm tra phạm vi và kiểu, xuất TAC, sinh Jasmin và lắp ráp lớp JVM.
- **Báo lỗi tập trung**: mọi lỗi đều đi qua một chỗ, định dạng thống nhất
  `file:dòng:cột: loại lỗi: mô tả`, trong đó:
  - `file`: đường dẫn file UPL đang phân tích.
  - `dòng`: số thứ tự dòng chứa lỗi trong file, **đếm từ 1**.
  - `cột`: vị trí ký tự đầu tiên của token gây lỗi trên dòng đó, **đếm từ 1**
    (mỗi ký tự, kể cả dấu cách và tab, tính là 1 cột).
  - `loại lỗi`: `lexical error` (lỗi từ vựng, do lexer) hoặc `syntax error`
    (lỗi cú pháp, do parser) hoặc `semantic error` (lỗi ngữ nghĩa).
  - `mô tả`: nội dung lỗi, ví dụ `unexpected character '@'`.

  Ví dụ `prog.upl:4:9: lexical error: unexpected character '@'` nghĩa là lỗi ở
  dòng 4, cột 9 của file `prog.upl`.

## 2. Yêu cầu cài đặt

`gcc`, GNU Make 4.3 trở lên, `flex`, `bison`. Cần `java` và `jasmin`
trong `PATH` để biên dịch và chạy lớp JVM. Bộ kiểm thử dùng thêm `python3` để đọc log JSON.

Ubuntu / WSL:

```bash
sudo apt update
sudo apt install gcc make flex bison default-jre-headless jasmin-sable python3
```

## 3. Biên dịch và chạy chương trình UPL

Compiler của dự án viết bằng **C**. Sau khi chạy `make`, tệp thực thi
`upl.exe` nhận một tệp nguồn theo cú pháp `<compiler> <input_file>`.
Dự án dùng dạng `upl.exe test01.upl` dành cho C/C++ trong đề bài.
Trên Ubuntu/WSL, `upl.exe` gọi compiler Linux được tạo bởi `make`.
Dạng `java -jar upl.jar test01.upl` dành cho compiler viết bằng Java.

### Biên dịch tệp nguồn

Từ thư mục gốc của dự án, thêm repo vào `PATH` của phiên terminal hiện tại
để gọi `upl.exe`, rồi biên dịch trực tiếp tệp nguồn trong bộ kiểm thử.

```bash
make
export PATH="$PWD:$PATH"
upl.exe tests/phase2/semantic/valid/test01_types_semantic.upl
```

Khi biên dịch thành công, compiler tạo bốn tệp cạnh nguồn trong
`tests/phase2/semantic/valid/`.
Chúng có cùng tên gốc `test01_types_semantic` và mang đuôi `.tac`, `.j`,
`.class` và `.log`.

### Chạy chương trình đã biên dịch

Sao chép tệp `.class` đã sinh vào `build/` rồi chạy lớp từ thư mục đó.

```bash
cp tests/phase2/semantic/valid/test01_types_semantic.class build/
java -cp build test01_types_semantic
```

Lệnh này chạy lớp JVM vừa sinh và in `true`. Đối số sau `-cp` là thư mục
chứa tệp `.class`. Đối số cuối là tên lớp, tức tên gốc của tệp nguồn.
Ví dụ, nếu `test01.class` nằm trong thư mục hiện tại, chạy
`java -cp . test01`. Tên lớp cần khớp `[A-Za-z_$][A-Za-z0-9_$]*` và được
Jasmin chấp nhận.

### Xem đầu ra và các tùy chọn

```bash
cat tests/phase2/semantic/valid/test01_types_semantic.tac
cat tests/phase2/semantic/valid/test01_types_semantic.log
```

Dùng `make test` để chạy bộ kiểm thử và `make clean` để xóa thư mục `build/`.

| Cách chạy | Tác dụng |
| --- | --- |
| `upl.exe file.upl` | Biên dịch đầy đủ và ghi đầu ra cạnh nguồn |
| `upl.exe --tac file.upl` | Biên dịch đầy đủ rồi in nội dung tệp `.tac` |
| `upl.exe --bytecode file.upl` hoặc `upl.exe -bytecode file.upl` | Biên dịch đầy đủ rồi hiển thị bytecode trong tệp `.class` |
| `upl.exe --quiet file.upl` | Biên dịch đầy đủ và tắt thông báo thành công |
| `upl.exe --parse file.upl` | Kiểm tra từ vựng, cú pháp và in AST |
| `upl.exe --parse --quiet file.upl` | Kiểm tra từ vựng, cú pháp và in trạng thái |
| `upl.exe --tokens file.upl` | In dòng, cột, tên và lexeme của từng token |
| `upl.exe --compile <thư-mục-mới> file.upl` | Chế độ cũ, sinh `UplProgram.{tac,j,class}` trong thư mục chỉ định và ghi log cạnh nguồn |

Hai cờ hiển thị vẫn tạo đủ bốn tệp đầu ra theo tên nguồn. Chế độ bytecode dùng
`javap -c` nếu công cụ của JDK có trong `PATH`. Khi chỉ cài JRE, compiler in các byte
của tệp `.class` ở dạng hex.

Mã thoát `0` là thành công, `1` là lỗi từ vựng, cú pháp hoặc ngữ nghĩa, và
`2` là lỗi sử dụng, truy cập tệp hay sinh mã. Chạy `echo $?` ngay sau lệnh
để xem mã thoát.

## 4. Ngôn ngữ UPL

Ví dụ một chương trình UPL:

```
begin
  int x = 1;
  bool a;                      // comment một dòng
  /* comment
     nhiều dòng */
  if (x >= 1) then {
    print(x);
  } else {
    x = x + 1;
  }
  do {
    x = x * 2;
  } while (x > 10);
  for (int i = 0; i > 5; i = i + 1) {
    print(i);
  }
end
```

**Đặc điểm (theo đề bài)**:

- Chương trình bắt đầu bằng `begin`, kết thúc bằng `end`.
- Hai kiểu dữ liệu: `int` và `bool`. Biến có thể khởi tạo ngay khi khai báo.
- Định danh `id`: bắt đầu bằng chữ cái, nếu có chữ số thì chỉ nằm ở cuối
  (`[A-Za-z]+[0-9]*`).
- Phép so sánh: `>`, `>=`, `==`. Phép toán số học: `+`, `*` (`*` ưu tiên hơn `+`),
  dùng `( )` để đổi thứ tự tính.
- Câu lệnh: khai báo, gán, `print(expr)`, `if ... then`, `if ... then ... else`,
  `do ... while`, `for`.

**Các giả định thiết kế**:

- So sánh không có tính kết hợp. Ví dụ: `a > b > c` là lỗi cú pháp.
- Mỗi khối có phạm vi riêng. Khai báo trong phần khởi tạo của `for` có hiệu lực
  đến hết vòng lặp. Điều kiện `do ... while` nằm ngoài phạm vi khối thân.
- Biến khai báo thiếu biểu thức khởi tạo nhận `0` với `int` hoặc `false` với `bool`.
  Biến mới chỉ có hiệu lực sau khi kiểm tra biểu thức khởi tạo.

Văn phạm đầy đủ (37 luật sinh) - bản .PDF nằm trong `docs/main.pdf`.

## 5. Kiến trúc

```
 file .upl ──► LEXER (upl.l) ──► dãy token ──► PARSER (upl.y) ──► AST ──► in cây
                  │                                │
                  └──────────► error_report() ◄────┘
                              (src/common/error.c)
```

- Parser gọi `yylex()` của lexer để lấy token từng cái một.
- Mã token (`T_BEGIN`, `T_ID`, ...) do Bison sinh ra trong `build/parser.tab.h`,
  lexer và `token_name.c` đều `#include` file này.
- Khi parser khớp một luật, đoạn mã trong `{ ... }` gọi hàm trong `ast.c` để tạo
  node; gốc cây lưu ở biến toàn cục `ast_root`, `main.c` đọc sau khi `yyparse` xong.

## 6. Phân chia nhiệm vụ lexer và parser

**Lexer** chỉ cắt chuỗi ký tự thành token theo luật khớp dài nhất:

```
id  = [A-Za-z]+[0-9]*
num = [0-9]+
```

Lexer **không** kiểm tra "định danh có đúng dạng hay không". Các chuỗi sai dạng
bị tách tự nhiên thành nhiều token liền nhau:

| Chuỗi   | Lexer trả về           |
| ------- | ---------------------- |
| `1abc`  | `T_NUM(1)` `T_ID(abc)` |
| `a1b`   | `T_ID(a1)` `T_ID(b)`   |
| `ab1cc` | `T_ID(ab1)` `T_ID(cc)` |

**Parser** nhận dãy token và đối chiếu với văn phạm. Hai id (hoặc số rồi id) đứng
liền nhau không khớp luật nào, nên parser báo **lỗi cú pháp**. Đây là cách các
định danh sai dạng được phát hiện.

## 7. Xử lý lỗi

**Lỗi từ vựng** (do lexer, `lexical error`):

- ký tự ngoài bảng chữ cái của UPL (`@`, `#`, `_`, `<`, ...),
- hằng số vượt miền `int`,
- comment `/* ... */` không đóng.

Lexer báo lỗi rồi đọc tiếp.

**Lỗi cú pháp** (do parser, `syntax error`): mọi dãy token sai văn phạm, gồm cả
định danh sai dạng. Parser phục hồi bằng token `error` của Bison:

- ở mức câu lệnh: bỏ token cho đến dấu `;`,
- ở điều kiện `if`: bỏ token cho đến dấu `)`.

Nhờ vậy một lần chạy báo được nhiều lỗi. Nếu có lỗi thì **không in AST**.

Ví dụ: chạy `upl.exe --parse tests/phase1/parser/errors/14_identifier_errors_parser.upl` (các định danh `1abc`,
`a1b`, `ab1cc` đều sai dạng) cho kết quả thực tế:

```
tests/phase1/parser/errors/14_identifier_errors_parser.upl:3:7: syntax error: unexpected T_NUM, expecting T_ID
tests/phase1/parser/errors/14_identifier_errors_parser.upl:4:9: syntax error: unexpected T_ID, expecting ';' or '='
tests/phase1/parser/errors/14_identifier_errors_parser.upl:6:11: syntax error: unexpected T_ID, expecting '>=' or '==' or ';' or '>' or '+' or '*'
Found 3 error(s).
```

Cách đọc `file:dòng:cột`: ví dụ `3:7` là dòng 3, cột 7 (đếm từ 1) của token mà parser
gặp lúc phát hiện lỗi. Ở dòng 3, `1abc` bị lexer tách thành `T_NUM(1) T_ID(abc)`; parser
đang chờ tên biến sau `int` nhưng gặp số `1` nên báo lỗi tại cột 7.

**Lỗi ngữ nghĩa** (khi biên dịch, `semantic error`) được báo kèm dòng,
cột và nguyên nhân. Trình biên dịch tiếp tục kiểm tra các câu lệnh còn lại và
chỉ sinh TAC và lớp JVM khi mã nguồn qua cả ba pha kiểm tra.

## 8. AST

Với chương trình:

```
begin
  int y = x + 1;
end
```

`upl.exe --parse file.upl` in cây:

```
Program @1:1
  Decl int y @2:3
    BinOp(+) @2:13
      Id x @2:11
      IntLit 1 @2:15
```

`@dòng:cột` là vị trí trong mã nguồn. Các loại node (xem `src/ast/ast.h`):

| Nhóm      | Node                                                                  |
| --------- | --------------------------------------------------------------------- |
| Câu lệnh  | `Program`, `Block`, `Decl`, `Assign`, `Print`, `If`, `DoWhile`, `For` |
| Biểu thức | `BinOp` (`+ * > >= ==`), `Id`, `IntLit`, `BoolLit`                    |

## 9. Kiểm thử

```bash
make test
```

| Thư mục | Hậu tố tệp test | Kiểm tra |
| --- | --- | --- |
| `tests/phase1/lexer/valid/` | `_lexer.upl` | Lexer và dãy token trong `.tokens` nếu có |
| `tests/phase1/lexer/errors/` | `_lexer.upl` | Mã thoát và số lỗi trong `// EXPECT: N` |
| `tests/phase1/parser/valid/` | `_parser.upl` | Kết quả phân tích cú pháp |
| `tests/phase1/parser/errors/` | `_parser.upl` | Mã thoát và số lỗi trong `// EXPECT: N` |
| `tests/phase2/semantic/valid/` | `_semantic.upl` | Biên dịch thành công, bảng ký hiệu và liên kết biến trong TAC khớp tệp `.json` |
| `tests/phase2/semantic/errors/` | `_semantic.upl` | Chẩn đoán `.err`, bảng ký hiệu còn giữ được và log lỗi |
| `tests/phase2/jvm/` | `_jvm.upl` | Tên lớp, xác minh bytecode, kết quả `.out` và log JSON |

Các ca biên dịch chạy trên bản sao trong thư mục tạm. Tệp đối chiếu giữ cùng
tên gốc với mã nguồn. Kết quả cuối in số ca đạt và số ca lỗi.

## 10. Cấu trúc thư mục

| Đường dẫn          | Nội dung                                                                               |
| ------------------ | -------------------------------------------------------------------------------------- |
| `docs/`            | Báo cáo văn phạm BTL01 (`main.pdf`) và báo cáo triển khai BTL02 (`main_part_2.tex`) |
| `src/lexer/upl.l`  | Luật Flex: token, bỏ comment, lỗi từ vựng, theo dõi dòng/cột                           |
| `src/parser/upl.y` | Luật Bison: văn phạm, dựng AST, phục hồi lỗi                                           |
| `src/ast/`         | `ast.h` (định nghĩa node), `ast.c` (tạo/giải phóng), `ast_print.c` (in cây)            |
| `src/common/`      | `location.h` (vị trí), `error.c/.h` (báo lỗi tập trung), `token_name.c/.h` (tên token) |
| `src/main.c`       | Xử lý dòng lệnh và điều phối các pha                                                  |
| `src/semantic.c`   | Bảng ký hiệu và kiểm tra ngữ nghĩa                                                     |
| `src/tac.c`        | Sinh và xuất TAC                                                                      |
| `src/compile.c`, `src/compile_log.c` | Xuất tệp theo tên nguồn và ghi log JSON |
| `src/jvm.c`        | Dịch TAC sang Jasmin và gọi trình lắp ráp lớp JVM                                      |
| `tests/`           | `phase1/`, `phase2/`, `run_tests.sh`           |
| `build/`           | File sinh ra khi build (không đưa vào git)                                             |

## 11. Biên dịch và chạy trên JVM

Chạy một ca JVM từ bộ kiểm thử:

```bash
make
export PATH="$PWD:$PATH"
upl.exe tests/phase2/jvm/test01_control_flow_jvm.upl
cp tests/phase2/jvm/test01_control_flow_jvm.class build/
java -Xverify:all -cp build test01_control_flow_jvm
```

Chương trình in hai dòng `26` và `true`.

### Log JSON

Mỗi lần biên dịch ghi tệp `.log` UTF-8 khi có thể. Log có năm trường
`source` (tên tệp nguồn), `status` (`success` hoặc `failed`),
`errors`, `symbols` và `tac`. Mỗi lỗi có `code`, `line` và `message`.
`line` đếm từ 1 và nhận `null` khi lỗi không có vị trí nguồn.

| Mã | Pha |
| --- | --- |
| `LEX` | Phân tích từ vựng |
| `SYN` | Phân tích cú pháp |
| `AST` | Dựng cây cú pháp |
| `SEM` | Kiểm tra ngữ nghĩa |
| `TAC` | Sinh mã trung gian |
| `JVM` | Sinh Jasmin và bytecode JVM |
| `OTH` | Lỗi khác, ví dụ không mở được tệp nguồn |

Mỗi bộ bốn TAC có dạng `[op, arg1, arg2, result]`. Pha chưa sinh được kết
quả dùng `null`, còn kết quả hợp lệ nhưng rỗng dùng `[]`. Lỗi ngữ nghĩa
vẫn giữ bảng ký hiệu thu được. Khi Jasmin lắp ráp thất bại, tệp TAC và mã
Jasmin đã sinh thành công vẫn được ghi ra. Mỗi tệp đầu ra đã sinh sẽ thay thế
tệp cùng tên từ lần biên dịch trước.
