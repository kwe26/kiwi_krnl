#ifndef _SIGNAL_H
#define _SIGNAL_H
#include <sys/cdefs.h>
#include <sys/types.h>
#include <kiwi/abi.h>
/*
 * Kiwi's kernel delivers only one kind of signal: termination (kill(),
 * Ctrl+C on the foreground process group).  Handlers installed here run
 * when the program raise()s a signal itself; signals from other processes
 * still terminate.  Numbers follow Linux.
 */
#define SIGHUP   1
#define SIGQUIT  3
#define SIGILL   4
#define SIGTRAP  5
#define SIGABRT  6
#define SIGIOT   SIGABRT
#define SIGBUS   7
#define SIGFPE   8
#define SIGUSR1 10
#define SIGSEGV 11
#define SIGUSR2 12
#define SIGPIPE 13
#define SIGALRM 14
#define SIGCHLD 17
#define SIGCONT 18
#define SIGSTOP 19
#define SIGTSTP 20
#define SIGTTIN 21
#define SIGTTOU 22
#define SIGWINCH 28
#define NSIG    32
#define _NSIG   NSIG

typedef int sig_atomic_t;
typedef void (*sighandler_t)(int);
typedef unsigned long sigset_t;
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)
#define SIG_BLOCK   0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2
#define SA_RESTART  0x10000000
#define SA_SIGINFO  4
#define SA_NODEFER  0x40000000
#define SA_RESETHAND 0x80000000

typedef struct { int si_signo, si_errno, si_code; pid_t si_pid; void *si_addr; } siginfo_t;
struct sigaction {
    union { sighandler_t sa_handler; void (*sa_sigaction)(int, siginfo_t *, void *); };
    sigset_t sa_mask;
    int sa_flags;
};

__BEGIN_DECLS
sighandler_t signal(int sig, sighandler_t fn);
int  raise(int sig);
int  kill(pid_t pid, int sig);
int  killpg(pid_t pgrp, int sig);
int  sigaction(int sig, const struct sigaction *act, struct sigaction *old);
int  sigprocmask(int how, const sigset_t *set, sigset_t *old);
int  sigemptyset(sigset_t *s);
int  sigfillset(sigset_t *s);
int  sigaddset(sigset_t *s, int sig);
int  sigdelset(sigset_t *s, int sig);
int  sigismember(const sigset_t *s, int sig);
void psignal(int sig, const char *s);
__END_DECLS
#endif
