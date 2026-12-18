# Code quality (Point 6)

## Rules the code follows

- C++ Core Guidelines: RAII (no raw `new`/`delete`, `make_shared`), `enum class`, `const` by default, `override` on every virtual, virtual destructor with deleted copy on base classes, exceptions thrown by value and caught by reference.
- One header and one source file per module (`include/campus/*.h`, `src/*.cpp`). Headers have include guards and are self-contained.
- Naming: classes `PascalCase`, functions and variables `camelCase`, members end with `_`, constants in `config.h` (no magic numbers in the rules).
- Comments say why (a rule, a Phase 1 requirement such as `FR62`, a design decision), not what the line does.
- MVC: controllers call the model, views print, `main.cpp` and `cli.cpp` contain no business rules.
- Money is an integer number of piasters, time comes from an injected `Clock`, so rules are testable without waiting.

## Checks run (each one fresh, at the end of point 6)

| Check | Result |
|---|---|
| Strict compile `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` | 0 warnings |
| `clang-tidy` readability, bugprone, performance checks | 0 findings (single-statement `if` without braces is left as the project style) |
| AddressSanitizer + UndefinedBehaviorSanitizer on every test, the demo and the console | exit 0 |
| All automated tests (`make check`, `ctest`) | pass |

## What point 6 changed

| Before | After |
|---|---|
| `SqliteCampusStore::load` 118 lines, `save` 67 lines | one small step per table group (`loadDrivers`, `loadPermits`, `saveZones` ...); `load` and `save` only order them |
| `registerDriver` 41 lines with 5 rules inline | `registrationProblem()` returns the first problem; `registerDriver` only acts on it |
| `main.cpp` one 136-line `main` | class `Demo` with one function per use case |
| `cli.cpp` one `dispatch` with about 35 `if` lines, complexity 222 | command table (name, word count, handler) and one function per command |
| repeated "owner lookup or throw" in 4 load steps | one `ownerOf()` helper |
| small tidy findings (implicit pointer-to-bool, unnamed parameters, missing `reserve`, non-const helpers) | fixed |

Behaviour did not change: the demo output and all 31 manual-test outputs are the same as before (random codes and times aside).

## Known limits

- `cli.cpp` and `main.cpp` are tools for demo and manual tests, not part of the model.
- `.clang-format` is provided, but the whole code base was not re-formatted, to keep the diff of this point readable.
