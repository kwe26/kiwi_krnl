Kiwi Wine port
===============

This directory is the default Windows prefix.  The runner maps a bare program
name to  <prefix>/drive_c/<name>  and otherwise uses the path you give it.

  wine hello.exe            looks in /home/wine/drive_c/hello.exe
  wine /home/wine/hello.exe runs that file directly
  wine --version
  wine --dlls               list the built-in Win32 shims

drive_c/windows/system32 is where a real Windows install would keep its DLLs;
this port links imports against its own kernel32/user32 shims instead.

Configure the prefix and run programs from the desktop's "Wine setup" app, or
edit /etc/wine.conf by hand.  See docs/wine.md for the supported API surface.
