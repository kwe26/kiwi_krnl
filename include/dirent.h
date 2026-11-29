#ifndef _DIRENT_H
#define _DIRENT_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>
struct dirent {
    uint32_t d_ino;
    uint32_t d_type;     /* DT_DIR, DT_REG, DT_CHR, DT_FIFO */
    uint32_t d_size;
    uint32_t d_csize;    /* Kiwi: compressed size in RAM */
    char     d_name[64];
};
typedef struct _kiwi_dir DIR;
__BEGIN_DECLS
DIR           *opendir(const char *path);
DIR           *fdopendir(int fd);
struct dirent *readdir(DIR *d);
int            closedir(DIR *d);
void           rewinddir(DIR *d);
long           telldir(DIR *d);
void           seekdir(DIR *d, long pos);
int            dirfd(DIR *d);
int            scandir(const char *path, struct dirent ***list,
                       int (*filter)(const struct dirent *),
                       int (*cmp)(const struct dirent **, const struct dirent **));
int            alphasort(const struct dirent **a, const struct dirent **b);
__END_DECLS
#endif
