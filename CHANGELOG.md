# Changes

## 0.16.0

New:

- A `#pragma pack` or another open pragma also counts when a header gets it from one that it includes itself. Under an `#if` in such a far header it is a note.
- `.tcc` files are read.

Fixed, these were a no:

- An `#include` that came or went in a file without other changes, when code went from one file to another. For a new one the repository has to have the header.
- A new `#include` of `<sys/stat.h>` and other headers of Unix, or of another header of a library that is in use.
- `"x-endian.h"` for `<x/x-endian.h>` when the repository has neither.
- A new `#include` of a header that a build step writes from an `x.h.in` or `x.h.cmake`.
- A header with nothing but `#include` lines that goes away.
- A second `#include` of `<string>` or of an unchanged header with an include guard.
- `"./x.h"`, `"..\x.h"`, and `"SubPic/x.h"` for `subpic/x.h`.
- A macro line in front of other code, when its macro ends with another macro whose text ends with `}` or `;`.
- `#if A ... #else` for `#if !A`, and code behind the `#else` of `#if 0`.

Fixed, these were wrong states:

- `vstpshpack4.h` and other names with `pshpack` in them were taken for the `pshpack4.h` of Windows.
- `#ifdef _AIX`, `#pragma pack(pop)`, `#else`, `#pragma pack()`, `#endif` did not end a `#pragma pack(1)`.

## 0.15.0

New:

- A header that leaves a `#pragma` open, like a `pack_on.h` with `#pragma pack(push, 1)`, counts for the files that include it. A class or function that leaves such an `#include` behind is a no.
- `#pragma init_seg`, `#pragma execution_character_set` and `#pragma options align` are followed like the other pragmas with a state.
- `.inc` files with assembler in them are listed and not read.

Fixed, these were a no:

- `(1<<8)` for `(1 << 8)` in a `#define`.
- `LIB_DEPRECATED_HEADER("use b.h")` in an old header that only includes others now.
- A copy of `static_assert(false, "...")` in a new header, like the `#error` lines before.
- A macro line without a semicolon in front of other code, when the text of the macro ends with `}` or `;`.
- `<mach/x.h>` for `<asm/arch/x.h>` when neither is in the repository, and other `#include` lines show that the directory has a new name.
- `#ifdef A` inside of `#ifdef A`.
- `#ifdef A` with nothing but an `#error` in its `#else`, in files that have an `#include` before it.
- `#pragma pack(push, before)` was read as if `before` were the number.

The release page has the notes of the versions before.
