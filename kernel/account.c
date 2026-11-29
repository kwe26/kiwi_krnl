/* Account verifiers live in kernel memory for the lifetime of this ramfs. */
#include "kernel.h"

static struct kiwi_account accounts[32] = { { "root", "" } };
static unsigned count = 1;

int account_call(unsigned op, unsigned uid, struct kiwi_account *arg)
{
    struct kiwi_account a;
    if (op == ACCOUNT_UID) return current->uid;
    if (op == ACCOUNT_INFO) {
        if (uid >= count) return -ENOENT;
        memset(&a, 0, sizeof a);
        strlcpy(a.name, accounts[uid].name, sizeof a.name);
        return copy_to_user(arg, &a, sizeof a);
    }
    if (op == ACCOUNT_DROP) {
        if (uid >= count || (current->uid && uid != (unsigned)current->uid)) return -EPERM;
        current->uid = uid;
        return 0;
    }
    if (copy_from_user(&a, arg, sizeof a) < 0) return -EFAULT;
    a.name[sizeof a.name - 1] = a.verifier[sizeof a.verifier - 1] = 0;
    for (uid = 0; uid < count && strcmp(a.name, accounts[uid].name); uid++) {}
    if (op == ACCOUNT_CREATE) {
        if (current->uid) return -EPERM;
        if (uid < count) return -EEXIST;
        if (count == sizeof accounts / sizeof accounts[0]) return -ENOSPC;
        if (!a.verifier[0] || !a.name[0]) return -EINVAL;
        for (char *p = a.name; *p; ++p)
            if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) return -EINVAL;
        accounts[count++] = a;
        return 0;
    }
    if (uid >= count) return -ENOENT;
    if (op == ACCOUNT_PASSWORD) {
        if (!uid) return -EPERM;              /* root stays passwordless */
        if (current->uid && uid != (unsigned)current->uid) return -EPERM;
        if (uid && !a.verifier[0]) return -EINVAL;
        strlcpy(accounts[uid].verifier, a.verifier, sizeof a.verifier);
        return 0;
    }
    if (op == ACCOUNT_VERIFY)
        return uid < count && !strcmp(accounts[uid].verifier, a.verifier) ? 0 : -EACCES;
    if (op == ACCOUNT_LOGIN) {
        if (current->uid) return -EACCES;
        if (uid && strcmp(accounts[uid].verifier, a.verifier)) return -EACCES;
        current->uid = uid;
        return 0;
    }
    return -EINVAL;
}
