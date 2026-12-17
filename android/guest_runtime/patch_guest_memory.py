#!/usr/bin/env python3
"""Adapt the decomp guest-memory backend from Win32 virtual memory/locks to Android POSIX."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: patch_guest_memory.py path/to/plat_guest_memory.c")

path = Path(sys.argv[1])
source = path.read_text()

def replace_once(old: str, new: str) -> None:
    global source
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"expected one occurrence of {old[:80]!r}, found {count}")
    source = source.replace(old, new)

replace_once(
    "#define WIN32_LEAN_AND_MEAN\n#include <windows.h>\n#include <stdio.h>",
    "#define _GNU_SOURCE\n#include <pthread.h>\n#include <sys/mman.h>\n#include <unistd.h>\n"
    "#include <stdint.h>\n#include <stdio.h>",
)
replace_once(
    "static SRWLOCK s_lock = SRWLOCK_INIT;\nstatic SRWLOCK s_stack_lock = SRWLOCK_INIT;",
    "static pthread_rwlock_t s_lock = PTHREAD_RWLOCK_INITIALIZER;\n"
    "static pthread_rwlock_t s_stack_lock = PTHREAD_RWLOCK_INITIALIZER;",
)
source = source.replace("AcquireSRWLockShared(&s_lock);", "pthread_rwlock_rdlock(&s_lock);")
source = source.replace("ReleaseSRWLockShared(&s_lock);", "pthread_rwlock_unlock(&s_lock);")
source = source.replace("AcquireSRWLockExclusive(&s_lock);", "pthread_rwlock_wrlock(&s_lock);")
source = source.replace("ReleaseSRWLockExclusive(&s_lock);", "pthread_rwlock_unlock(&s_lock);")
source = source.replace("AcquireSRWLockShared(&s_stack_lock);", "pthread_rwlock_rdlock(&s_stack_lock);")
source = source.replace("ReleaseSRWLockShared(&s_stack_lock);", "pthread_rwlock_unlock(&s_stack_lock);")
source = source.replace("AcquireSRWLockExclusive(&s_stack_lock);", "pthread_rwlock_wrlock(&s_stack_lock);")
source = source.replace("ReleaseSRWLockExclusive(&s_stack_lock);", "pthread_rwlock_unlock(&s_stack_lock);")

replace_once(
    "s_base = VirtualAlloc(0, (SIZE_T)BLOCK_SIZE, MEM_RESERVE, PAGE_NOACCESS);",
    "s_base = mmap(0, (size_t)BLOCK_SIZE, PROT_NONE,\n"
    "                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);\n"
    "    if (s_base == MAP_FAILED)\n"
    "        s_base = 0;",
)
replace_once(
    "VirtualFree(s_base, 0, MEM_RELEASE);",
    "munmap(s_base, (size_t)BLOCK_SIZE);",
)
replace_once(
    "if (VirtualAlloc(s_base + (first << PAGE_SHIFT), (SIZE_T)((last - first + 1) << PAGE_SHIFT), MEM_COMMIT,\n"
    "                     PAGE_READWRITE) == 0)\n"
    "        return -1;",
    "{\n"
    "        long host_page = sysconf(_SC_PAGESIZE);\n"
    "        uintptr_t mask, raw_start, raw_end, map_start, map_end;\n"
    "        if (host_page <= 0 || (host_page & (host_page - 1)) != 0)\n"
    "            return -1;\n"
    "        mask = (uintptr_t)host_page - 1;\n"
    "        raw_start = (uintptr_t)(s_base + (first << PAGE_SHIFT));\n"
    "        raw_end = (uintptr_t)(s_base + ((last + 1) << PAGE_SHIFT));\n"
    "        map_start = raw_start & ~mask;\n"
    "        map_end = (raw_end + mask) & ~mask;\n"
    "        if (mprotect((void *)map_start, (size_t)(map_end - map_start),\n"
    "                     PROT_READ | PROT_WRITE) != 0)\n"
    "            return -1;\n"
    "    }",
)

for forbidden in ("windows.h", "SRWLOCK", "AcquireSRWLock", "ReleaseSRWLock", "VirtualAlloc", "VirtualFree", "SIZE_T"):
    if forbidden in source:
        raise SystemExit(f"Windows-only token remains after Android patch: {forbidden}")

path.write_text(source)
print(f"Patched {path} for Android POSIX guest memory.")
