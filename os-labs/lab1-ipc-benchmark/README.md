# Lab1 — Inter-Process Communication Benchmark
### Message Queue (System V) vs Shared Memory (POSIX) + 命名 Semaphore 同步

一組 `sender` / `receiver` 程式，可在**兩種 IPC 機制**之間切換，並各自量測「通訊本體」的實際耗時，藉此比較兩者的效能差異。

> 課程作業提供 `sender.h` / `receiver.h` 中的 `mailbox_t`／`message_t` 資料結構與函式簽名作為模板；`send()` / `receive()` 的實作、同步機制設計、計時邏輯與收尾清理均為我完成。

## 功能

- **雙模式切換**：執行參數 `1` 走 System V message queue（`msgget`/`msgsnd`/`msgrcv`），`2` 走 POSIX shared memory（`shm_open`/`mmap`/`strcpy`）
- **嚴格交替同步**：用兩個具名 semaphore `/sender_sem`、`/receiver_sem` 讓 sender／receiver 輪流動作，並在啟動時做 `normalize_sems()` 把殘留的 semaphore 值歸零，避免上一次執行的殘留狀態影響這一次
- **只量測通訊本體**：用 `clock_gettime(CLOCK_MONOTONIC)` 把 `msgsnd`/`msgrcv`/`strcpy` 這幾行本身包起來計時，刻意排除掉 `sem_wait` 等待喚醒所花的時間，才能真的比較兩種 IPC 機制的傳輸效率而非排程延遲
- **資源清理**：結束時做 `shm_unlink`、`sem_unlink`、`msgctl(..., IPC_RMID, ...)`，不會在系統留下殘留的 IPC 物件

## 建置與執行

```bash
make
./sender 1 input.txt   # terminal A：Message Passing 模式
./receiver 1           # terminal B

./sender 2 input.txt   # 或改用 Shared Memory 模式
./receiver 2
```

sender 讀取 `input.txt` 逐行發送，最後送出 `exit` 結束通訊；兩端結束時都會印出總通訊耗時（秒）。

## 檔案

| 檔案 | 說明 |
|---|---|
| `sender.c` / `sender.h` | 發送端：IPC 初始化、逐行讀檔送出、同步與計時 |
| `receiver.c` / `receiver.h` | 接收端：IPC 初始化、接收迴圈、同步與計時、資源釋放 |
| `makefile` | `make` 產生 `sender`、`receiver` 兩個執行檔 |
| `input.txt` | 測試用輸入訊息 |
