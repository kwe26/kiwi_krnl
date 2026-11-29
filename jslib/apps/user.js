// Settings > Users: kernel-backed passwords, accounts and the boot session.
import { Window, Button, TextField, Label, C, drawIcon } from 'gui';
import { accounts, loadUser, saveUser, userLabel, drawUserTile,
         loadSession, saveSession, setPassword, createAccount } from 'user';

export default {
    id: 'user', title: 'Users and session', icon: 'user', single: true, desktopIcon: false,
    create(desktop) {
        const win = new Window({ title: this.title, x: 180, y: 60, w: 540, h: 520, icon: 'user', resizable: false });
        let user = loadUser();
        let acct = user.account || 'root';
        let list = accounts();
        let status = '';

        const account = win.add(new Button(150, 64, 330, 28, '', () => {
            const i = list.indexOf(acct);
            acct = list[(i + 1) % list.length];
            user = loadUser(acct);
            refresh();
        }));
        const display = win.add(new TextField(150, 106, 330, user.displayName || user.name || ''));
        const current = win.add(new TextField(150, 164, 330, '', { secret: true }));
        const next = win.add(new TextField(150, 192, 330, '', { secret: true }));
        const confirm = win.add(new TextField(150, 220, 330, '', { secret: true }));
        const applyPassword = win.add(new Button(390, 252, 90, 28, 'Set password', () => {
            if (next.value !== confirm.value) { status = 'New passwords do not match.'; refresh(); return; }
            try {
                setPassword(acct, current.value, next.value);
                status = next.value ? 'Password updated for ' + acct + '.' : 'Password cleared for ' + acct + '.';
                current.value = next.value = confirm.value = '';
            } catch (e) { status = 'Password change failed: ' + e.message; }
            refresh();
        }));
        const newName = win.add(new TextField(150, 310, 150, ''));
        const newPass = win.add(new TextField(310, 310, 170, '', { secret: true }));
        const create = win.add(new Button(390, 342, 90, 28, 'Add user', () => {
            try {
                createAccount(newName.value.trim(), newPass.value);
                status = 'Account ' + newName.value.trim() + ' created.';
                newName.value = newPass.value = '';
                list = accounts();
            } catch (e) { status = 'Cannot add account: ' + e.message; }
            refresh();
        }));
        const shell = win.add(new Button(150, 410, 110, 28, 'Start shell', () => { saveSession('shell'); status = 'Next boot starts /bin/kbash.'; refresh(); }));
        const userMode = win.add(new Button(270, 410, 130, 28, 'Start logon UI', () => { saveSession('user'); status = 'Next boot starts the logon UI.'; refresh(); }));
        const save = win.add(new Button(430, 410, 90, 28, 'Save name', () => {
            user = saveUser({ ...user, account: acct, displayName: display.value.trim() || acct });
            desktop.user = user;
            desktop.invalidate();
            status = 'Display name saved for ' + acct + '.';
            refresh();
        }));
        const message = win.add(new Label(20, 455, '', { color: C.disabled, maxW: 500 }));

        function refresh() {
            account.label = 'Account: ' + acct;
            message.set(status || 'Passwords are hashed by the kernel; root has no password.');
            win.invalidate();
        }
        refresh();

        win.paintClient = (g, cw, ch) => {
            drawUserTile(g, user, 20, 20, 44);
            g.text(78, 22, userLabel(user), C.text, -1, 1);
            g.text(78, 42, acct + ' - UID ' + String(user.uid ?? 0) + (user.uid ? '' : ' (passwordless)'), C.disabled);
            drawIcon(g, 'user', cw - 60, 14, 38);
            g.text(20, 70, 'Account', C.disabled);
            g.text(20, 110, 'Display name', C.text);
            g.text(20, 140, 'Change password', C.disabled);
            g.text(20, 170, 'Current', C.disabled);
            g.text(20, 198, 'New', C.disabled);
            g.text(20, 226, 'Confirm', C.disabled);
            g.text(20, 314, 'New account', C.disabled);
            g.text(20, 286, 'Name', C.disabled);
            g.text(310, 286, 'Password', C.disabled);
            g.text(20, 380, 'Boot session (/etc/desk.conf)', C.disabled);
            g.text(20, 416, loadSession() === 'user' ? 'Current: logon UI' : 'Current: shell', C.disabled);
            g.text(20, ch - 18, 'Kernel account data is private; profiles only change the display name.', C.disabled);
        };
        win.layout = () => {
            account.move(150, 64, 330, 28);
            display.move(150, 106, 330, 24);
            current.move(150, 164, 330, 24);
            next.move(150, 192, 330, 24);
            confirm.move(150, 220, 330, 24);
            applyPassword.move(390, 252, 90, 28);
            newName.move(150, 310, 150, 24);
            newPass.move(310, 310, 170, 24);
            create.move(390, 342, 90, 28);
            shell.move(150, 410, 110, 28);
            userMode.move(270, 410, 130, 28);
            save.move(430, 410, 90, 28);
            message.move(20, 455, 500, 32);
        };
        return win;
    },
};
