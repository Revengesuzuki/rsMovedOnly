# Changes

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

## 0.14.0

New:

- A function that leaves a `#pragma` line about it behind is a no: `omp declare simd`, `acc routine`, `weak f`, `alloc_text(PAGE, f)`, `INTERRUPT(f)` and others. The same for `managed`, `fenv_access`, `fp_contract` and `omp declare target`, which hold from their line on.
- Macros that stand for a `#pragma`, like `PACK_BEGIN` for `__pragma(pack(push, 1))`, count like the lines themselves.

Fixed, these were a no:

- `"a" "b"` for `"ab"`.
- `"../../src/x.h"` for `"../src/x.h"` in a file that went one directory down, when a build step writes the header.
- `ui_x.h`, `moc_x.cpp` and `x.moc`, when the repository has the file that Qt writes them from.
- Copies of `#pragma warning`, `#pragma GCC diagnostic` and `#pragma clang diagnostic` lines.
- `BEGIN_C_DECLS` in front of a class, and an `#undef X` in front of a copied `#define X`.

The release page has the notes of the versions before.
