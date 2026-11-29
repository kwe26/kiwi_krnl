# C++ on Kiwi

C++ programs for Kiwi are compiled by **GNU g++ on the host**. They use
Kiwi's own C++ headers ([include/c++/](../include/c++)) and a small runtime
(`libkxx.a`, [lib/cxx/cxxrt.cpp](../lib/cxx/cxxrt.cpp)), then link into the
same static ELF format as every other Kiwi program. There is no C++ compiler
inside Kiwi: TinyCC only does C, and `cc foo.cpp` says so. The default
dialect is **C++20** (`-std=gnu++20`).

```
root@kiwi:~# cxxdemo
[static constructor ran]
C++ on Kiwi 0.1.0 (g++ 15.2, C++20)

shapes by area:
  circle 0.785
  circle 7.069
  rect   12.000
...
word counts (sorted): brown=1 dog=1 end=1 fox=1 jumps=1 lazy=1 over=1 quick=1 the=3
[static destructor ran]
```

## Building

**In the tree:** put `programs/NAME.cpp` in place and run `make`. You get
`/bin/NAME`. [programs/cxxdemo.cpp](../programs/cxxdemo.cpp) is the example.

**Out of the tree:** after `make`, use the cross driver:

```bash
tools/kiwi-c++ -O2 -Wall -o myprog main.cpp util.cpp
cp myprog rootfs/bin/ && make          # ship it in the initrd
```

The flags `kiwi-c++` and the Makefile use:

```
-m32 -std=gnu++20 -nostdinc -nostdinc++ -Iinclude/c++ -Iinclude -D__kiwi__
-fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-pie -fno-stack-protector
link: crt0.o + objects + libkxx.a + libc.a + libgcc.a, with lib/user.ld
```

Every Kiwi C header works from C++. They all use `__BEGIN_DECLS` /
`__END_DECLS` from `<sys/cdefs.h>`, so you can include `<kiwi/kiwi.h>`,
`<gfx/gfx.h>`, `<unistd.h>` and so on directly.

## The library

This is a compact, header-only subset of the C++ standard library, written
for Kiwi. It is not libstdc++. The headers are:

| header | contents |
|--------|----------|
| `<cstdio> <cstdlib> <cstring> <cmath> <cctype> <cstdint> <cstddef> <climits> <cfloat> <cassert> <cerrno> <cstdarg> <csetjmp> <csignal> <ctime> <cinttypes> <cwchar> <cwctype> <clocale>` | The C library in `namespace std`. `<cmath>` adds float and long double overloads, plus `std::abs` and `isnan` and friends as functions. |
| `<new>` | `operator new`/`delete` (all forms, aligned and nothrow), placement new, `std::nothrow`, `set_new_handler`, `launder`. |
| `<type_traits>` | Most of the traits and `_v`/`_t` aliases: `enable_if`, `conditional`, `is_same`, `decay`, `remove_*`, `is_integral`, `is_trivially_copyable`, `is_base_of`, `is_convertible`, `invoke_result`, `void_t`, ... |
| `<utility>` | `move`, `forward`, `swap`, `exchange`, `pair` and `make_pair`, `integer_sequence`, `as_const`. |
| `<initializer_list> <limits> <iterator>` | Brace lists; `numeric_limits` for every arithmetic type; `begin`/`end`, `distance`, `next`, `back_inserter`, `reverse_iterator`. |
| `<algorithm> <numeric>` | `sort` (introsort-style, works with move-only types), `stable_sort`, `find(_if)`, `count(_if)`, `copy(_if)`, `transform`, `remove(_if)`, `unique`, `reverse`, `fill`, `min`/`max`/`clamp`, `min`/`max_element`, `lower_bound`/`upper_bound`/`binary_search`, `any_of` and the rest; `accumulate`, `iota`, `inner_product`, `gcd`, `lcm`. |
| `<vector> <array> <string> <string_view>` | Containers. `std::string` has a 15-byte small-string buffer; also `to_string`, `stoi`/`stod` and friends, and the `""s` literal. |
| `<map> <set>` | `std::map` and `std::set`, stored as sorted arrays: O(log n) lookup, O(n) insert. |
| `<unordered_map>` | A chained hash table, with `std::hash` for integers, floats, strings and pointers. |
| `<memory>` | `unique_ptr` (also for `T[]`), `make_unique`, `shared_ptr` and `make_shared` (reference counted, no `weak_ptr`), `addressof`. |
| `<functional>` | `std::function`, `less`/`greater`/`equal_to`/`plus`/..., `invoke`, `hash`. |
| `<iostream> <ostream> <istream> <sstream> <fstream> <iomanip>` | `cout cerr clog cin` over stdio; `ostringstream`/`istringstream`; `ofstream`/`ifstream`; `setw setprecision setfill`, `hex dec oct fixed scientific boolalpha left right`, `getline`. |

### The runtime (libkxx.a)

| symbol | purpose |
|--------|---------|
| `operator new/delete` | `malloc`/`memalign`/`free`. Plain `new` calls the new-handler, then aborts if memory runs out. |
| `__cxa_atexit`, `__dso_handle` | Destructors of static objects, run by `exit()` in reverse order. |
| `__cxa_guard_*` | Function-local statics (single-threaded). |
| `__cxa_pure_virtual` | Reports "pure virtual function called" and aborts. |

Global constructors run from `.init_array`. The linker script collects it,
and libc's `__libc_main` runs it before `main`. The same mechanism serves
`__attribute__((constructor))` in C.

## Differences from a full C++ toolchain

- **No exceptions and no RTTI.** `throw`, `try`, `dynamic_cast` and
  `typeid` do not compile. Where the standard library would throw (for
  example `vector::at` out of range, `map::at` on a missing key, or calling
  an empty `std::function`), Kiwi prints `terminate called: <reason>` and
  aborts.
- **No threads, atomics, `<chrono>`, `<filesystem>`, `<regex>`,
  `<optional>`, `<variant>` or `<tuple>`.** Missing headers fail at
  `#include`, not at run time. Use the C equivalents
  (`<time.h>`, `<dirent.h>`, ...) where you need them.
- `map`/`set` are sorted arrays, so inserting or erasing invalidates
  iterators. `stable_sort` is an insertion sort. `stringstream` is
  output-only (use `istringstream` to read). `long double` math is computed
  in double precision.
- The library is header-only. Only `libkxx.a` is linked, and programs stay
  small: cxxdemo is about 95 KB stripped, and about half that in the
  compressed ramfs.
