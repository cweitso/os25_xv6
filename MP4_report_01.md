# Team Members & Contributions

 ### 1. **資工系碩一 114062545 左晁瑋**
 ### 2. **資工系碩一 114062594 吳嘉榮**

| 工作項目 | 分工 |
| -------- | -------- |
| Trace Code | 左晁瑋 |
| 功能實作 | 左晁瑋 & 吳嘉榮 |
| 文件撰寫 | 左晁瑋 & 吳嘉榮 |
| 功能測試 & Debug | 左晁瑋 & 吳嘉榮 |

# Trace Code
## Part A: Writing to a Large File - Trace Code

當 user program 呼叫 `write()` 寫入大量資料時，會經過以下流程：

### 1. kernel/sysfile.c/sys_write()

此為 write system call 的 entry 點，負責從 user space 取得參數並驗證

```c
uint64
sys_write(void)
{
  struct file *f;
  int n;
  uint64 p;

  argaddr(1, &p);          // 取得 user buffer address
  argint(2, &n);           // 取得要寫入的 byte 數
  if(argfd(0, 0, &f) < 0)  // 取得 file descriptor
    return -1;             

  return filewrite(f, p, n);  // 呼叫 filewrite 執行實際寫入
}
```

- ln89-90 從 trapframe 取得 buffer address 和欲寫入長度
- ln91-92 透過 `argfd()` 驗證 file descriptor 並取得對應的 `struct file`
- ln94 呼叫 `filewrite()` 進行實際的寫入操作

### 2. kernel/file.c/filewrite()

根據 file type 分派到不同的處理 logic branch，對於 normal file 會把「較大的寫入」拆分成多個 transactions

```c
int
filewrite(struct file *f, uint64 addr, int n)
{
  int r, ret = 0;

  if(f->writable == 0)
    return -1;
  // ... 省略 FD_PIPE 和 FD_DEVICE 的 part

  } else if(f->type == FD_INODE){
    // 計算單次 transaction 最多能寫的 bytes，避免超出 log 空間
    int max = ((MAXOPBLOCKS-1-1-2) / 2) * BSIZE;
    int i = 0;
    while(i < n){
      int n1 = n - i;
      if(n1 > max)
        n1 = max;

      begin_op();      // Transaction start                              
      ilock(f->ip);    // 取得 inode lock                                  
      if ((r = writei(f->ip, 1, addr + i, f->off, n1)) > 0)
        f->off += r;   // 更新 file offset                                  
      iunlock(f->ip);  // 釋放 inode lock                                  
      end_op();        // Transaction end                                  

      if(r != n1){
        break;  
      }
      i += r;
    }
    ret = (i == n ? n : -1);
  }
  return ret;
}
```

- ln139 檢查檔案是否有寫入權限
- ln155 計算 `max`：單次 transaction 最多能寫的量，考慮 inode block、indirect block、bitmap blocks 的空間
- ln157-167 迴圈處理「較大的寫入」，每次最多寫 `max` bytes
- ln162 `begin_op()` 標記 transaction 開始，會檢查 log 空間是否足夠
- ln164 呼叫 `writei()` 執行實際的 block-level 寫入
- ln167 `end_op()` 標記 transaction 結束（p.s. 但若是最後一個 outstanding operation 會觸發 commit）

### 3. kernel/fs.c/writei()

一個 block 一個 block 處理寫入，透過 `bmap()` 找到對應的 disk block

```c
int
writei(struct inode *ip, int user_src, uint64 src, uint off, uint n)
{
  uint tot, m;
  struct buf *bp;

  if(off > ip->size || off + n < off)
    return -1;
  if(off + n > MAXFILE*BSIZE)    // 檢查是否超過最大檔案限制 (目前 268 blocks)
    return -1;

  for(tot=0; tot<n; tot+=m, off+=m, src+=m){
    uint addr = bmap(ip, off/BSIZE);  // 重中之重大重點：取得 logical block 對應的 disk block number
    if(addr == 0)
      break;
    bp = bread(ip->dev, addr);        // 從 buffer cache 讀該 block
    m = min(n - tot, BSIZE - off%BSIZE);  // 計算這次要寫多少 bytes
    if(either_copyin(bp->data + (off % BSIZE), user_src, src, m) == -1) {
      brelse(bp);
      break;
    }
    log_write(bp);   // 標記 buffer 為 dirty，並且記錄到 log
    brelse(bp);      // 釋放 buffer lock
  }

  if(off > ip->size)
    ip->size = off;  // 更新 file size
  iupdate(ip);       // 將 inode 變更寫回 disk
  return tot;
}
```

- ln517-520 驗證 offset 和寫入量的合法性，檢查是否超過 `MAXFILE*BSIZE`
- ln522-534 迴圈處理每個 block
- ln523 呼叫 `bmap()` 將 logical block number 轉換成 disk block address
- ln526 `bread()` 從 buffer cache 取得 block，若不在 cache 會從 disk 
- ln518 計算這次寫入量：取「剩餘量」和「block 剩餘空間」較為小的值
- ln532 `log_write()` 標記修改，實際寫入發生在 commit 的時候
- ln533 `brelse()` 釋放 buffer lock
- ln536-542 若檔案變大則更新 size，並呼叫 `iupdate()` 寫回 inode

### 4. kernel/fs.c/bmap()

**算是最重要的核心動作**：負責將 logical block number 轉換成實際的 disk block address，並在需要時 allocate new block

```c
static uint
bmap(struct inode *ip, uint bn)
{
  uint addr, *a;
  struct buf *bp;

  // ====== Direct blocks 的部分 (block 0-11) ======
  if(bn < NDIRECT){
    if((addr = ip->addrs[bn]) == 0){      // 該 block 尚未 allocate
      addr = balloc(ip->dev);             // allocate 新 block
      if(addr == 0)
        return 0;                         // disk 滿了
      ip->addrs[bn] = addr;               // 記錄到 inode
    }
    return addr;
  }
  bn -= NDIRECT;  // 調整 index，準備處理 indirect

  // ====== Singly-indirect blocks 的部分 (block 12-267) ======
  if(bn < NINDIRECT){
    // 確保 indirect block 存在
    if((addr = ip->addrs[NDIRECT]) == 0){
      addr = balloc(ip->dev);
      if(addr == 0)
        return 0;
      ip->addrs[NDIRECT] = addr;
    }
    bp = bread(ip->dev, addr);            // 讀 indirect block
    a = (uint*)bp->data;                  // 將其視為 256 個 uint 的 array
    if((addr = a[bn]) == 0){              // if 該 data block 尚未 allocate
      addr = balloc(ip->dev);
      if(addr){
        a[bn] = addr;
        log_write(bp);                    // indirect block 被修改（需被記錄）
      }
    }
    brelse(bp);
    return addr;
  }

  // ====== 超出範圍的話的部分 ======
  panic("bmap: out of range");  // 目前不支援更大的檔案摟
}
```

- ln391-399 處理 direct blocks（前 12 個 blocks）
    - 直接從 `ip->addrs[bn]` 取得 block address
    - 若為 0 則呼叫 `balloc()` allocate 新 block
- ln400 `bn -= NDIRECT` 將 index 調整為在 indirect block 中的位置
- ln402-421 處理 singly-indirect blocks（block 12-267）
    - 先確保 indirect block 本身存在（`ip->addrs[NDIRECT]`）
    - 用 `bread()` 讀 indirect block，把它當成 pointer array
    - 從 `a[bn]` 取得 data block address，若為 0 則 allocate
    - 修改 indirect block 後要呼叫 `log_write()`
- ln423 超出 268 blocks 就 panic（p.s. 這是下方會需要加入 doubly-indirect 來支援的地方）

---

## Part B: Deleting a Large File - Trace Code

用 `rm` 刪除檔案時，會經過以下流程，如下：

### 1. kernel/sysfile.c/sys_unlink()

負責從 directory 移除 file 的 entry，並減少 link count

```c
uint64
sys_unlink(void)
{
  struct inode *ip, *dp;
  struct dirent de;
  char name[DIRSIZ], path[MAXPATH];
  uint off;

  if(argstr(0, path, MAXPATH) < 0)
    return -1;

  begin_op();                              // Transaction start
  if((dp = nameiparent(path, name)) == 0){ // 取得 parent directory 的 inode
    end_op();
    return -1;
  }

  ilock(dp);

  // 檢查點：不能 unlink "." or  ".."
  if(namecmp(name, ".") == 0 || namecmp(name, "..") == 0)
    goto bad;

  if((ip = dirlookup(dp, name, &off)) == 0)  // 在 directory 中找到該檔案
    goto bad;
  ilock(ip);

  if(ip->nlink < 1)
    panic("unlink: nlink < 1");
  if(ip->type == T_DIR && !isdirempty(ip)){  // 前提是 directory 必須是空的才能刪：）
    iunlockput(ip);
    goto bad;
  }

  // 將 directory entry 清除 (寫入全 0)
  memset(&de, 0, sizeof(de));
  if(writei(dp, 0, (uint64)&de, off, sizeof(de)) != sizeof(de))
    panic("unlink: writei");
  if(ip->type == T_DIR){
    dp->nlink--;
    iupdate(dp);
  }
  iunlockput(dp);

  ip->nlink--;      // 減少 link count
  iupdate(ip);      // 寫回 disk
  iunlockput(ip);   // 這裡會觸發 iput()，可能真的 free 掉檔案

  end_op();
  return 0;

bad:
  iunlockput(dp);
  end_op();
  return -1;
}
```

- ln199 `begin_op()` 開始 transaction
- ln200-203 `nameiparent()` 解析路徑，取得 parent directory 的 inode，並將檔案名稱存到 `name`
- ln211 `dirlookup()` 在 parent directory 中搜尋檔案，回傳其 inode 並記錄 offset
- ln222-224 用 `writei()` 將 directory entry 清成全 0，等於從 directory 移除
- ln226-229 減少 `nlink`，寫回 disk，然後呼叫 `iunlockput()`
- ln233 `iunlockput()` 內部會呼叫 `iput()` (kernel/fs.c: ln369)，若 nlink 變成 0 會觸發真正的 free

### 2. kernel/fs.c/iput()

減少 inode 的 reference count，並在適當 timing 真正釋放 inode 和其 data blocks

```c
void
iput(struct inode *ip)
{
  acquire(&itable.lock);

  if(ip->ref == 1 && ip->valid && ip->nlink == 0){
    // Conditions ：last reference、data valid、沒有 link 指向它（需全滿足）
    // 那如果都成立的話，就代表真的要 free 這個 inode 了

    acquiresleep(&ip->lock);
    release(&itable.lock);

    itrunc(ip);       // 釋放所有 data blocks
    ip->type = 0;     // 標記 inode 為 free
    iupdate(ip);      // 寫回 disk
    ip->valid = 0;

    releasesleep(&ip->lock);
    acquire(&itable.lock);
  }

  ip->ref--;          // 減少 reference count
  release(&itable.lock);
}
```

- ln341 取得 table lock 後檢查三個條件：
    - `ip->ref == 1`：這是最後一個 reference
    - `ip->valid`：inode 資料是 valid 的
    - `ip->nlink == 0`：沒有任何 directory entry 指向這個 inode
- ln350 呼叫 `itrunc()` 釋放所有 data blocks
- ln351-353 將 inode type 設為 0（標記為 free）並寫回 disk
- ln360 減少 reference count

### 3. kernel/fs.c/itrunc()

負責釋放 inode 的所有 data blocks

```c
void
itrunc(struct inode *ip)
{
  int i, j;
  struct buf *bp;
  uint *a;

  // ====== 釋放 direct blocks ======
  for(i = 0; i < NDIRECT; i++){
    if(ip->addrs[i]){
      bfree(ip->dev, ip->addrs[i]);  // 在 bitmap 中標記為 free
      ip->addrs[i] = 0;
    }
  }

  // ====== 釋放 singly-indirect blocks ======
  if(ip->addrs[NDIRECT]){
    bp = bread(ip->dev, ip->addrs[NDIRECT]);  // 讀 indirect block
    a = (uint*)bp->data;
    for(j = 0; j < NINDIRECT; j++){
      if(a[j])
        bfree(ip->dev, a[j]);    // 釋放每個 data block
    }
    brelse(bp);
    bfree(ip->dev, ip->addrs[NDIRECT]);  // 釋放 indirect block 本身
    ip->addrs[NDIRECT] = 0;
  }

  // === TODO: 釋放 doubly-indirect blocks ===
  // Implementation 會再處理

  ip->size = 0;
  iupdate(ip);  // 寫回 inode
}
```

- ln438-443 迴圈處理 12 個 direct blocks
    - 對每個非零的 entry 呼叫 `bfree()` 釋放 block
    - 將 `ip->addrs[i]` 清為 0
- ln445-455 處理 singly-indirect block
    - 用 `bread()` 讀 indirect block
    - 迴圈釋放 indirect block 中指向的所有 data blocks
    - `brelse()` 釋放 buffer
    - `bfree()` 釋放 indirect block 本身
    - p.s. 順序很重要：1. 先釋放 data blocks 2. 再釋放 indirect block
- ln457-458 將 size 設為 0 並更新 inode

# Question:

1. What is the current maximum file size xv6 can support? How many numbers of direct and indirect blocks are there?

> 
    Based on fs.h，目前觀察到我們 xv6 有 12 個 direct blocks（NDIRECT = 12）和 1 個 singly-indirect block。每個 indirect block 可以存放 NINDIRECT = BSIZE/sizeof(uint) = 1024/4 = 256 個 pointers。所以一共 = 12 + 256 = 268 blocks，換算成 byte 大小為 = 268 × 1024 = 274,432 bytes（大約 268KB）。
> 

2. How many blocks increase when replacing a direct block with a doubly-indirect block?

> 
    If 把一個 direct block replace 成 doubly-indirect block, then: 
    
    • 損失（原） 1 個 data block
    • 得 256 × 256 = 65,536 個 data blocks（每個 doubly-indirect entry 指向一個 indirect block，每個 indirect block 又存了 256 個 data pointers）
    
    得最終增加 65,536 - 1 = 65,535 blocks
>

3. The `bmap` and `itrunc` functions make use of the buffer cache via `bread`, `brelse`, and `log_write`. Explain the above function .

> 
    • bread：從 disk 讀一個指定 block 到 memory，讓 caller 可以 read 或 modify（算是一種帶有 caching 機制的 disk read）。它會 call bget 來 find or allocate 一個 buffer，如果 buffer 裡面沒有 valid data 就從 disk read 進來。而不管是透過 cache hit 還是從 disk read，最後都會 return 一個已經 locked（持 sleep-lock）的 buffer，確保 caller 在使用期間沒有其他 process 可以動這個 buffer。
    
    • brelse：Release 從 bread 拿到的 buffer。它會 release sleep-lock 讓其他 process 可以 access 這個 block，並把 buffer move 到 LRU list 的最前面，表示它最近被 used 過，這樣 cache 在需要 evict 時會優先選擇較久沒用的 buffer。
    
    • log_write：為 bwrite 的 proxy，用來支援 crash recovery。它不會直接 write 到 disk，而是把 block 的 sector number record 在 in-memory log 裡，並且 pin 住這個 buffer 在 cache 中（防止被 evict，因為 commit 前這個 buffer 是唯一保存修改的地方）。而真正的 disk write 會在 commit 時才發生。
>

4. Explain the importance of calling `brelse` after you are done with a buffer from `bread`. 

>
    Call brelse 非常重要，因為：
    
    • brelse 會 release sleep-lock，讓其他 process 可以 access 那個 block
    • 由於 buffer cache 的 slot 數量有限（NBUF），如果不 release buffer 會用完，system 就會 panic
    • brelse 會 update LRU ordering，讓 cache 在需要時可以正確 evict 舊的 buffers
>

5. To ensure crash safety, xv6 uses a write-ahead log. Trace the lifecycle of a file system transaction when creating a new file. Start from a system call like sys_open() in kernel/sysfile.c that calls create(). Explain the roles of `begin_op()`, `log_write()`, and `end_op()` from `kernel/log.c`. Describe what gets written to the on-disk log and what constitutes a "commit". Finally, explain how the recovery code (`recover_from_log`) uses the log to ensure the operation is atomic after a crash. We strongly encourage you to read the logging part(8.4) in xv6 handbook to get familiar with loggin mechanism.

>
    1.
    • 當 sys_open() 帶著 O_CREATE flag 被 call 時，會先 call begin_op() 來 wait 直到 logging system 沒有在 committing，並 reserve log space，同時 increment log.outstanding 來防止在 operation 進行中發生 commit。
    • Next, create() 裡面進行各種操作：ialloc allocate 新的 inode，dirlink 新增 directory entry。每個被 modify 的 block 都會傳給 log_write()，然後它會在 memory 中 record block number 並 pin 住 buffer。
    • Finally, call end_op() 來 decrement log.outstanding。當它變成 0 時就 trigger commit：先由 write_log() 把 modified blocks 從 buffer cache copy 到 disk 上的 log area，再用 write_head() 寫入 log header（帶有 non-zero count）=> 這就是 commit point。最後 install_trans() 再把 logged blocks copy 到它們真正的 disk locations。
    
    2.
    • 當 write_head() 成功把 non-zero block count 寫到 disk 上的 log header 的那一刻，transaction 就算是 committed。
    
    3.
    • Boot 時會檢查 log header。如果 count 是 non-zero，代表有 transaction 已經 committed 但 install 可能不完整，此時會 replay install_trans() 來把 logged blocks copy 到正確位置。If count 是 zero 則不需要 recovery，表示沒有 transaction 在進行，或是 transaction 還沒 commit 就已 crash 了。
    
>

6. Explain the roles of the in-memory inode functions `iget()` and `iput()`. Describe the purpose of the reference count (`ref`) in `struct inode`.

>
    1.
    • iget：在 itable 中 find or create 一個 in-memory inode entry。它會 search 有沒有 matching 的 dev/inum，如果有就 increment ref 然後 return。如果沒有則 claim 一個 empty slot 並設 ref=1，但此時還不會從 disk read inode 的內容（p.s 因為那是 ilock 的工作）。
    • iput：Decrement reference count。如果 ref 降到 1 而且 nlink 是 0（p.s. 沒有 directory entry 指向它），就會 truncate 檔案並在 disk 上 free 這個 inode，真正的 deletion 就是在這裡發生。
    
    2.
    • ref 的用途：Reference count 用來 track 有多少 in-memory pointers（from: file descriptors、cwd、kernel code 等...）指向這個 inode。它確保只要還有人在使用這個 inode，它就會留在 itable 裡，不會被 recycle 給其他 inode 使用。
>

# Implementations
## Part 1: Large Files
實作簡要：

透過新增 doubly-indirect blocks 來擴展 xv6 檔案系統的最大檔案大小，使其能支援至少 66,666 個 data blocks。

修改策略：

- 將原本的 12 個 direct blocks 減少為 10 個
- 保留 1 個 singly-indirect block
- 新增 2 個 doubly-indirect blocks
- 總容量：10 + 256 + 2 × 256 × 256 = 131,338 blocks

`kernel/fs.h`

定義新的常數與結構：

```c
// from 12 to 10
#define NDIRECT 10 
// 256 in total
#define NINDIRECT (BSIZE / sizeof(uint)) 
// New Added：2 個 doubly-indirect
#define NDOUBLY 2 
#define MAXFILE (NDIRECT + NINDIRECT +  NDOUBLY * NINDIRECT * NINDIRECT) // 131338 in total

// On-disk inode structure
struct dinode {
  short type;           // File type
  short major;          // Major device number (T_DEVICE only)
  short minor;          // Minor device number (T_DEVICE only)
  short nlink;          // Number of links to inode in file system
  uint size;            // Size of file (bytes)
  uint addrs[NDIRECT+1+NDOUBLY];   // Data block addresses
  // addrs[0-9]: direct
  // addrs[10]: singly-indirect
  // addrs[11-12]: doubly-indirect
};
```

`kernel/file.h`

同步更新 in-memory inode 結構：

```c
struct inode {
  // ... 其他無關的先省略
  uint addrs[NDIRECT+1+NDOUBLY]; 
};
```

`kernel/fs.c` - `bmap()`

新增處理 doubly-indirect blocks 的邏輯：

```c
static uint
bmap(struct inode *ip, uint bn)
{
  uint addr, *a;
  struct buf *bp;

  // 1. 處理 direct blocks
  if(bn < NDIRECT){
    if((addr = ip->addrs[bn]) == 0){
      addr = balloc(ip->dev);
      if(addr == 0)
        return 0;
      ip->addrs[bn] = addr;
    }
    return addr;
  }
  bn -= NDIRECT;

  // 2. 處理 singly-indirect block
  if(bn < NINDIRECT){
    // Load indirect block, allocating if necessary.
    if((addr = ip->addrs[NDIRECT]) == 0){
      addr = balloc(ip->dev);
      if(addr == 0)
        return 0;
      ip->addrs[NDIRECT] = addr;
    }
    bp = bread(ip->dev, addr);
    a = (uint*)bp->data;
    if((addr = a[bn]) == 0){
      addr = balloc(ip->dev);
      if(addr){
        a[bn] = addr;
        log_write(bp);
      }
    }
    brelse(bp);
    return addr;
  }
  bn -= NINDIRECT;

  // 3. New Added：處理 doubly-indirect blocks
  if(bn < NDOUBLY * NINDIRECT * NINDIRECT){
    // 計算是第幾個 doubly-indirect block
    int doubly_index = bn / (NINDIRECT * NINDIRECT);
    bn %= (NINDIRECT * NINDIRECT);

    // 載入 doubly-indirect block
    if((addr = ip->addrs[NDIRECT + 1 + doubly_index]) == 0){
      addr = balloc(ip->dev);
      ip->addrs[NDIRECT + 1 + doubly_index] = addr;
    }
    bp = bread(ip->dev, addr);
    a = (uint*)bp->data;

    // 計算是第幾個 indirect block
    int indirect_index = bn / NINDIRECT;
    if((addr = a[indirect_index]) == 0){
      addr = balloc(ip->dev);
      a[indirect_index] = addr;
      log_write(bp);
    }
    brelse(bp);

    // 載入 indirect block，找到 data block
    bp = bread(ip->dev, addr);
    a = (uint*)bp->data;
    int data_index = bn % NINDIRECT;
    if((addr = a[data_index]) == 0){
      addr = balloc(ip->dev);
      a[data_index] = addr;
      log_write(bp);
    }
    brelse(bp);
    return addr;
  }

  panic("bmap: out of range");
}
```

`kernel/fs.c` - `itrunc()`

新增釋放 doubly-indirect blocks 的邏輯：

```c
void
itrunc(struct inode *ip)
{
  int i, j, k; // 新增 k
  struct buf *bp, *bp2; // 新增 bp2
  uint *a, *a2; // 新增 a2

  // 1. 釋放 direct blocks
  for(i = 0; i < NDIRECT; i++){
    if(ip->addrs[i]){
      bfree(ip->dev, ip->addrs[i]);
      ip->addrs[i] = 0;
    }
  }

  // 2. 釋放 singly-indirect block
  if(ip->addrs[NDIRECT]){
    bp = bread(ip->dev, ip->addrs[NDIRECT]);
    a = (uint*)bp->data;
    for(j = 0; j < NINDIRECT; j++){
      if(a[j])
        bfree(ip->dev, a[j]);
    }
    brelse(bp);
    bfree(ip->dev, ip->addrs[NDIRECT]);
    ip->addrs[NDIRECT] = 0;
  }

  // 3. New Added：釋放 doubly-indirect blocks
  for(i = 0; i < NDOUBLY; i++){
    if(ip->addrs[NDIRECT + 1 + i]){
      bp = bread(ip->dev, ip->addrs[NDIRECT + 1 + i]);
      a = (uint*)bp->data;

      // 遍歷所有 indirect blocks
      for(j = 0; j < NINDIRECT; j++){
        if(a[j]){
          bp2 = bread(ip->dev, a[j]);
          a2 = (uint*)bp2->data;

          // 釋放所有 data blocks
          for(k = 0; k < NINDIRECT; k++){
            if(a2[k])
              bfree(ip->dev, a2[k]);
          }
          brelse(bp2);
          bfree(ip->dev, a[j]);  // 釋放 indirect block
        }
      }
      brelse(bp);
      bfree(ip->dev, ip->addrs[NDIRECT + 1 + i]);  // 釋放 doubly-indirect block
      ip->addrs[NDIRECT + 1 + i] = 0;
    }
  }

  ip->size = 0;
  iupdate(ip);
}
```

## Part 2:  Symbolic Links to Files
實作簡要:
- 在`sys_symlink`，把新增的symlink寫到一個inode的data block裡
- 在`sys_open`，多考慮打開symlink的情況，需要作額外的traverse。這裡要讀上一步寫入的data block

`kernel/sysfile.c`
```c
uint64 sys_symlink(void)
{
  // 省略...
  // 取得target的directory的inode, dp, 再allocate新的inode ip，用來存symlink
  ilock(dp);
  if((ip = ialloc(dp->dev, T_SYMLINK)) == 0){
    iunlockput(dp);
    end_op();
    return 0;
  }
    
  // 省略lock...

  // 把symlink的字串寫入到data block的第0個byte
  // modify data block here
  writei(ip, 0, (uint64) target, 0, sizeof(target));
  iunlock(ip);
  printf("sys_symlink end: %s, %s\n", target, path);
  return 0;
}
```
```c
uint64 uint64 sys_open(void)
{
  // 其他非symlink的file省略
  if(ip->type == T_SYMLINK){
    if(omode & O_NOFOLLOW){
      iunlockput(ip);
      end_op();
      return -2;
    }
    
    // 這裡的遞迴，會從symlink的inode中讀出指向的path
    // 如果這個path是指向一個file (T_FILE)，就可以break
    // 反之如果還是一個symlink，那就繼續遞迴
    char symlink_name[MAXPATH];
    int depth;
    for(depth=1;depth<5;depth++){
      readi(ip, 0, (uint64) symlink_name, 0, sizeof(symlink_name));
      iunlockput(ip);
      if((ip = namei(symlink_name)) == 0){
        end_op();
        return -1;
      }
      ilock(ip);
      // 如果是file就break
      if(ip->type == T_FILE){
        break;
      // 如果是symlink就繼續遞迴
      }else if(ip->type == T_SYMLINK){
        continue;
      }else{
        iunlockput(ip);
        end_op();
        return -1;
      }
    }
    if(depth == 5){
      end_op();
      return -3;
    }
  }
  // 上面會找到symlink對應的inode ip
  // 原本程式碼在這裡把file f->ip設為symlink的inode
  f->ip = ip;
  // file descriptor fd在allocate的時候就已指向file f，所以return fd即完成
  return fd;
}
```

## Part 3:  Symbolic Links to Directories
實作簡要: 
- 原本`fs.c/namex`只要不斷用`skipelem`，在路徑往下搜尋直到找到file，再回傳inode即可
- 就算最後指向的inode是symlink，以`sys_open`為例，從`namex`回傳後，再讀出symlink指向target
- 現在考慮symlink會指向directory的情況，也就是traverse到一半就會出現symlink，還要合併path。例: `已traverse的path/未traverse的path` => `symlink指向的新directory/未travere的path`

`kernel/fs.c`
```c
static struct inode*
namex(char *path, int nameiparent, char *name)
{
    // T_DIR及其他情況省略
    }else if(ip->type == T_SYMLINK){
      depth++;
      if(depth >= 5){
        iunlockput(ip);
        return 0;
      }
      // assume already call begin_op() before
      char symlink_name[MAXPATH];
      readi(ip, 0, (uint64) symlink_name, 0, sizeof(symlink_name));
      // 這裡的symlink_name是 "已traverse的path"
      // symlink_name最後加上斜線/
      int offset = 0;
      while(symlink_name[offset] != '\0')offset++;
      symlink_name[offset++] = '/';
    
      // symlink_name合併name，也就是未traverse的path
      for(int i=0;offset+i<MAXPATH;i++){
        if(name[i] == '\0')break;
        symlink_name[offset+i] = name[i];
      }
      // 更新path，繼續遞迴
      path = symlink_name;
      
      iunlockput(ip);
      ip = iget(ROOTDEV, ROOTINO);//go back to root
    }
  }
  if(nameiparent){
    iput(ip);
    return 0;
  }
  return ip;
}
```