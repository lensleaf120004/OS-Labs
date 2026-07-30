# os-labs

國立成功大學《作業系統》課程實作紀錄，涵蓋行程間通訊、shell 設計、多執行緒同步，以及 Linux Kernel Module 與檔案系統開發。每個資料夾各自獨立、可單獨閱讀。

| 資料夾 | 主題 | 涵蓋內容 |
|---|---|---|
| [`lab1-ipc-benchmark`](./lab1-ipc-benchmark) | 行程間通訊 | System V Message Queue vs. POSIX Shared Memory，具名 semaphore 同步，通訊耗時量測 |
| [`lab2-mini-shell`](./lab2-mini-shell) | Shell 設計 | `fork`/`execvp`、`pipe` 管線、I/O 重導向（`dup2`）、內建指令 |
| [`lab3-sync-and-proc`](./lab3-sync-and-proc) | 多執行緒同步 / Kernel Module | `pthread` spin lock、x86 `xchgl` 原子指令自製 spin lock、平行矩陣乘法、`/proc` 虛擬檔案系統讀寫 |
| [`lab4-vfs-filesystem`](./lab4-vfs-filesystem) | Linux VFS | 自製檔案系統 osfs 的 `osfs_create`（inode 配置、dentry 綁定）與 `osfs_write`（資料區塊配置、寫入、metadata 更新） |

## 說明

- `lab1`、`lab2` 為完整的使用者空間（user-space）程式，可直接 `make` 編譯執行，原始碼皆為本人實作。
- `lab3`、`lab4` 因涉及課程提供的批改用模板（含逐項待完成區塊與測資），為避免公開完整可編譯的作業解答，改以**技術筆記**形式整理實作邏輯與關鍵程式片段，詳見各資料夾內的 README。

## 開發環境

Ubuntu (Linux)、gcc、Linux Kernel Module 開發工具鏈（`insmod`/`mount`/`dmesg`）。
