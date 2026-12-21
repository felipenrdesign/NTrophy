#include "fakefs.h"

#include <stdlib.h>
#include <string.h>

void fakefs_init(fakefs_t *fs)
{
    memset(fs, 0, sizeof *fs);
    fs->space_left = -1;
}

void fakefs_free(fakefs_t *fs)
{
    for (int i = 0; i < FAKEFS_FILES; i++)
        free(fs->files[i].data);
    memset(fs, 0, sizeof *fs);
}

void fakefs_reboot(fakefs_t *fs)
{
    memset(fs->handles, 0, sizeof fs->handles);
    fs->crash_at = 0;
    fs->ops = 0;
    fs->crashed = 0;
}

void fakefs_copy(fakefs_t *dst, const fakefs_t *src)
{
    fakefs_init(dst);
    dst->space_left = src->space_left;
    dst->read_only = src->read_only;
    for (int i = 0; i < FAKEFS_FILES; i++) {
        if (!src->files[i].used)
            continue;
        dst->files[i] = src->files[i];
        dst->files[i].data = malloc(FAKEFS_FILE_MAX);
        memcpy(dst->files[i].data, src->files[i].data, src->files[i].size);
    }
}

static int find(const fakefs_t *fs, const char *name)
{
    for (int i = 0; i < FAKEFS_FILES; i++)
        if (fs->files[i].used && strcmp(fs->files[i].name, name) == 0)
            return i;
    return -1;
}

static int create(fakefs_t *fs, const char *name)
{
    for (int i = 0; i < FAKEFS_FILES; i++) {
        if (!fs->files[i].used) {
            fs->files[i].used = 1;
            strncpy(fs->files[i].name, name, FAKEFS_NAME - 1);
            fs->files[i].name[FAKEFS_NAME - 1] = '\0';
            if (fs->files[i].data == NULL)
                fs->files[i].data = malloc(FAKEFS_FILE_MAX);
            fs->files[i].size = 0;
            return i;
        }
    }
    return -1;
}

int fakefs_put(fakefs_t *fs, const char *name, const void *data, size_t size)
{
    int i = find(fs, name);
    if (i < 0)
        i = create(fs, name);
    if (i < 0 || size > FAKEFS_FILE_MAX)
        return -1;
    memcpy(fs->files[i].data, data, size);
    fs->files[i].size = size;
    return 0;
}

const uint8_t *fakefs_get(const fakefs_t *fs, const char *name, size_t *size)
{
    int i = find(fs, name);
    if (i < 0)
        return NULL;
    if (size)
        *size = fs->files[i].size;
    return fs->files[i].data;
}

int fakefs_exists(const fakefs_t *fs, const char *name)
{
    return find(fs, name) >= 0;
}

void fakefs_del(fakefs_t *fs, const char *name)
{
    int i = find(fs, name);
    if (i >= 0)
        fs->files[i].used = 0;
}

/* Conta a operação; 1 = esta é a que cai, -1 = já caiu, 0 = normal. */
static int tick(fakefs_t *fs)
{
    if (fs->crashed)
        return -1;
    fs->ops++;
    if (fs->crash_at > 0 && fs->ops == fs->crash_at) {
        fs->crashed = 1;
        return 1;
    }
    return 0;
}

static nt_file_t op_open(void *user, const char *path, uint32_t mode)
{
    fakefs_t *fs = user;
    int t = tick(fs);
    if (t != 0)
        return -1;
    int writing = (mode & (NT_FILE_WRITE | NT_FILE_APPEND)) != 0;
    if (writing && fs->read_only)
        return -1;
    int i = find(fs, path);
    if (i < 0) {
        if (!(mode & NT_FILE_CREATE))
            return -1;
        i = create(fs, path);
        if (i < 0)
            return -1;
    }
    if (mode & NT_FILE_TRUNC)
        fs->files[i].size = 0;
    for (int h = 0; h < FAKEFS_HANDLES; h++) {
        if (!fs->handles[h].used) {
            fs->handles[h].used = 1;
            fs->handles[h].file = i;
            fs->handles[h].mode = mode;
            fs->handles[h].pos = (mode & NT_FILE_APPEND) ? fs->files[i].size : 0;
            return h;
        }
    }
    return -1;
}

static fakefs_handle_t *handle(fakefs_t *fs, nt_file_t f)
{
    if (f < 0 || f >= FAKEFS_HANDLES || !fs->handles[f].used)
        return NULL;
    return &fs->handles[f];
}

static int32_t op_read(void *user, nt_file_t f, void *buf, uint32_t len)
{
    fakefs_t *fs = user;
    if (tick(fs) != 0)
        return -1;
    fakefs_handle_t *h = handle(fs, f);
    if (h == NULL)
        return -1;
    fakefs_file_t *file = &fs->files[h->file];
    size_t avail = file->size > h->pos ? file->size - h->pos : 0;
    size_t n = len < avail ? len : avail;
    memcpy(buf, file->data + h->pos, n);
    h->pos += n;
    return (int32_t)n;
}

static int32_t op_write(void *user, nt_file_t f, const void *buf, uint32_t len)
{
    fakefs_t *fs = user;
    int t = tick(fs);
    if (t < 0)
        return -1;
    fakefs_handle_t *h = handle(fs, f);
    if (h == NULL)
        return -1;
    fakefs_file_t *file = &fs->files[h->file];
    size_t n = len;
    if (t == 1)
        n = len / 2;   /* queda no meio da escrita */
    if (fs->space_left >= 0 && (long)n > fs->space_left)
        n = (size_t)fs->space_left;
    if (h->pos + n > FAKEFS_FILE_MAX)
        return -1;
    memcpy(file->data + h->pos, buf, n);
    h->pos += n;
    if (h->pos > file->size)
        file->size = h->pos;
    if (fs->space_left >= 0)
        fs->space_left -= (long)n;
    if (t == 1)
        return -1;
    return n == 0 && len > 0 ? -1 : (int32_t)n;
}

static int32_t op_close(void *user, nt_file_t f)
{
    fakefs_t *fs = user;
    fakefs_handle_t *h = handle(fs, f);
    if (h == NULL)
        return -1;
    h->used = 0;
    return tick(fs) != 0 ? -1 : 0;
}

static int32_t op_rename(void *user, const char *from, const char *to)
{
    fakefs_t *fs = user;
    if (tick(fs) != 0 || fs->read_only)
        return -1;
    int i = find(fs, from);
    if (i < 0 || find(fs, to) >= 0)
        return -1;
    strncpy(fs->files[i].name, to, FAKEFS_NAME - 1);
    return 0;
}

static int32_t op_remove(void *user, const char *path)
{
    fakefs_t *fs = user;
    if (tick(fs) != 0 || fs->read_only)
        return -1;
    int i = find(fs, path);
    if (i < 0)
        return -1;
    fs->files[i].used = 0;
    return 0;
}

static uint32_t op_time(void *user)
{
    (void)user;
    return 0;
}

void fakefs_platform(fakefs_t *fs, nt_platform_t *p)
{
    memset(p, 0, sizeof *p);
    p->abi = NT_PLATFORM_ABI;
    p->user = fs;
    p->time_us = op_time;
    p->file_open = op_open;
    p->file_read = op_read;
    p->file_write = op_write;
    p->file_close = op_close;
    p->file_rename = op_rename;
    p->file_remove = op_remove;
}
