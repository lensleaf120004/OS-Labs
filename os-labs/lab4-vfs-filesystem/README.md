# Lab4 — Custom Filesystem on Linux VFS (osfs)
### `osfs_create` 與 `osfs_write` 實作

> **關於本頁**：完整專案是助教提供的課程模板（含 `Makefile`、既有的 `osfs_lookup`／`osfs_iterate`／inode 配置等骨架），為避免公開完整可編譯的作業解答，這裡以**技術筆記**呈現我實作的兩個核心函式的邏輯與關鍵程式片段，而非上傳整包可直接編譯繳交的專案。

## 背景

在 Linux VFS（Virtual File System）架構下，`Superblock`、`Inode`、`Dentry` 三者協作完成一次檔案存取路徑：`Superblock` 描述整個檔案系統，`Inode` 對應一個實體檔案的中繼資料（大小、資料區塊位置等），`Dentry` 則是檔名到 inode 的路徑對應，會被 VFS 快取。`osfs` 是一個教學用的簡化檔案系統，這次作業要在既有骨架上補完「建立新檔案」與「寫入資料」這兩個核心操作。

## `osfs_create`：建立新檔案

當使用者在掛載好的 osfs 目錄下執行 `touch newfile` 時，VFS 會呼叫到這裡。實作依序做了：

1. **解析呼叫參數**：從傳入的 `dir`（父目錄 inode）與 `dentry`（新檔案的 dentry）取得檔名
2. **檔名長度檢查**：超出 osfs 限制就回傳錯誤，避免寫壞資料結構
3. **配置新 inode**：向 superblock 要一個空的 inode 編號，初始化對應的 `osfs_inode`
4. **更新父目錄項目**：把「檔名 → inode 編號」這筆對應寫進父目錄的資料區塊
5. **更新父目錄 metadata**：例如檔案數量、修改時間
6. **把 inode 綁進 VFS dentry**：

   ```c
   d_instantiate(dentry, inode);
   ```

   這一步是關鍵——沒有它，VFS 的 dentry cache 不會知道這個新檔名對應到哪個 inode，接下來對這個檔案的任何操作（`open`、`write`）都會找不到對應的 inode。

## `osfs_write`：寫入資料

當使用者對已開啟的檔案 `write()` 時被呼叫，實作依序做了：

1. **取得 inode 與檔案系統資訊**：從 VFS `inode` 拿到 osfs 自己的 `osfs_inode` 與 `sb_info`
2. **首次寫入時配置資料區塊**：若這個檔案還沒有資料區塊（`i_blocks == 0`），向 superblock 要一個空的 data block
3. **長度夾限**：這個簡化版 osfs 每個檔案只有一個資料區塊，所以寫入長度不能超過 `BLOCK_SIZE - *ppos`，超過的部分會被截斷
4. **實際複製資料**：

   ```c
   data_block = sb_info->data_blocks + osfs_inode->i_block * BLOCK_SIZE + *ppos;
   copy_from_user(data_block, buf, len);
   ```

5. **更新檔案狀態**：推進 `*ppos`、若寫入超過原本大小就更新 `i_size`（同時同步 osfs 自己的 inode 與 VFS inode 兩份）、更新修改時間、標記 `mark_inode_dirty(inode)` 讓變更之後會被寫回

## 驗證方式

`insmod` 載入模組、`mount` 掛載 osfs 之後，用 `touch`、`echo "..." > file`、`cat file` 實測 `create` 與 `write` 的行為，並以 `dmesg` 檢查模組印出的 log（例如 `osfs_write: Allocated data block ...`、`osfs_create: File '...' created with inode ...`）確認每一步驟確實依預期執行。
