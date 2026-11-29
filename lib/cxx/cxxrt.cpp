/*
 * libkxx: the C++ runtime support Kiwi programs need when built by g++
 * with -fno-exceptions -fno-rtti: operator new/delete, pure-virtual
 * traps, static-object destructors (__cxa_atexit) and function-local
 * static guards.  Everything else is header-only in include/c++.
 */
#include <new>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <__kiwi_abort>

extern "C" void __kiwi_cxx_fatal(const char *what)
{
    fflush(stdout);
    fprintf(stderr, "terminate called: %s\n", what);
    abort();
}

namespace std {
const nothrow_t nothrow{};
static new_handler handler;
new_handler set_new_handler(new_handler h) noexcept { new_handler o = handler; handler = h; return o; }
new_handler get_new_handler() noexcept { return handler; }
void terminate() noexcept { __kiwi_cxx_fatal("std::terminate"); }
}

static void *alloc(size_t n, size_t align, bool nothrow)
{
    if (!n)
        n = 1;
    for (;;) {
        void *p = align > 8 ? memalign(align, n) : malloc(n);
        if (p)
            return p;
        if (!std::handler) {
            if (nothrow)
                return nullptr;
            __kiwi_cxx_fatal("out of memory (operator new)");
        }
        std::handler();
    }
}

void *operator new(size_t n) { return alloc(n, 0, false); }
void *operator new[](size_t n) { return alloc(n, 0, false); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return alloc(n, 0, true); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return alloc(n, 0, true); }
void *operator new(size_t n, std::align_val_t a) { return alloc(n, (size_t)a, false); }
void *operator new[](size_t n, std::align_val_t a) { return alloc(n, (size_t)a, false); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
void operator delete(void *p, std::align_val_t) noexcept { free(p); }
void operator delete[](void *p, std::align_val_t) noexcept { free(p); }
void operator delete(void *p, size_t, std::align_val_t) noexcept { free(p); }
void operator delete[](void *p, size_t, std::align_val_t) noexcept { free(p); }
void operator delete(void *p, const std::nothrow_t &) noexcept { free(p); }
void operator delete[](void *p, const std::nothrow_t &) noexcept { free(p); }

extern "C" {
void *__dso_handle = &__dso_handle;

void __cxa_pure_virtual(void) { __kiwi_cxx_fatal("pure virtual function called"); }
void __cxa_deleted_virtual(void) { __kiwi_cxx_fatal("deleted virtual function called"); }

/* destructors of static objects, run by exit() in reverse order */
struct dtor { void (*fn)(void *); void *arg; };
static dtor *dtors;
static int ndtors, capdtors;

static void run_dtors(void)
{
    while (ndtors > 0) {
        dtor d = dtors[--ndtors];
        d.fn(d.arg);
    }
}

int __cxa_atexit(void (*fn)(void *), void *arg, void *dso)
{
    (void)dso;
    if (ndtors == capdtors) {
        int nc = capdtors ? capdtors * 2 : 32;
        dtor *nd = static_cast<dtor *>(realloc(dtors, nc * sizeof *nd));
        if (!nd)
            return -1;
        if (!dtors)
            atexit(run_dtors);
        dtors = nd;
        capdtors = nc;
    }
    dtors[ndtors++] = { fn, arg };
    return 0;
}

void __cxa_finalize(void *dso) { (void)dso; run_dtors(); }

/* function-local statics: single-threaded, so a flag is enough */
int __cxa_guard_acquire(long long *g) { return !*(char *)g; }
void __cxa_guard_release(long long *g) { *(char *)g = 1; }
void __cxa_guard_abort(long long *g) { (void)g; }
}
