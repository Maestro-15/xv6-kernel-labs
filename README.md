# xv6 Kernel Labs

My work on xv6, the small Unix teaching kernel from MIT, written in C for RISC V and run in QEMU. These are the seven kernel labs from CSCI 5103 Operating Systems at the University of Minnesota (Fall 2025), which follows MIT 6.1810. Every lab passed all of its autograder tests.

Each folder is the complete kernel as I submitted it for that lab.

| Folder | What I built |
|---|---|
| `lab1-syscalls` | A `trace` system call that logs the syscalls a process makes, user programs `sleep`, `pingpong`, `find` and `xargs`, and a kernel crash walkthrough in GDB (`answers.txt`) |
| `lab2-traps-cow` | Copy on write `fork` with a reference count per physical page and a store page fault handler, plus `sigalarm` and `sigreturn`, a timer driven user alarm that saves and restores the trapframe |
| `lab3-page-tables` | 2 MB superpages, allocated when a process grows its memory and split back into 4 KB pages when only part of one is unmapped or copied, plus a page table printer |
| `lab4-network-driver` | A driver for the Intel E1000 network card that runs the transmit and receive descriptor rings, and a UDP receive path with a packet queue per bound port, `bind`, `unbind` and `recv` |
| `lab5-locks` | Less lock contention. The page allocator gets one free list per CPU that steals from other CPUs when empty, and the buffer cache becomes a 31 bucket hash table with a lock per bucket |
| `lab6-file-system` | Doubly indirect blocks, raising the largest file from 268 to 65,803 blocks, and symbolic links with `symlink` and `O_NOFOLLOW` |
| `lab7-mmap` | `mmap` and `munmap` with lazy page faults, private and shared mappings, write back of dirty shared pages, and mappings that survive `fork` |

## Running a lab

You need the RISC V GNU toolchain and `qemu-system-riscv64`.

```
cd lab4-network-driver
make qemu        # boot xv6
make grade       # run that lab's tests
```

## Credit

xv6 and the lab framework are by MIT PDOS (see each `LICENSE`). The changes in each lab are mine.
