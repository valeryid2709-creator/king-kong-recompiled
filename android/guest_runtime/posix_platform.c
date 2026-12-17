#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "kk/platform/file.h"
#include "kk/platform/guest.h"
#include "kk/platform/guest_memory.h"
#include "kk/platform/game_guest.h"
#include "kk/platform/memory.h"
#include "kk/platform/thread.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define KK_MOUNT_COUNT 16

typedef struct KkMount {
    char drive[16];
    char host[PATH_MAX];
    int read_only;
    int used;
} KkMount;

struct KkPlatFile {
    int fd;
    u32 flags;
    pthread_mutex_t lock;
};

struct KkPlatFileRead {
    int fd;
    void *dst;
    u32 size;
    u64 offset;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t ready;
    int started;
    int done;
    s32 status;
    u32 bytes_read;
};

struct KkPlatMutex {
    pthread_mutex_t mutex;
};

static KkMount s_mounts[KK_MOUNT_COUNT];
static pthread_mutex_t s_mount_lock = PTHREAD_MUTEX_INITIALIZER;

static void lower_drive(char *out, size_t cap, const char *in, size_t length) {
    size_t i;
    if (length >= cap) length = cap - 1;
    for (i = 0; i < length; ++i) {
        char c = in[i];
        out[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    out[length] = 0;
}

static int resolve_path(const char *game_path, char *out, size_t out_size, int *read_only) {
    char drive[16] = "game";
    char root[PATH_MAX];
    char relative[PATH_MAX];
    const char *colon;
    const char *p;
    size_t used = 0;
    int found = 0;
    u32 i;

    if (game_path == 0 || out == 0 || out_size == 0)
        return -1;

    colon = strchr(game_path, ':');
    if (colon != 0) {
        lower_drive(drive, sizeof(drive), game_path, (size_t)(colon - game_path));
        p = colon + 1;
    } else {
        p = game_path;
    }
    while (*p == '/' || *p == '\\') ++p;

    pthread_mutex_lock(&s_mount_lock);
    for (i = 0; i < KK_MOUNT_COUNT; ++i) {
        if (s_mounts[i].used && strcmp(s_mounts[i].drive, drive) == 0) {
            snprintf(root, sizeof(root), "%s", s_mounts[i].host);
            if (read_only != 0) *read_only = s_mounts[i].read_only;
            found = 1;
            break;
        }
    }
    pthread_mutex_unlock(&s_mount_lock);
    if (!found)
        return -1;

    /* Normalize game paths and reject traversal outside the mounted root. */
    relative[0] = 0;
    while (*p != 0) {
        const char *begin;
        size_t n;
        while (*p == '/' || *p == '\\') ++p;
        if (*p == 0) break;
        begin = p;
        while (*p != 0 && *p != '/' && *p != '\\') ++p;
        n = (size_t)(p - begin);
        if (n == 0 || (n == 1 && begin[0] == '.'))
            continue;
        if (n == 2 && begin[0] == '.' && begin[1] == '.')
            return -1;
        if (used != 0) {
            if (used + 1 >= sizeof(relative)) return -1;
            relative[used++] = '/';
        }
        if (used + n >= sizeof(relative)) return -1;
        memcpy(relative + used, begin, n);
        used += n;
        relative[used] = 0;
    }

    if (snprintf(out, out_size, "%s%s%s", root,
                 (root[0] != 0 && root[strlen(root) - 1] == '/') ? "" : "/",
                 relative) >= (int)out_size)
        return -1;
    return 0;
}

s32 kk_plat_file_mount(const char *drive, const char *host_dir) {
    char key[16];
    u32 i, slot = KK_MOUNT_COUNT;
    if (drive == 0 || drive[0] == 0) return -1;
    lower_drive(key, sizeof(key), drive, strlen(drive));
    pthread_mutex_lock(&s_mount_lock);
    for (i = 0; i < KK_MOUNT_COUNT; ++i) {
        if (s_mounts[i].used && strcmp(s_mounts[i].drive, key) == 0) {
            slot = i;
            break;
        }
        if (!s_mounts[i].used && slot == KK_MOUNT_COUNT)
            slot = i;
    }
    if (host_dir == 0) {
        if (slot < KK_MOUNT_COUNT) memset(&s_mounts[slot], 0, sizeof(s_mounts[slot]));
        pthread_mutex_unlock(&s_mount_lock);
        return 0;
    }
    if (slot == KK_MOUNT_COUNT || strlen(host_dir) >= sizeof(s_mounts[0].host)) {
        pthread_mutex_unlock(&s_mount_lock);
        return -1;
    }
    memset(&s_mounts[slot], 0, sizeof(s_mounts[slot]));
    snprintf(s_mounts[slot].drive, sizeof(s_mounts[slot].drive), "%s", key);
    snprintf(s_mounts[slot].host, sizeof(s_mounts[slot].host), "%s", host_dir);
    s_mounts[slot].used = 1;
    pthread_mutex_unlock(&s_mount_lock);
    return 0;
}

s32 kk_plat_file_mount_read_only(const char *drive, const char *host_dir) {
    s32 result = kk_plat_file_mount(drive, host_dir);
    char key[16];
    u32 i;
    if (result != 0 || host_dir == 0) return result;
    lower_drive(key, sizeof(key), drive, strlen(drive));
    pthread_mutex_lock(&s_mount_lock);
    for (i = 0; i < KK_MOUNT_COUNT; ++i) {
        if (s_mounts[i].used && strcmp(s_mounts[i].drive, key) == 0) {
            s_mounts[i].read_only = 1;
            break;
        }
    }
    pthread_mutex_unlock(&s_mount_lock);
    return 0;
}

KkPlatFile *kk_plat_file_open(const char *path, u32 flags) {
    char full[PATH_MAX];
    int read_only = 0;
    int oflags = O_CLOEXEC;
    int fd;
    KkPlatFile *file;

    if (resolve_path(path, full, sizeof(full), &read_only) != 0)
        return 0;
    if (read_only && (flags & (KK_PLAT_FILE_WRITE | KK_PLAT_FILE_CREATE | KK_PLAT_FILE_TRUNCATE)))
        return 0;

    if ((flags & KK_PLAT_FILE_READ) && (flags & KK_PLAT_FILE_WRITE))
        oflags |= O_RDWR;
    else if (flags & KK_PLAT_FILE_WRITE)
        oflags |= O_WRONLY;
    else
        oflags |= O_RDONLY;
    if (flags & KK_PLAT_FILE_CREATE) oflags |= O_CREAT;
    if (flags & KK_PLAT_FILE_TRUNCATE) oflags |= O_TRUNC;

    fd = open(full, oflags, 0666);
    if (fd < 0) return 0;
    file = (KkPlatFile *)calloc(1, sizeof(*file));
    if (file == 0) {
        close(fd);
        return 0;
    }
    file->fd = fd;
    file->flags = flags;
    pthread_mutex_init(&file->lock, 0);
    return file;
}

void kk_plat_file_close(KkPlatFile *file) {
    if (file == 0) return;
    close(file->fd);
    pthread_mutex_destroy(&file->lock);
    free(file);
}

s32 kk_plat_file_read(KkPlatFile *file, void *dst, u32 size) {
    ssize_t n;
    if (file == 0 || dst == 0) return -1;
    pthread_mutex_lock(&file->lock);
    n = read(file->fd, dst, size);
    pthread_mutex_unlock(&file->lock);
    return n < 0 ? -1 : (n > INT32_MAX ? INT32_MAX : (s32)n);
}

s32 kk_plat_file_read_at(KkPlatFile *file, u64 offset, void *dst, u32 size) {
    ssize_t n;
    if (file == 0 || dst == 0 || offset > (u64)INT64_MAX) return -1;
    n = pread(file->fd, dst, size, (off_t)offset);
    return n < 0 ? -1 : (n > INT32_MAX ? INT32_MAX : (s32)n);
}

s32 kk_plat_file_write(KkPlatFile *file, const void *src, u32 size) {
    ssize_t n;
    if (file == 0 || src == 0) return -1;
    pthread_mutex_lock(&file->lock);
    n = write(file->fd, src, size);
    pthread_mutex_unlock(&file->lock);
    return n < 0 ? -1 : (n > INT32_MAX ? INT32_MAX : (s32)n);
}

s64 kk_plat_file_seek(KkPlatFile *file, s64 offset, s32 origin) {
    int whence = origin == KK_PLAT_SEEK_SET ? SEEK_SET :
                 origin == KK_PLAT_SEEK_CUR ? SEEK_CUR :
                 origin == KK_PLAT_SEEK_END ? SEEK_END : -1;
    off_t result;
    if (file == 0 || whence < 0) return -1;
    pthread_mutex_lock(&file->lock);
    result = lseek(file->fd, (off_t)offset, whence);
    pthread_mutex_unlock(&file->lock);
    return result < 0 ? -1 : (s64)result;
}

s64 kk_plat_file_size(KkPlatFile *file) {
    struct stat st;
    if (file == 0 || fstat(file->fd, &st) != 0) return -1;
    return (s64)st.st_size;
}

static void *async_read_main(void *arg) {
    KkPlatFileRead *read = (KkPlatFileRead *)arg;
    ssize_t n = pread(read->fd, read->dst, read->size, (off_t)read->offset);
    close(read->fd);
    pthread_mutex_lock(&read->lock);
    read->fd = -1;
    read->bytes_read = n < 0 ? 0u : (u32)n;
    read->status = n < 0 ? KK_PLAT_READ_FAILED : KK_PLAT_READ_DONE;
    read->done = 1;
    pthread_cond_broadcast(&read->ready);
    pthread_mutex_unlock(&read->lock);
    return 0;
}

KkPlatFileRead *kk_plat_file_read_async(KkPlatFile *file, u64 offset, void *dst, u32 size) {
    KkPlatFileRead *read;
    if (file == 0 || dst == 0 || offset > (u64)INT64_MAX) return 0;
    read = (KkPlatFileRead *)calloc(1, sizeof(*read));
    if (read == 0) return 0;
    read->fd = dup(file->fd);
    if (read->fd < 0) {
        free(read);
        return 0;
    }
    read->dst = dst;
    read->size = size;
    read->offset = offset;
    read->status = KK_PLAT_READ_PENDING;
    pthread_mutex_init(&read->lock, 0);
    pthread_cond_init(&read->ready, 0);
    if (pthread_create(&read->thread, 0, async_read_main, read) != 0) {
        close(read->fd);
        pthread_cond_destroy(&read->ready);
        pthread_mutex_destroy(&read->lock);
        free(read);
        return 0;
    }
    read->started = 1;
    return read;
}

s32 kk_plat_file_read_poll(KkPlatFileRead *read, u32 *bytes_read) {
    s32 status;
    if (read == 0) return KK_PLAT_READ_FAILED;
    pthread_mutex_lock(&read->lock);
    status = read->done ? read->status : KK_PLAT_READ_PENDING;
    if (read->done && bytes_read != 0) *bytes_read = read->bytes_read;
    pthread_mutex_unlock(&read->lock);
    return status;
}

s32 kk_plat_file_read_wait(KkPlatFileRead *read, u32 timeout_ms) {
    int rc = 0;
    if (read == 0) return KK_PLAT_READ_FAILED;
    pthread_mutex_lock(&read->lock);
    if (timeout_ms == KK_PLAT_WAIT_FOREVER) {
        while (!read->done && rc == 0)
            rc = pthread_cond_wait(&read->ready, &read->lock);
    } else {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += timeout_ms / 1000;
        deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
        if (deadline.tv_nsec >= 1000000000L) {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000L;
        }
        while (!read->done && rc == 0)
            rc = pthread_cond_timedwait(&read->ready, &read->lock, &deadline);
    }
    if (read->done) rc = read->status;
    else if (rc == ETIMEDOUT) rc = KK_PLAT_READ_PENDING;
    else if (rc != 0) rc = KK_PLAT_READ_FAILED;
    pthread_mutex_unlock(&read->lock);
    return rc;
}

void kk_plat_file_read_free(KkPlatFileRead *read) {
    if (read == 0) return;
    if (read->started) pthread_join(read->thread, 0);
    if (read->fd >= 0) close(read->fd);
    pthread_cond_destroy(&read->ready);
    pthread_mutex_destroy(&read->lock);
    free(read);
}

s32 kk_plat_file_stat(const char *path, s32 *is_directory, u64 *size) {
    char full[PATH_MAX];
    struct stat st;
    if (resolve_path(path, full, sizeof(full), 0) != 0 || stat(full, &st) != 0)
        return 0;
    if (is_directory != 0) *is_directory = S_ISDIR(st.st_mode) ? 1 : 0;
    if (size != 0) *size = (u64)st.st_size;
    return 1;
}

s32 kk_plat_file_make_dir(const char *path) {
    char full[PATH_MAX];
    struct stat st;
    if (resolve_path(path, full, sizeof(full), 0) != 0) return -1;
    if (mkdir(full, 0775) == 0) return 0;
    if (errno == EEXIST && stat(full, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
    return -1;
}

void kk_plat_file_log(const char *text) {
    if (text != 0) {
        fputs(text, stderr);
        fflush(stderr);
    }
}

KkPlatMutex *kk_plat_mutex_create(void) {
    KkPlatMutex *mutex = (KkPlatMutex *)calloc(1, sizeof(*mutex));
    pthread_mutexattr_t attr;
    if (mutex == 0) return 0;
    if (pthread_mutexattr_init(&attr) != 0) {
        free(mutex);
        return 0;
    }
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    if (pthread_mutex_init(&mutex->mutex, &attr) != 0) {
        pthread_mutexattr_destroy(&attr);
        free(mutex);
        return 0;
    }
    pthread_mutexattr_destroy(&attr);
    return mutex;
}

void kk_plat_mutex_destroy(KkPlatMutex *mutex) {
    if (mutex == 0) return;
    pthread_mutex_destroy(&mutex->mutex);
    free(mutex);
}

void kk_plat_mutex_lock(KkPlatMutex *mutex) {
    if (mutex != 0) pthread_mutex_lock(&mutex->mutex);
}

s32 kk_plat_mutex_try_lock(KkPlatMutex *mutex) {
    return mutex != 0 && pthread_mutex_trylock(&mutex->mutex) == 0;
}

void kk_plat_mutex_unlock(KkPlatMutex *mutex) {
    if (mutex != 0) pthread_mutex_unlock(&mutex->mutex);
}

void kk_plat_mem_status(KkPlatMemoryStatus *out) {
    long page_size, total_pages, free_pages;
    if (out == 0) return;
    page_size = sysconf(_SC_PAGESIZE);
    total_pages = sysconf(_SC_PHYS_PAGES);
    free_pages = sysconf(_SC_AVPHYS_PAGES);
    if (page_size < 0 || total_pages < 0 || free_pages < 0) {
        memset(out, 0, sizeof(*out));
        return;
    }
    out->total_bytes = (u64)page_size * (u64)total_pages;
    out->free_bytes = (u64)page_size * (u64)free_pages;
    out->total_virtual_bytes = out->total_bytes;
    out->free_virtual_bytes = out->free_bytes;
}

KkGuestCall kk_guest_find(u32 address) {
    const KkGuestFunction *functions;
    u32 count = 0, i;
    functions = kk_guest_runtime_functions(&count);
    for (i = 0; i < count; ++i)
        if (functions[i].address == address)
            return functions[i].call;
    return 0;
}

void kk_game_guest_unresolved(u32 address, KkGmCpu *cpu, u8 *base) {
    const KkGuestFunction *functions;
    KkGuestRegs regs;
    u32 count = 0, i;
    if (cpu == 0) {
        kk_plat_file_log("King Kong Android: unresolved guest call without CPU context\n");
        return;
    }
    memset(&regs, 0, sizeof(regs));
    for (i = 0; i < 11; ++i) regs.r[i] = cpu->r[i];
    regs.r13 = cpu->r[13];
    for (i = 0; i < 14; ++i) regs.f[i] = cpu->f[i];

    functions = kk_guest_runtime_functions(&count);
    for (i = 0; i < count; ++i) {
        if (functions[i].address == address && functions[i].call(&regs, base)) {
            for (u32 r = 0; r < 11; ++r) cpu->r[r] = regs.r[r];
            cpu->r[13] = regs.r13;
            for (u32 f = 0; f < 14; ++f) cpu->f[f] = regs.f[f];
            return;
        }
    }

    {
        char message[128];
        snprintf(message, sizeof(message), "King Kong Android: unimplemented guest address %08X\n", address);
        kk_plat_file_log(message);
    }
    cpu->r[3] = 0;
    cpu->f[1] = 0.0;
}
