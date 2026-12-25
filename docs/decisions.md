# What counts as a move

The answer is yes only when every piece of the old code is found in the new code and nothing is left over on either side.
A piece is a function, a class head, one class member, a variable, an enum, a macro, or one of the smaller lines in between.

These differences are accepted, and the answer lists each of them:

| Difference | Accepted when |
|---|---|
| `static`, `inline`, `extern` in front of a function or variable outside a class | everything else is equal |
| `Class::` in front of the name, or the same path spelled as a namespace block | the full path is equal |
| A declaration added or removed | the function is on both sides, with the same types, parameter names, defaults, `virtual`, `noexcept`, access label and macros |
| `f` in the global namespace becomes `N::f`, or the other way round | the file with the short name says `using namespace N;` |
| Leaving or entering an unnamed namespace | the namespaces around it are equal |
| An `#include` added | an old file had it, it is a standard header, or it names a file of this change. If it names another file of the repository, the file has to receive moved code, and the answer asks you to look |
| An `#include` removed | code left that file, or the line is still used elsewhere in the change |
| `class X;` or `template <class T> class X;` added or removed | the old code already used the name, and the line has no default arguments |
| `using` lines | they are copies of lines that were there |

These are always a no, even if the code inside is equal:

- another class, another access label, another namespace
- another `#if` around the piece
- a second copy, or one copy less
- a macro line without a semicolon that now stands before other code, because such a macro can belong to what follows

Data members in another order are a yes with a note. The text only moved, but layout and initialization order follow it.

A new function whose body was cut out of an old one, or a function that was put back into its caller, stays a no. Both functions did change. The report pairs them up, so there is only the difference left to read. The body counts as cut out when at least 60 % of its tokens come from one stretch of the other function and are gone there.

A file whose brackets do not add up is never guessed at. The answer is then "cannot tell".
