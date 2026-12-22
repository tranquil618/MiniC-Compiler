#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
MINIC_BIN="${1:-$ROOT_DIR/build/minic}"
OUT_BASE="${2:-$ROOT_DIR/output/demo}"

if [[ ! -x "$MINIC_BIN" ]]; then
    echo "[ERROR] 找不到可执行文件: $MINIC_BIN"
    echo "请先构建项目: cmake -S . -B build && cmake --build build --config Debug"
    exit 1
fi

HAS_DOT=0
if command -v dot >/dev/null 2>&1; then
    HAS_DOT=1
fi

rm -rf "$OUT_BASE"
mkdir -p "$OUT_BASE"

section() {
    echo
    echo "============================================================"
    echo "  $1"
    echo "============================================================"
}

section "1. 端到端演示: examples/sum_even.mc (-O2 --dump)"
SUM_OUT="$OUT_BASE/sum_even"
if [[ "$HAS_DOT" -eq 1 ]]; then
    "$MINIC_BIN" "$ROOT_DIR/examples/sum_even.mc" -O2 --dump --svg -o "$SUM_OUT"
else
    "$MINIC_BIN" "$ROOT_DIR/examples/sum_even.mc" -O2 --dump -o "$SUM_OUT"
fi

NFA_STATES=$(grep -c '\[shape=' "$SUM_OUT/nfa.dot" || true)
DFA_STATES=$(grep -c '\[shape=' "$SUM_OUT/dfa.dot" || true)
MIN_DFA_STATES=$(grep -c '\[shape=' "$SUM_OUT/min_dfa.dot" || true)
LR_STATES=$(grep -c '^State ' "$SUM_OUT/lr_items.txt" || true)
echo "[生成器统计] NFA 状态数=$((NFA_STATES - 1)), DFA 状态数=$((DFA_STATES - 1)), 最小化 DFA 状态数=$((MIN_DFA_STATES - 1)), LR(1) 状态数=$LR_STATES"
if [[ "$HAS_DOT" -eq 1 ]]; then
    echo "[可视化] 已调用 Graphviz 生成 ast.svg / nfa.svg / dfa.svg / min_dfa.svg"
else
    echo "[提示] 未检测到 Graphviz (dot)，已生成 .dot 文件；安装 graphviz 后重跑即可自动导出 .svg"
fi

echo
echo "--- tokens.txt (前 10 行) ---"
head -n 10 "$SUM_OUT/tokens.txt"
echo
echo "--- output.ll (前 20 行) ---"
head -n 20 "$SUM_OUT/output.ll"
echo
echo "--- 运行原生可执行文件 sum_even (输入: 10, 期望输出: 30) ---"
RESULT_SUM="$(printf '10\n' | "$SUM_OUT/program")"
echo "实际输出: $RESULT_SUM"
[[ "$RESULT_SUM" == "30" ]]

section "2. 端到端演示: examples/abs_diff.mc (-O0)"
ABS_OUT="$OUT_BASE/abs_diff"
"$MINIC_BIN" "$ROOT_DIR/examples/abs_diff.mc" -O0 -o "$ABS_OUT"
RESULT_ABS1="$(printf '3 10\n' | "$ABS_OUT/program")"
RESULT_ABS2="$(printf '10 3\n' | "$ABS_OUT/program")"
echo "输入 '3 10' -> 输出: $RESULT_ABS1 (期望: 7)"
echo "输入 '10 3' -> 输出: $RESULT_ABS2 (期望: 7)"
[[ "$RESULT_ABS1" == "7" && "$RESULT_ABS2" == "7" ]]

section "3. 四类错误处理演示 (词法 / 语法 / 语义 / 运行时)"
ERR_DIR="$OUT_BASE/errors"
mkdir -p "$ERR_DIR"

printf 'int a = @;\n' > "$ERR_DIR/lex_err.mc"
echo "[3.1 词法错误] 源码: int a = @;"
if "$MINIC_BIN" "$ERR_DIR/lex_err.mc" -o "$ERR_DIR/lex_out"; then
    echo "[ERROR] 预期词法报错但意外成功"; exit 1
fi

printf 'int a = 1 < 2 < 3;\n' > "$ERR_DIR/parse_err.mc"
echo "[3.2 语法错误] 源码: int a = 1 < 2 < 3;"
if "$MINIC_BIN" "$ERR_DIR/parse_err.mc" -o "$ERR_DIR/parse_out"; then
    echo "[ERROR] 预期语法报错但意外成功"; exit 1
fi

printf 'a = 10;\n' > "$ERR_DIR/sem_err.mc"
echo "[3.3 语义错误] 源码: a = 10;"
if "$MINIC_BIN" "$ERR_DIR/sem_err.mc" -o "$ERR_DIR/sem_out"; then
    echo "[ERROR] 预期语义报错但意外成功"; exit 1
fi

printf 'int a = 10;\nint b = 0;\nwrite(a / b);\n' > "$ERR_DIR/div_zero.mc"
echo "[3.4 运行时除零保护] 源码: int a = 10; int b = 0; write(a / b);"
"$MINIC_BIN" "$ERR_DIR/div_zero.mc" -O2 -o "$ERR_DIR/div_out"
if "$ERR_DIR/div_out/program"; then
    echo "[ERROR] 预期运行时除零终止但意外返回 0"; exit 1
else
    echo "运行时正确捕获除零并以非零退出码终止。"
fi

section "演示全部完成！输出产物目录: $OUT_BASE"
