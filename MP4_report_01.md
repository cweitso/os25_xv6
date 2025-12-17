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
**Part A: Writing to a Large File** 

A user program writes a large amount of data. It calls the `write()` system call.
1. `kernel/sysfile.c/sys_write()`
2. `kernel/file.c/filewrite() `
3. `kernel/fs.c/writei()`
4. `kernel/fs.c/bmap()`

**Part B: Deleting a Large File** 

The user deletes the large file using the rm utility.
1. `kernel/sysfile.c/sys_unlink()`
2. `kernel/fs.c/iunlockput()/iput()` 
3. `kernel/fs.c/itrunc()`
# Question:

1. What is the current maximum file size xv6 can support? How many numbers of direct and indirect blocks are there?
2. How many blocks increase when replacing a direct block with a doubly-indirect block?
3. The `bmap` and `itrunc` functions make use of the buffer cache via `bread`, `brelse`, and `log_write`. Explain the above function .
4. Explain the importance of calling `brelse` after you are done with a buffer from `bread`. 
5. To ensure crash safety, xv6 uses a write-ahead log. Trace the lifecycle of a file system transaction when creating a new file. Start from a system call like sys_open() in kernel/sysfile.c that calls create(). Explain the roles of `begin_op()`, `log_write()`, and `end_op()` from `kernel/log.c`. Describe what gets written to the on-disk log and what constitutes a "commit". Finally, explain how the recovery code (`recover_from_log`) uses the log to ensure the operation is atomic after a crash. We strongly encourage you to read the logging part(8.4) in xv6 handbook to get familiar with loggin mechanism.
6. Explain the roles of the in-memory inode functions `iget()` and `iput()`. Describe the purpose of the reference count (`ref`) in `struct inode`.

# Implementations
## Part 1: Large Files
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