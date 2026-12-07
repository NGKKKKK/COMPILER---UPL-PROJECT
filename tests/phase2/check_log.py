import json
import sys
from pathlib import Path

path, source, status, code, *expected = sys.argv[1:]
with Path(path).open(encoding="utf-8") as file:
    log = json.load(file)

assert set(log) == {"source", "status", "errors", "symbols", "tac"}, log
assert log["source"] == source and log["status"] == status, log

if status == "success":
    assert log["errors"] == [], log
else:
    assert log["errors"], log
    for error in log["errors"]:
        assert set(error) == {"code", "line", "message"}, error
        assert error["code"] == code and error["message"], error
        if code in {"LEX", "SYN", "SEM"}:
            assert type(error["line"]) is int and error["line"] > 0, error
        else:
            assert error["line"] is None, error

if status == "success" or code in {"SEM", "JVM"}:
    symbols = log["symbols"]
    assert isinstance(symbols, list), log
    for symbol in symbols:
        assert set(symbol) == {"id", "name", "type", "scope", "line"}, symbol
    if code == "SEM":
        assert symbols, log
else:
    assert log["symbols"] is None, log

if status == "success" or code == "JVM":
    tac = log["tac"]
    assert isinstance(tac, list), log
    assert all(isinstance(quad, list) and len(quad) == 4 for quad in tac), tac
    if source == "test04_empty_jvm.upl":
        assert log["symbols"] == tac == [], log
else:
    assert log["tac"] is None, log

if expected:
    with Path(expected[0]).open(encoding="utf-8") as file:
        assert log == json.load(file), log
