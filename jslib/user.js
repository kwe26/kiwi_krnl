// Kiwi accounts. Verifiers are checked and stored by the kernel; the UI
// never reads them. Passwords are sent to the kernel only for hashing.
import * as sys from 'sys';

export const USER_FILE = '/etc/kiwi-user.conf';
export const DESK_FILE = '/etc/desk.conf';

function sanitizeText(s, max = 80) {
    return String(s ?? '').replace(/[\r\n=]/g, ' ').trim().slice(0, max);
}

function readConf(path) {
    const out = {};
    try {
        for (const line of sys.readFile(path).split('\n')) {
            if (!line.trim() || line.trim().startsWith('#')) continue;
            const m = /^\s*([A-Za-z_][A-Za-z0-9_.]*)\s*=\s*(.*?)\s*$/.exec(line);
            if (m) out[m[1]] = m[2];
        }
    } catch {}
    return out;
}

export function accounts() {
    try { return sys.accounts().filter((n) => typeof n === 'string'); }
    catch { return ['root']; }
}

export function kernelUser(name) {
    if (name) {
        const uid = accounts().indexOf(name);
        if (uid >= 0) {
            try {
                // The display profile of another account is not exposed; only
                // the current kernel identity has a full passwd entry.
                const u = sys.user();
                if (u && u.uid === uid) return u;
            } catch {}
            return { name, account: name, uid, gid: uid, home: uid ? '/home/' + name : '/root', shell: '/bin/kbash', gecos: name };
        }
    }
    try {
        const u = sys.user ? sys.user() : null;
        if (u) return u;
    } catch {}
    return { name: 'root', gecos: 'Kiwi administrator', home: '/root', shell: '/bin/kbash', uid: 0, euid: 0, gid: 0, egid: 0 };
}

export function loadUser(name) {
    const account = kernelUser(name);
    const saved = readConf(USER_FILE);
    const displayName = sanitizeText(saved['displayName.' + (account.name || 'root')] || saved.displayName || account.gecos || account.name || 'Kiwi');
    return {
        ...account,
        account: account.name,
        name: displayName,
        displayName,
        uid: account.uid ?? 0,
        gid: account.gid ?? 0,
        home: account.home || (account.uid ? '/home/' + account.name : '/root'),
        shell: account.shell || '/bin/kbash',
        accountType: account.uid === 0 ? 'Administrator' : 'Standard',
        hasPassword: account.uid !== 0,
    };
}

export function saveUser(user) {
    const displayName = sanitizeText(user.displayName ?? user.name ?? user.account ?? 'Kiwi') || 'Kiwi';
    const account = sanitizeText(user.account || 'root', 24) || 'root';
    sys.writeFile(USER_FILE, '# Kiwi display profiles; account data lives in the kernel.\ndisplayName.' + account + '=' + displayName + '\n');
    return loadUser(user.account);
}

export function userLabel(user) {
    return sanitizeText(user?.displayName || user?.name || user?.account || 'Kiwi', 40) || 'Kiwi';
}

export function userInitials(user) {
    const parts = userLabel(user).split(/\s+/).filter(Boolean);
    if (!parts.length) return 'K';
    if (parts.length === 1) return parts[0].slice(0, 2).toUpperCase();
    return (parts[0][0] + parts[parts.length - 1][0]).toUpperCase();
}

export function loadSession() {
    const v = String(readConf(DESK_FILE).session || 'user').toLowerCase();
    return v === 'shell' ? 'shell' : 'user';
}

export function saveSession(session) {
    const v = session === 'user' ? 'user' : 'shell';
    sys.writeFile(DESK_FILE, '# Kiwi session: shell starts /bin/kbash, user starts the logon UI.\nsession=' + v + '\n');
    return v;
}

export function login(name, password) {
    return sys.account(sys.ACCOUNT_LOGIN, name, password);
}

export function setPassword(name, currentPassword, newPassword) {
    sys.account(sys.ACCOUNT_VERIFY, name, currentPassword);
    return sys.account(sys.ACCOUNT_PASSWORD, name, newPassword);
}

export function createAccount(name, password) {
    return sys.account(sys.ACCOUNT_CREATE, name, password);
}

// Small built-in avatar; no external image system is required.
export function drawUserTile(g, user, x, y, size = 32) {
    const r = Math.floor(size / 2);
    g.circle(x + r, y + r, r, 0x4CC2FF);
    g.textCenter(x, y + Math.floor((size - 16) / 2), size, userInitials(user), 0xFFFFFF, 0);
}

export default { USER_FILE, DESK_FILE, accounts, kernelUser, loadUser, saveUser, userLabel, userInitials, loadSession, saveSession, login, setPassword, createAccount, drawUserTile };
