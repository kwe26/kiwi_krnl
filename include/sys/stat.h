#ifndef _SYS_STAT_H
#define _SYS_STAT_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>

/* Kiwi has a single user (root) and no permission bits on disk: these
   exist so portable code compiles; stat() reports 0755 dirs, 0644 files. */
#define S_IFBLK  0060000
#define S_IFLNK  0120000
#define S_IFSOCK 0140000
#define S_ISBLK(m)  (((m) & S_IFMT) == S_IFBLK)
#define S_ISLNK(m)  (((m) & S_IFMT) == S_IFLNK)
#define S_ISSOCK(m) (((m) & S_IFMT) == S_IFSOCK)
#define S_ISUID 04000
#define S_ISGID 02000
#define S_ISVTX 01000
#define S_IRWXU 00700
#define S_IRUSR 00400
#define S_IWUSR 00200
#define S_IXUSR 00100
#define S_IRWXG 00070
#define S_IRGRP 00040
#define S_IWGRP 00020
#define S_IXGRP 00010
#define S_IRWXO 00007
#define S_IROTH 00004
#define S_IWOTH 00002
#define S_IXOTH 00001
#define S_IREAD  S_IRUSR
#define S_IWRITE S_IWUSR
#define S_IEXEC  S_IXUSR

struct stat {
    ino_t   st_ino;
    mode_t  st_mode;
    off_t   st_size;
    off_t   st_csize;   /* Kiwi: bytes held in RAM after compression */
    nlink_t st_nlink;
    time_t  st_mtime;
    /* POSIX fields Kiwi fills with fixed values */
    dev_t   st_dev, st_rdev;
    uid_t   st_uid;
    gid_t   st_gid;
    time_t  st_atime, st_ctime;
    blksize_t st_blksize;
    blkcnt_t  st_blocks;
};

__BEGIN_DECLS
int    stat(const char *path, struct stat *st);
int    lstat(const char *path, struct stat *st);
int    fstat(int fd, struct stat *st);
int    mkdir(const char *path, mode_t mode);
int    chmod(const char *path, mode_t mode);
int    fchmod(int fd, mode_t mode);
mode_t umask(mode_t mask);
int    mkfifo(const char *path, mode_t mode);
__END_DECLS
#endif
