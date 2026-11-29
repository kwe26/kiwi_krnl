#ifndef _PWD_H
#define _PWD_H
#include <sys/cdefs.h>
#include <sys/types.h>
/* Kiwi is single-user: the database holds root (uid 0, home /root). */
struct passwd {
    char *pw_name, *pw_passwd;
    uid_t pw_uid;
    gid_t pw_gid;
    char *pw_gecos, *pw_dir, *pw_shell;
};
__BEGIN_DECLS
struct passwd *getpwnam(const char *name);
struct passwd *getpwuid(uid_t uid);
struct passwd *getpwent(void);
void           setpwent(void);
void           endpwent(void);
__END_DECLS
#endif
