# Changes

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

## 0.13.0

New:

- A note when code with `#ifdef X` goes to a file that does not get `X`, or gets another value.
- A note when code leaves a `#pragma push_macro` or an `#undef` and has the word in it.
- `_Pragma("pack(1)")` and `__pragma(pack(1))` outside of functions count like `#pragma pack(1)`.

Fixed, these were a yes:

- `#include "util.h"` that went with its file to another directory, when both directories have a `util.h`.
- A function with a class in it that left its `#pragma pack`.

Fixed, this was a no:

- `#pragma optimize=low` holds for the next function only.

The release page has the notes of the versions before.
