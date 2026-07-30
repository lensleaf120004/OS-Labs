# Lab2 — Mini Shell
### fork/exec、pipe、I/O 重導向、內建指令

一個支援管線、重導向與內建指令的簡易 shell，重現 Unix shell 的核心行為。

> 課程作業提供 `command.h` 中的資料結構定義與整體檔案骨架；`redirection`、`spawn_proc`、`fork_cmd_node` 與所有內建指令（`cd`/`pwd`/`echo`/`record` 等）的實作為我完成。

## 功能

- **外部指令執行**：`fork()` + `execvp()`，parent process 用 `waitpid` 等待 child 結束
- **管線（`|`）**：依指令數量建立對應數量的 `pipe()`，每個 process 執行完後正確關閉自己不需要的那一端 fd，避免管線卡死或 fd 洩漏
- **輸入輸出重導向（`<`、`>`）**：用 `dup2` 把 `stdin`/`stdout` 導向指定檔案；執行內建指令時同樣支援重導向，執行完會把 shell 原本的 stdin/stdout `dup` 回來，不影響後續指令
- **內建指令**：`help`、`cd`、`pwd`、`echo`（含 `-n` 選項）、`exit`、`record`（指令歷史，`MAX_RECORD_NUM` 筆循環緩衝）

## 建置與執行

```bash
make
./my_shell
```

範例：

```
>>> $ echo hello | wc -c
>>> $ ls > out.txt
>>> $ cat < out.txt
>>> $ record
```

## 檔案結構

```
my_shell.c          ← main：初始化歷史紀錄、啟動 shell()
src/shell.c          ← 核心迴圈、redirection、spawn_proc、fork_cmd_node
src/builtin.c        ← 內建指令實作與指令表
src/command.c        ← 指令字串解析（read_line / split_line）
include/*.h          ← 對應標頭檔與資料結構定義
makefile
```
