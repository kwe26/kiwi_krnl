#ifndef _SYS_WAIT_H
#define _SYS_WAIT_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>
#define WUNTRACED  2
#define WCONTINUED 8
#define WIFSTOPPED(s)   0
#define WSTOPSIG(s)     0
#define WIFCONTINUED(s) 0
#define WCOREDUMP(s)    0
__BEGIN_DECLS
pid_t waitpid(pid_t pid, int *status, int options);
pid_t wait(int *status);
__END_DECLS
#endif
