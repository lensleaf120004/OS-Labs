# Lab3 — Multithread Synchronization & /proc Kernel Module
### Spin Lock 實作、平行矩陣乘法、Linux Kernel Module 讀寫 /proc

> **關於本頁**：這份作業的完整專案是助教提供的課程模板（含逐項待完成的 `/*YOUR CODE HERE*/` 區塊與批改用測資），為避免公開完整可編譯的作業解答，這裡以**技術筆記**的形式呈現我的實作邏輯與關鍵程式片段，而非上傳整包可直接編譯繳交的專案。如需驗證完整實作，我可以在面談時另外展示。

## 1. Spin Lock：pthread 內建 vs. 自製（x86 atomic instruction）

**Part 1**：比較兩種方式在多執行緒下保護 critical section 的效果。

- **1-1：`pthread_spin_lock`** — 兩個 thread 各自對共享變數 `a` 執行 10000 次遞增，用 `pthread_spinlock_t` 包住 critical section：

  ```c
  pthread_spin_lock(&lock);
  a = a + 1;
  pthread_spin_unlock(&lock);
  ```

- **1-2：自製 spin lock** — 用內嵌組語搭配 x86 的 `xchgl`（atomic exchange）自己實作 lock/unlock，取代 pthread 的內建版本：

  ```c
  void spin_lock() {
      asm volatile(
          "loop:\n\t"
          "mov $0, %%eax\n\t"
          "xchgl %%eax, %[lock]\n\t"   // 原子交換：把 0 換進 lock，同時把舊值讀進 eax
          "decl %%eax\n\t"
          "js loop\n\t"                // 若舊值是 0（UNLOCK 定義為 1，故 decl 後為負）代表拿不到鎖，重試
          : : [lock] "m" (lock) : "eax", "memory"
      );
  }
  ```

  兩者最終跑出的累加結果都驗證為 `a == 20000`，確認自製版本正確解決了 race condition。

## 2. 平行矩陣乘法

兩個 thread 各自負責矩陣乘法 `k` 維度的一半區間（`[0, N/2)` 與 `[N/2, N)`），並用 spin lock 保護對輸出矩陣 `z[i][j]` 的累加寫入：

```c
for (int i = 0; i < matrix_row_x; i++)
  for (int j = 0; j < matrix_col_y; j++)
    for (int k = 0; k < matrix_row_y / 2; k++) {   // thread A 的區間
      pthread_spin_lock(&lock);
      z[i][j] += x[i][k] * y[k][j];
      pthread_spin_unlock(&lock);
    }
```

> **已知的效能取捨**：目前鎖是包在最內層迴圈，等於每做一次乘加就搶一次鎖，鎖競爭的開銷會抵消一部分平行化的效益。更好的做法是讓每個 thread 先在區域變數累加自己那一半的結果，只在寫回 `z[i][j]` 的那一步才進鎖，把鎖的粒度從「每次乘加」放大到「每個元素寫回一次」。

## 3. Linux Kernel Module：透過 `/proc` 讀寫執行緒資訊

在 `/proc/Mythread_info` 建立一個自訂節點，讓 user space 可以讀寫 process 內各 thread 的資訊。

- **3-1：`proc_read`** — 用 `for_each_thread` 走訪呼叫者所在 thread group 裡的所有執行緒（略過 group leader 本身），把每個 thread 的 PID / TID / Priority / State 格式化寫進 kernel buffer，再用 `copy_to_user` 傳回 user space：

  ```c
  leader_tid = current->tgid;
  for_each_thread(current, thread) {
      if (thread->pid == leader_tid) continue;   // 跳過 main thread
      len += scnprintf(buf + len, BUFSIZE - len,
                        "PID: %d, TID: %d, Priority: %d, State: %ld\n",
                        current->tgid, thread->pid, thread->prio,
                        (long)thread->__state);
  }
  copy_to_user(ubuf, buf, len);
  ```

  並處理了重複讀取時的 EOF（`*offset > 0` 直接回傳 0，避免 `cat` 陷入無限讀取）與 user buffer 長度夾限。

- **3-2：`proc_write`** — 用 `copy_from_user` 接收 user space 寫入的訊息，處理 `echo` 帶進來的尾端換行，並把每個 thread 的訊息、TID、依 `current->utime` 換算出的 CPU time 組成一筆記錄追加進 kernel buffer；緩衝區快滿時做簡單的覆寫重置：

  ```c
  copy_from_user(kmsg, ubuf, msg_len);
  if (kmsg[msg_len - 1] == '\n') kmsg[msg_len - 1] = '\0';   // 去除 echo 帶來的換行
  rec_len = scnprintf(record, sizeof(record),
                       "TID=%d\n%s\nPID: %d, TID: %d, time: %llu\nEND\n",
                       current->pid, kmsg, current->tgid, current->pid,
                       (unsigned long long)(current->utime / 100 / 1000));
  ```

## 驗證方式

- User-space 部分：`gcc` 編譯後直接執行，比對輸出檔案內的累加結果是否等於預期值（`a == 20000`）
- Kernel module 部分：`insmod` 載入模組後，用 `cat /proc/Mythread_info` 與 `echo "msg" > /proc/Mythread_info` 實測讀寫，並以 `dmesg` 確認模組載入/卸載訊息與 `rmmod` 正常完成
