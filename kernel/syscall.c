/* System call table.  User pointers are range-checked, then accessed
 * directly: faults on compressed or demand-zero pages are serviced. */
#include "kernel.h"
#include <kiwi/shm.h>
#include <sys/ioctl.h>

int pipe_create(struct file **rf, struct file **wf);
int pipe_read(struct file *f, uint8_t *buf, uint32_t n);
int pipe_write(struct file *f, const uint8_t *buf, uint32_t n);

int user_ok(const void *p, size_t n)
{
    uint32_t a = (uint32_t)p;
    uint32_t min = current && (current->compat_linux || current->compat_win32)
                 ? PAGE_SIZE : USER_BASE;
    return a >= min && a < USER_END && n <= USER_END - a;
}

int copy_from_user(void *dst, const void *usrc, size_t n)
{
    if (!user_ok(usrc, n))
        return -EFAULT;
    memcpy(dst, usrc, n);
    return 0;
}

int copy_to_user(void *udst, const void *src, size_t n)
{
    if (!user_ok(udst, n))
        return -EFAULT;
    memcpy(udst, src, n);
    return 0;
}

int copy_str_from_user(char *dst, const char *usrc, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (!user_ok(usrc + i, 1))
            return -EFAULT;
        dst[i] = usrc[i];
        if (!dst[i])
            return 0;
    }
    return -ENAMETOOLONG;
}

static struct file *getf(int fd)
{
    if (fd < 0 || fd >= NFD)
        return 0;
    return current->vm ? current->vm->fds[fd] : 0;
}

static int upath(char *dst, uint32_t up)
{
    return copy_str_from_user(dst, (const char *)up, 256);
}

static int sys_read(int fd, uint8_t *buf, uint32_t n)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (!user_ok(buf, n))
        return -EFAULT;
    int r;
    switch (f->type) {
    case F_CONSOLE:
        return tty_read((char *)buf, n);
    case F_FILE:
        if ((f->flags & O_ACCMODE) == O_WRONLY)
            return -EBADF;
        r = ramfs_rw(f->ino, f->off, buf, n, 0);
        if (r > 0)
            f->off += (uint32_t)r;
        return r;
    case F_PIPE_R:
        return pipe_read(f, buf, n);
    case F_DIR:
        return -EISDIR;
    case F_DEV: {
        const struct devops *d = dev_ops(f->dev);
        return d && d->read ? d->read(f, buf, n) : -EINVAL;
    }
    }
    return -EBADF;
}

static int sys_write(int fd, const uint8_t *buf, uint32_t n)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (!user_ok(buf, n))
        return -EFAULT;
    int r;
    switch (f->type) {
    case F_CONSOLE:
        console_write((const char *)buf, n);
        return (int)n;
    case F_FILE: {
        if ((f->flags & O_ACCMODE) == O_RDONLY)
            return -EBADF;
        if (f->flags & O_APPEND) {
            struct kiwi_stat st;
            ramfs_stat(f->ino, &st);
            f->off = st.size;
        }
        r = ramfs_rw(f->ino, f->off, (void *)buf, n, 1);
        if (r > 0)
            f->off += (uint32_t)r;
        return r;
    }
    case F_PIPE_W:
        r = pipe_write(f, buf, n);
        if (r == -EPIPE)
            current->killed = 13;       /* SIGPIPE */
        return r;
    case F_DEV: {
        const struct devops *d = dev_ops(f->dev);
        return d && d->write ? d->write(f, buf, n) : -EINVAL;
    }
    }
    return -EBADF;
}

static int sys_open(uint32_t upath_p, int flags)
{
    char path[256];
    int e = upath(path, upath_p);
    if (e < 0)
        return e;
    struct inode *ino = ramfs_lookup(path, current->cwd);
    if (ino && (flags & O_CREAT) && (flags & O_EXCL))
        return -EEXIST;
    if (!ino) {
        if (!(flags & O_CREAT))
            return -ENOENT;
        ino = ramfs_create(path, current->cwd, 0, &e);
        if (!ino)
            return e;
    }
    int dir = ramfs_isdir(ino), devno = ramfs_devno(ino);
    if (dir && (flags & O_ACCMODE) != O_RDONLY)
        return -EISDIR;
    if (!dir && (flags & O_DIRECTORY))
        return -ENOTDIR;
    struct file *f = kzalloc(sizeof *f);
    if (!f)
        return -ENOMEM;
    f->type = dir ? F_DIR : devno >= 0 ? F_DEV : F_FILE;
    f->dev = devno;
    f->refs = 1;
    f->flags = flags;
    f->ino = ino;
    if ((e = ramfs_open_inode(ino)) < 0) {
        kfree(f);
        return e;
    }
    if (devno >= 0) {
        const struct devops *d = dev_ops(devno);
        if (d && d->open && (e = d->open(f)) < 0) {
            ramfs_close_inode(ino);
            kfree(f);
            return e;
        }
    }
    if (!dir && (flags & O_TRUNC) && (flags & O_ACCMODE) != O_RDONLY)
        ramfs_truncate(ino, 0);
    int fd = fd_alloc(current, f);
    if (fd < 0)
        file_close(f);
    return fd;
}

static int sys_close(int fd)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (current->vm) current->vm->fds[fd] = 0;
    file_close(f);
    return 0;
}

static int sys_lseek(int fd, int off, int whence)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (f->type == F_DEV && whence == SEEK_SET && off >= 0)
        return (int)(f->off = (uint32_t)off);
    if (f->type != F_FILE)
        return -ESPIPE;
    struct kiwi_stat st;
    ramfs_stat(f->ino, &st);
    int base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (int)f->off :
               whence == SEEK_END ? (int)st.size : -1;
    if (base < 0 || base + off < 0)
        return -EINVAL;
    f->off = (uint32_t)(base + off);
    return (int)f->off;
}

static int sys_fstat(int fd, struct kiwi_stat *ust)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    struct kiwi_stat st;
    memset(&st, 0, sizeof st);
    if (f->ino)
        ramfs_stat(f->ino, &st);
    else
        st.mode = f->type == F_CONSOLE ? S_IFCHR | 0620 : S_IFIFO | 0600;
    return copy_to_user(ust, &st, sizeof st);
}

static int sys_stat(uint32_t up, struct kiwi_stat *ust)
{
    char path[256];
    int e = upath(path, up);
    if (e < 0)
        return e;
    struct inode *ino = ramfs_lookup(path, current->cwd);
    if (!ino)
        return -ENOENT;
    struct kiwi_stat st;
    ramfs_stat(ino, &st);
    return copy_to_user(ust, &st, sizeof st);
}

static int sys_readdir(int fd, uint32_t idx, struct kiwi_dirent *ude)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (f->type != F_DIR)
        return -ENOTDIR;
    struct kiwi_dirent de;
    memset(&de, 0, sizeof de);
    int r = ramfs_readdir(f->ino, idx, &de);
    if (r == 1 && copy_to_user(ude, &de, sizeof de) < 0)
        return -EFAULT;
    return r;
}

static int sys_mkdir(uint32_t up)
{
    char path[256];
    int e = upath(path, up);
    if (e < 0)
        return e;
    ramfs_create(path, current->cwd, 1, &e);
    return e;
}

static int sys_unlink(uint32_t up)
{
    char path[256];
    int e = upath(path, up);
    return e < 0 ? e : ramfs_unlink(path, current->cwd);
}

static int sys_rename(uint32_t ua, uint32_t ub)
{
    char a[256], b[256];
    int e;
    if ((e = upath(a, ua)) < 0 || (e = upath(b, ub)) < 0)
        return e;
    return ramfs_rename(a, b, current->cwd);
}

static int sys_chdir(uint32_t up)
{
    char path[256], norm[256];
    int e = upath(path, up);
    if (e < 0)
        return e;
    struct inode *ino = ramfs_lookup(path, current->cwd);
    if (!ino)
        return -ENOENT;
    if (!ramfs_isdir(ino))
        return -ENOTDIR;
    if ((e = path_normalize(path, current->cwd, norm, sizeof norm)) < 0)
        return e;
    strlcpy(current->cwd, norm, sizeof current->cwd);
    return 0;
}

static int sys_getcwd(char *ubuf, uint32_t n)
{
    uint32_t l = strlen(current->cwd) + 1;
    if (l > n)
        return -ERANGE;
    return copy_to_user(ubuf, current->cwd, l) < 0 ? -EFAULT : (int)l;
}

static int sys_ioctl(int fd, int req, uint32_t arg)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (req == FIONBIO) {
        if (arg) f->flags |= O_NONBLOCK;
        else f->flags &= ~O_NONBLOCK;
        return 0;
    }
    if (f->type == F_DEV) {
        const struct devops *d = dev_ops(f->dev);
        return d && d->ioctl ? d->ioctl(f, req, arg) : -ENOTTY;
    }
    if (f->type != F_CONSOLE)
        return -ENOTTY;
    return tty_ioctl(req, arg);
}

static int sys_kzctl(int op, uint32_t arg)
{
    switch (op) {
    case KZ_SET_BUDGET:
        zram_set_budget(arg);
        return (int)zram_budget;
    case KZ_GET_BUDGET:
        return (int)zram_budget;
    case KZ_COMPRESS_ALL:
        return zram_compress_all();
    case KZ_SET_PROACTIVE:
        zram_proactive = arg;
        return 0;
    }
    return -EINVAL;
}

static int sys_sleep(uint32_t ms)
{
    current->wake_tick = ticks + (ms + 9) / 10 + 1;
    current->wait_chan = &current->wake_tick;
    current->state = P_BLOCKED;
    schedule();
    current->wait_chan = 0;
    return current->killed ? -EINTR : 0;
}

static int sys_uname(struct kiwi_utsname *u)
{
    struct kiwi_utsname k;
    memset(&k, 0, sizeof k);
    strlcpy(k.sysname, KIWI_NAME, sizeof k.sysname);
    strlcpy(k.nodename, "kiwi", sizeof k.nodename);
    strlcpy(k.release, KIWI_RELEASE, sizeof k.release);
    strlcpy(k.version, "zram+ramfs-lz " __DATE__ " " __TIME__, sizeof k.version);
    strlcpy(k.machine, "i686", sizeof k.machine);
    return copy_to_user(u, &k, sizeof k);
}

static int sys_dup2(int oldfd, int newfd)
{
    struct file *f = getf(oldfd);
    if (!f || newfd < 0 || newfd >= NFD)
        return -EBADF;
    if (oldfd == newfd)
        return newfd;
    if (!current->vm)
        return -ENOMEM;
    if (current->vm->fds[newfd])
        file_close(current->vm->fds[newfd]);
    current->vm->fds[newfd] = file_dup(f);
    return newfd;
}

static int sys_dup(int fd)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    int n = fd_alloc(current, f);
    if (n >= 0)
        file_dup(f);
    return n;
}

static int sys_pipe(int *ufds)
{
    struct file *rf, *wf;
    if (!user_ok(ufds, 8))
        return -EFAULT;
    int e = pipe_create(&rf, &wf);
    if (e < 0)
        return e;
    int a = fd_alloc(current, rf);
    int b = a >= 0 ? fd_alloc(current, wf) : -EMFILE;
    if (b < 0) {
        if (a >= 0)
            current->vm->fds[a] = 0;
        file_close(rf);
        file_close(wf);
        return -EMFILE;
    }
    int fds[2] = { a, b };
    return copy_to_user(ufds, fds, sizeof fds);
}

static int sys_spawn(const struct kiwi_spawn *usp)
{
    struct kiwi_spawn sp;
    if (copy_from_user(&sp, usp, sizeof sp) < 0)
        return -EFAULT;
    return proc_spawn(&sp);
}

static int sys_setpgid(int pid, int pgid)
{
    struct proc *p = pid ? proc_by_pid(pid) : current;
    if (!p)
        return -ESRCH;
    p->pgid = pgid ? pgid : p->pid;
    return 0;
}

static int sys_ftruncate(int fd, uint32_t len)
{
    struct file *f = getf(fd);
    if (!f)
        return -EBADF;
    if (f->type == F_DEV && f->dev == DEV_SHM) {       /* size a shm segment */
        int r = dev_ops(DEV_SHM)->ioctl(f, SHM_RESIZE, len);
        return r < 0 ? r : 0;
    }
    if (f->type != F_FILE || (f->flags & O_ACCMODE) == O_RDONLY)
        return -EINVAL;
    return ramfs_truncate(f->ino, len);
}

/* Built-in Linux translation; active only while a compatd driver is running. */
int compatd_running(void)
{
    for (int i = 1; i < NPROC; i++) {
        struct proc *p = &procs[i];
        if ((p->state == P_READY || p->state == P_BLOCKED) && !p->killed && !strcmp(p->name, "compatd")) return 1;
    }
    return 0;
}

static int sys_set_compat(int mode)
{
    if (mode & ~(KIWI_COMPAT_LINUX | KIWI_COMPAT_TRACE | KIWI_COMPAT_WIN32)) return -EINVAL;
    /* Driver removal immediately disables Linux translation. */
    if ((mode & KIWI_COMPAT_LINUX) && !compatd_running()) return -ENODEV;
    current->compat_linux = !!(mode & KIWI_COMPAT_LINUX);
    current->compat_trace = current->compat_linux && !!(mode & KIWI_COMPAT_TRACE);
    current->compat_win32 = !!(mode & KIWI_COMPAT_WIN32);
    return 0;
}

struct linux_stat {
    uint32_t st_dev, st_ino; uint16_t st_mode, st_nlink, st_uid, st_gid;
    uint32_t st_rdev, st_size, st_blksize, st_blocks, st_atime, st_atime_nsec, st_mtime, st_mtime_nsec, st_ctime, st_ctime_nsec, __unused4, __unused5;
};
struct iovec { uint32_t base, len; };
struct linux_timeval { int32_t sec, usec; };
enum {
    LINUX_F_DUPFD = 0, LINUX_F_GETFD = 1, LINUX_F_SETFD = 2,
    LINUX_F_GETFL = 3, LINUX_F_SETFL = 4, LINUX_F_DUPFD_CLOEXEC = 1030
};
struct linux_dirent {
    uint32_t ino, off;
    uint16_t reclen;
    char name[1];
} __attribute__((packed));

static int linux_stat_to_user(struct kiwi_stat *k, struct linux_stat *u)
{
    if (!user_ok(u, sizeof *u)) return -EFAULT;
    struct linux_stat s; memset(&s, 0, sizeof s); s.st_dev=1; s.st_ino=k->ino; s.st_mode=(uint16_t)k->mode; s.st_nlink=(uint16_t)k->nlink;
    s.st_size=k->size; s.st_blksize=4096; s.st_blocks=(k->csize+511)/512; s.st_atime=s.st_mtime=s.st_ctime=k->mtime;
    memcpy(u, &s, sizeof s); return 0;
}

/* Enough of the traditional descriptor interface for static BusyBox-style
 * command-line tools: duplicated descriptors, non-blocking flag queries and
 * directory enumeration.  Kiwi does not have descriptor-local CLOEXEC state,
 * so that flag is accepted as a no-op. */
static int linux_fcntl(int fd, int cmd, uint32_t arg)
{
    struct file *f = getf(fd);
    if (!f) return -EBADF;
    switch (cmd) {
    case LINUX_F_DUPFD:
    case LINUX_F_DUPFD_CLOEXEC:
        if (arg >= NFD) return -EINVAL;
        for (uint32_t n = arg; n < NFD; n++)
            if (!current->vm->fds[n]) {
                current->vm->fds[n] = file_dup(f);
                return (int)n;
            }
        return -EMFILE;
    case LINUX_F_GETFD: return 0;
    case LINUX_F_SETFD: return 0;
    case LINUX_F_GETFL: return f->flags;
    case LINUX_F_SETFL:
        f->flags = (f->flags & ~(O_NONBLOCK | O_APPEND)) | (arg & (O_NONBLOCK | O_APPEND));
        return 0;
    default: return -EINVAL;
    }
}

static int linux_getdents(int fd, uint32_t ubuf, uint32_t count)
{
    struct file *f = getf(fd);
    if (!f) return -EBADF;
    if (f->type != F_DIR) return -ENOTDIR;
    struct kiwi_dirent kd;
    memset(&kd, 0, sizeof kd);
    int r = ramfs_readdir(f->ino, f->off, &kd);
    if (r <= 0) return r;
    uint32_t name_len = (uint32_t)strlen(kd.d_name) + 1;
    uint32_t rec = (10 + name_len + 3) & ~3u;
    if (count < rec || !user_ok((void *)ubuf, rec)) return -EINVAL;
    struct linux_dirent *ld = (struct linux_dirent *)kmalloc(rec);
    if (!ld) return -ENOMEM;
    memset(ld, 0, rec);
    ld->ino = kd.d_ino;
    ld->off = ++f->off;
    ld->reclen = (uint16_t)rec;
    memcpy(ld->name, kd.d_name, name_len);
    int er = copy_to_user((void *)ubuf, ld, rec);
    kfree(ld);
    return er < 0 ? er : (int)rec;
}

/* Linux i386 ABI translation; active only while compatd is running. */
struct linux_utsname { char sysname[65], nodename[65], release[65], version[65], machine[65], domainname[65]; };
struct linux_timespec { int32_t sec, nsec; };

static int linux_uname(struct linux_utsname *u)
{
    if (!user_ok(u, sizeof *u)) return -EFAULT; memset(u, 0, sizeof *u);
    strlcpy(u->sysname, KIWI_NAME, sizeof u->sysname); strlcpy(u->nodename, "kiwi", sizeof u->nodename);
    strlcpy(u->release, KIWI_RELEASE, sizeof u->release); strlcpy(u->version, "kiwi-linux-compat", sizeof u->version); strlcpy(u->machine, "i686", sizeof u->machine); return 0;
}

static int linux_brk(uint32_t addr)
{
    if (!current->vm) return -ENOMEM;
    if (!addr) return (int)current->vm->brk;
    if (addr < current->vm->heap_start || addr > MMAP_BASE) return (int)current->vm->brk;
    int delta = (int)(addr - current->vm->brk); (void)proc_sbrk(delta); return (int)current->vm->brk;
}

static const char *linux_name(uint32_t nr)
{
    switch (nr) {
    case 1: return "exit"; case 2: return "fork"; case 3: return "read"; case 4: return "write"; case 5: return "open"; case 6: return "close";
    case 7: return "waitpid"; case 10: return "unlink"; case 11: return "execve"; case 12: return "chdir"; case 13: return "time"; case 19: return "lseek";
    case 20: return "getpid"; case 24: return "getuid"; case 33: return "access"; case 37: return "kill"; case 38: return "rename"; case 39: return "mkdir"; case 40: return "rmdir";
    case 41: return "dup"; case 42: return "pipe"; case 45: return "brk"; case 47: return "getgid"; case 49: return "geteuid"; case 50: return "getegid"; case 54: return "ioctl";
    case 63: return "dup2"; case 64: return "getppid"; case 91: return "munmap"; case 122: return "uname"; case 125: return "mprotect"; case 162: return "nanosleep";
    case 183: return "getcwd"; case 224: return "gettid"; case 240: return "futex"; case 243: return "set_thread_area"; case 252: return "exit_group"; case 258: return "set_tid_address"; default: return "linux";
    }
}

static uint32_t linux_to_kiwi(uint32_t nr)
{
    switch (nr) {
    case 1: return SYS_exit; case 2: return SYS_fork; case 3: return SYS_read; case 4: return SYS_write; case 5: return SYS_open; case 6: return SYS_close;
    case 7: return SYS_waitpid; case 10: return SYS_unlink; case 11: return SYS_execve; case 12: return SYS_chdir; case 13: return SYS_time; case 19: return SYS_lseek;
    case 20: return SYS_getpid; case 37: return SYS_kill; case 38: return SYS_rename; case 39: return SYS_mkdir; case 40: return SYS_unlink; case 41: return SYS_dup; case 42: return SYS_pipe;
    case 45: return SYS_sbrk; case 54: return SYS_ioctl; case 63: return SYS_dup2; case 64: return SYS_getppid; case 91: return SYS_munmap; case 122: return SYS_uname;
    case 162: return SYS_sleep; case 183: return SYS_getcwd; case 252: return SYS_exit; default: return UINT32_MAX;
    }
}

static const char *kiwi_name(uint32_t nr)
{
    if (nr == UINT32_MAX) return "kernel-local";
    switch (nr) {
    case SYS_exit: return "exit"; case SYS_fork: return "fork"; case SYS_read: return "read"; case SYS_write: return "write"; case SYS_open: return "open"; case SYS_close: return "close";
    case SYS_waitpid: return "waitpid"; case SYS_execve: return "execve"; case SYS_chdir: return "chdir"; case SYS_time: return "time"; case SYS_lseek: return "lseek"; case SYS_getpid: return "getpid";
    case SYS_mkdir: return "mkdir"; case SYS_unlink: return "unlink"; case SYS_rename: return "rename"; case SYS_dup: return "dup"; case SYS_pipe: return "pipe"; case SYS_sbrk: return "sbrk"; case SYS_ioctl: return "ioctl";
    case SYS_dup2: return "dup2"; case SYS_getppid: return "getppid"; case SYS_uname: return "uname"; case SYS_munmap: return "munmap"; case SYS_sleep: return "sleep"; case SYS_kill: return "kill"; case SYS_getcwd: return "getcwd"; default: return "kiwi";
    }
}

static void linux_trace(uint32_t linux_nr, uint32_t a, uint32_t b, uint32_t c, int result)
{
    if (!current || !current->compat_trace) return;
    uint32_t knr = linux_to_kiwi(linux_nr); compat_trace_record(linux_nr, knr, linux_name(linux_nr), kiwi_name(knr), a, b, c, result);
}

static void linux_dispatch(struct regs *r)
{
    uint32_t linux_nr = r->eax, a = r->ebx, b = r->ecx, c = r->edx; int ret = -ENOSYS;
    switch (linux_nr) {
    case 1: linux_trace(linux_nr,a,b,c,0); do_exit((int)(a&0xff)<<8);
    case 2: ret=proc_fork(r); break;
    case 3: ret=sys_read((int)a,(uint8_t*)b,c); break;
    case 4: ret=sys_write((int)a,(const uint8_t*)b,c); break;
    case 5: ret=sys_open(a,(int)b); break;
    case 6: ret=sys_close((int)a); break;
    case 7: ret=proc_waitpid((int)a,(int*)b,(int)c); break;
    case 10: ret=sys_unlink(a); break;
    case 11: { char path[256]; ret=upath(path,a); if(ret==0)ret=proc_execve(r,path,(char*const*)b); break; }
    case 12: { char path[256]; ret=upath(path,a); if(ret==0)ret=sys_chdir(a); break; }
    case 13: { int32_t sec=(int32_t)(boot_epoch+ticks/HZ); ret=(int)sec; if(a)copy_to_user((void*)a,&sec,sizeof sec); break; }
    case 19: ret=sys_lseek((int)a,(int)b,(int)c); break;
    case 20: ret=current->pid; break;
    case 24: case 47: case 49: case 50: ret=0; break;
    case 8: ret=sys_open(a,O_WRONLY|O_CREAT|O_TRUNC); break;                 /* creat */
    case 15: case 16: case 94: case 95: case 182: ret=0; break;                    /* chmod/chown/etc. */
    case 33: { struct kiwi_stat ks; ret=(sys_stat(a,&ks)==0)?0:-ENOENT; break; } /* access */
    case 43: ret=0; break;                                                     /* times */
    case 60: ret=0; break;                                                     /* umask */
    case 37: { if((int)a<0){proc_kill_pgrp(-(int)a);ret=0;}else ret=proc_kill(a,(int)b); break; }
    case 38: ret=sys_rename(a,b); break;
    case 39: ret=sys_mkdir(a); break;
    case 40: ret=sys_unlink(a); break;
    case 41: ret=sys_dup((int)a); break;
    case 42: { int fds[2]; int er=sys_pipe(fds); if(er==0)er=copy_to_user((void*)a,fds,8); ret=er; break; }
    case 45: ret=linux_brk(a); break;
    case 54: ret=sys_ioctl((int)a,(int)b,c); break;
    case 55: ret=linux_fcntl((int)a,(int)b,c); break;
    case 66: current->pgid=current->pid; ret=current->pgid; break;           /* setsid */
    case 85: case 305: ret=-ENOSYS; break;                                   /* no symlinks */
    case 93: case 194: ret=sys_ftruncate((int)a,b); break;
    case 141: ret=linux_getdents((int)a,b,c); break;
    case 145: ret=linux_getdents((int)a,b,c); break;                          /* getdents64 */
    case 106: case 107: { struct kiwi_stat ks; struct linux_stat ls; int er=sys_stat(a,&ks); ret=er==0?linux_stat_to_user(&ks,&ls):er; break; }
    case 108: { struct kiwi_stat ks; struct linux_stat ls; int er=sys_fstat((int)a,&ks); ret=er==0?linux_stat_to_user(&ks,&ls):er; break; }
    case 118: case 148: ret=0; break;                                         /* fsync/fdatasync */
    case 63: ret=sys_dup2((int)a,(int)b); break;
    case 64: ret=current->ppid; break;
    case 122: ret=linux_uname((struct linux_utsname*)a); break;
    case 125: ret=0; break;
    case 91: ret=sys_munmap(a,b); break;
    case 162: { struct linux_timespec ts; if(copy_from_user(&ts,(const void*)a,sizeof ts)<0){ret=-EFAULT;break;} uint32_t ms=(uint32_t)ts.sec*1000u+(uint32_t)ts.nsec/1000000u; ret=sys_sleep(ms); break; }
    case 183: ret=sys_getcwd((char*)a,b); break;
    case 195: case 197: { struct kiwi_stat ks; struct linux_stat ls; int er;
        er = linux_nr == 195 ? sys_stat(a,&ks) : sys_fstat((int)a,&ks);
        ret = er == 0 ? linux_stat_to_user(&ks,&ls) : er; break; }
    case 224: ret=current->pid; break;
    case 295: /* openat: ramfs has one process cwd, so AT_FDCWD is supported. */
        ret = ((int)a == -100) ? sys_open(b,(int)c) : -ENOSYS; break;
    case 132: ret=current->pgid; break;
    case 240: ret=0; break;
    case 252: linux_trace(linux_nr,a,b,c,0); do_exit((int)(a&0xff)<<8);
    case 258: ret=0; break; case 243: ret=0; break;
    }
    r->eax=(uint32_t)ret; linux_trace(linux_nr,a,b,c,ret);
}

/* SYS_panic: stop the machine on request (crash-path testing) */
static int sys_panic(uint32_t code, uint32_t umsg)
{
    char msg[160];
    msg[0] = 0;
    if (umsg && copy_str_from_user(msg, (const char *)umsg, sizeof msg) < 0)
        return -EFAULT;
    switch (code) {
    case KP_TEST_PAGE_FAULT:
        /* below USER_BASE and above RAM: not mapped unless RAM >= 1GB */
        (void)*(volatile uint32_t *)0x3FFFFBADu;
        break;
    case KP_TEST_INVALID_OPCODE:
        __asm__ volatile("ud2");
        break;
    case KP_TEST_DIVIDE_ERROR: {
        volatile uint32_t zero = 0;
        __asm__ volatile("divl %1" :: "a"(1), "r"(zero), "d"(0));
        break;
    }
    }
    if (code == 0 || code >= KP_TEST_PAGE_FAULT)
        code = KP_MANUALLY_INITIATED_CRASH;
    kpanic(code, 0, "%s[%d] requested a crash%s%s", current->name, current->pid,
           msg[0] ? ": " : "", msg);
}

void syscall_dispatch(struct regs *r)
{
    uint32_t a = r->ebx, b = r->ecx, c = r->edx, d = r->esi;
    int ret;
    if (current->compat_linux) {
        if (!compatd_running()) do_exit(9);
        linux_dispatch(r);
        return;
    }
    if (current->uid && (r->eax == SYS_iopl || r->eax == SYS_portio ||
        r->eax == SYS_panic || r->eax == SYS_peek || r->eax == SYS_kzctl ||
        r->eax == SYS_poweroff || r->eax == SYS_set_compat)) {
        r->eax = -EPERM;
        return;
    }
    switch (r->eax) {
    case SYS_exit:     do_exit((int)((a & 0xff) << 8));
    case SYS_fork:     ret = proc_fork(r); break;
    case SYS_read:     ret = sys_read((int)a, (uint8_t *)b, c); break;
    case SYS_write:    ret = sys_write((int)a, (const uint8_t *)b, c); break;
    case SYS_open:     ret = sys_open(a, (int)b); break;
    case SYS_close:    ret = sys_close((int)a); break;
    case SYS_waitpid:  ret = proc_waitpid((int)a, (int *)b, (int)c); break;
    case SYS_execve: {
        char path[256];
        ret = upath(path, a);
        if (ret == 0)
            ret = proc_execve(r, path, (char *const *)b);
        if (ret == 0)
            return;                     /* registers already replaced */
        break;
    }
    case SYS_getpid:   ret = current->pid; break;
    case SYS_sbrk:     ret = proc_sbrk((int)a); break;
    case SYS_lseek:    ret = sys_lseek((int)a, (int)b, (int)c); break;
    case SYS_stat:     ret = sys_stat(a, (struct kiwi_stat *)b); break;
    case SYS_fstat:    ret = sys_fstat((int)a, (struct kiwi_stat *)b); break;
    case SYS_readdir:  ret = sys_readdir((int)a, b, (struct kiwi_dirent *)c); break;
    case SYS_mkdir:    ret = sys_mkdir(a); break;
    case SYS_unlink:   ret = sys_unlink(a); break;
    case SYS_chdir:    ret = sys_chdir(a); break;
    case SYS_getcwd:   ret = sys_getcwd((char *)a, b); break;
    case SYS_uptime:   ret = (int)(ticks * (1000 / HZ)); break;
    case SYS_ioctl:    ret = sys_ioctl((int)a, (int)b, c); break;
    case SYS_kzstat: {
        struct kiwi_kzstat st;
        zram_stat(&st);
        ret = copy_to_user((void *)a, &st, sizeof st);
        break;
    }
    case SYS_kzctl:    ret = sys_kzctl((int)a, b); break;
    case SYS_sleep:    ret = sys_sleep(a); break;
    case SYS_uname:    ret = sys_uname((struct kiwi_utsname *)a); break;
    case SYS_rename:   ret = sys_rename(a, b); break;
    case SYS_dup2:     ret = sys_dup2((int)a, (int)b); break;
    case SYS_pipe:     ret = sys_pipe((int *)a); break;
    case SYS_ps:       ret = proc_list((struct kiwi_procinfo *)a, (int)b); break;
    case SYS_kill:
        if ((int)a < 0) {
            proc_kill_pgrp(-(int)a);
            ret = 0;
        } else {
            ret = proc_kill((int)a, (int)b);
        }
        break;
    case SYS_time:     ret = (int)(boot_epoch + ticks / HZ); break;
    case SYS_getppid:  ret = current->ppid; break;
    case SYS_spawn:    ret = sys_spawn((const struct kiwi_spawn *)a); break;
    case SYS_setpgid:  ret = sys_setpgid((int)a, (int)b); break;
    case SYS_dup:      ret = sys_dup((int)a); break;
    case SYS_poweroff: poweroff();
    case SYS_ftruncate: ret = sys_ftruncate((int)a, b); break;
    case SYS_mmap:     ret = sys_mmap((const struct kiwi_mmap *)a); break;
    case SYS_munmap:   ret = sys_munmap(a, b); break;
    case SYS_portio:   ret = sys_portio((int)a, b, c); break;
    case SYS_iopl:
        if (a > 3) {
            ret = -EINVAL;
        } else {
            /* IOPL lives in EFLAGS: in/out become legal in ring 3 */
            r->eflags = (r->eflags & ~0x3000u) | (a << 12);
            current->iopl = (int)a;
            ret = 0;
        }
        break;
    case SYS_kinfo:    ret = sys_kinfo((int)a, (int)b, (uint8_t *)c, d); break;
    case SYS_peek:     ret = sys_peek(a, (uint8_t *)b, c); break;
    case SYS_panic:    ret = sys_panic(a, b); break;
    case SYS_thread:   ret = proc_thread_create(a, b, c, d); break;
    case SYS_futex:    ret = proc_futex((uint32_t *)a, (int)b, c, d); break;
    case SYS_set_tls:  ret = proc_set_thread_area(a); break;
    case SYS_mprotect: ret = proc_mprotect(a, b, (int)c); break;
    case SYS_gettid:   ret = current->pid; break;
    case SYS_account: ret = account_call(a, b, (struct kiwi_account *)c); break;
    case SYS_set_compat: ret = sys_set_compat((int)a); break;
    default:           ret = -ENOSYS;
    }
    r->eax = (uint32_t)ret;
}
