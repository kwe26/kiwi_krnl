# Users, passwords and the boot session

Kiwi accounts are kernel objects. Passwords are never stored or read by
JavaScript: `sys.account()` sends them to the kernel, which derives a
`$5$` (SHA-256 crypt) verifier and compares it on login. The verifier
database lives in kernel memory and is empty except for passwordless
`root` at boot, so it does not survive a reboot.

## LogonUI

`/bin/logon` is the logon surface. It lists `sys.accounts()`, lets Tab or
a click change the selected account, and signs in with Enter or the arrow
button. A successful login sets the process UID, so the desktop or shell it
spawns runs as that account. Root needs no password. A wrong password keeps
the user on the logon screen.

`logon --desktop` (used by the `user` boot session) starts `/bin/desktop`
after authentication. `desktop --logon` starts the logon UI first.

## Choosing the session

`/etc/desk.conf` is read by `/bin/init` after `/etc/rc` and driver
autostart:

```
# session=user   -> /bin/logon --desktop   (default)
# session=shell  -> /bin/kbash
session=user
```

Change it by editing the file or with the **Users and session** settings
app, which writes it with `saveSession()`. An unknown or missing value
falls back to `user`. The ramfs copy resets at boot; to change the default
in the image, edit `rootfs/etc/desk.conf`.

## Settings app

**Start > Users and session** provides:

- account switching for the settings view;
- a display name stored in `/etc/kiwi-user.conf` (not an account rename);
- current/new/confirm password fields (the current password is verified
  before a change; non-root users may only change their own password);
- creation of a new account (root only, lowercase letters, digits and `_`);
- password changes for non-root accounts (root is intentionally passwordless
  and its password cannot be set);
- boot-session buttons for shell or logon UI.

## Shell and C API

```js
import * as sys from 'sys';
sys.accounts();                                   // ['root', ...]
sys.account(sys.ACCOUNT_CREATE, 'alice', 'pw');   // root only
sys.account(sys.ACCOUNT_VERIFY, 'alice', 'pw');   // check, no login
sys.account(sys.ACCOUNT_LOGIN,  'alice', 'pw');   // set this process's UID
sys.account(sys.ACCOUNT_PASSWORD, 'alice', 'new');// own account, or root
```

C programs use the normal POSIX APIs: `getuid()`, `geteuid()`, `getgid()`,
`getpwnam()`, `getpwuid()`, `getpwent()` and `getlogin()` read the kernel
account table, and `setuid()` can only drop privileges. The raw interface
is `SYS_account` in `<kiwi/abi.h>`.

## Limits

- `logon` runs as root before authentication, so it is the trusted
  authenticator; a process that is already root can log in as any account.
- The ramfs does not enforce Unix permissions yet. UID separation is
  enforced by specific kernel interfaces (account management, privileged
  syscalls, and Linux ELF loading), not by file mode bits.
- Accounts and password verifiers are not persistent.
