# Campus Parking Management System: Phase 3 prototype in C++17
## Point 1: Object-oriented architecture with MVC

Build and run (g++ 9+ or any C++17 compiler):

    make run                       # or:  cmake -S . -B build && cmake --build build && ./build/campus_parking

The program walks through the five Phase 2 sequence diagrams (SD1-SD5). No external libraries.

    make check                     # all test files (needs libsqlite3-dev); point 1 regression checks (also: ctest, after the cmake build)

## 1. MVC layout

| Layer | Files | Job | Must not |
|---|---|---|---|
| **Model** | `include/campus/{parking,permits,finance,data,people}.h` + `src/*.cpp` | The 23 classes of the Section 11 class diagram and their rules | print, read input, know about views |
| **View** | `views.h`, `views.cpp` | Format and show what a controller gives it | change the model |
| **Controller** | `controllers.h`, `controllers.cpp` | One controller per use case group: call the model, pick the view | hold business rules or print |

`main.cpp` is the composition root: it creates the objects and connects them.

| Use case | Phase 2 diagram | Controller | View |
|---|---|---|---|
| UC-01 account and login | SD1 | `AccountController` | `AccountView` |
| UC-02 permits | SD3 | `PermitController` | `PermitView` |
| UC-03 QR entry and exit | SD2 | `GateController` | `GateView` |
| UC-05 / UC-06 visitors | SD4 | `VisitorController` | `VisitorView` |
| UC-08 / UC-09 violations | SD5 | `ViolationController` | `ViolationView` |

## 2. Where the four OOP principles are

| Principle | Where | What it shows |
|---|---|---|
| **Abstraction** | `User`, `RegisteredDriver`, `AbstractPermit` are abstract (pure virtual functions); `Payable`, `View`, `UniversityDatabase`, `DriverRepository` are interfaces | `User u;` does not compile. |
| **Encapsulation** | Private data members (`passwordHash_`, `freeSlotCount_`), const getters, no setter for a license plate (FR59), validation in constructors | Outside code cannot break a rule by assigning a value. The compiler refuses it. |
| **Inheritance** | `User` -> `Administrator`, `SecurityGuard`, `RegisteredDriver` -> `Student`, `Professor`; `AbstractPermit` -> `Permit`, `GuestPermit` | Shared id, dates, status, suspend and revoke are written once. |
| **Polymorphism** | `calculatePermitFee()` (student pays, professor free); `menuOptions()` and `role()` per role; `Payable::onPaymentSettled()` (a payment settles a permit, a violation or a session, each in its own way) | The caller never checks the type with `if`. Calls go through virtual functions. |

## 3. SOLID in this design

- **S**: each controller handles one use case group; each model class has one job.
- **O**: `builders()` in `controllers.cpp`: a new driver type is one new table entry.
- **L**: a `Student` or `Professor` works everywhere a `RegisteredDriver` is expected.
- **I**: `Payable` has one function, `View` has two.
- **D**: `Administrator` and `SecurityGuard` depend on `UniversityDatabase` and `DriverRepository` (interfaces), not on a concrete database.

## 4. C++ design choices (C++ Core Guidelines)

| Choice | Reason |
|---|---|
| `std::shared_ptr` for objects that several owners use (vehicles, permits, zones); raw pointers only as **non-owning** back references (a violation's driver) | R.3, R.20: a raw pointer never owns |
| No `new` / `delete` anywhere: `std::make_shared` and containers | R.11: no leaks |
| `enum class` with `Pending`, `Active` ...; `toString()` gives the diagram's `PENDING`, `ACTIVE` | Enum.3, Enum.5 |
| `Money` stores whole piasters in an integer | The diagram's `Decimal`: exact arithmetic, no `double` rounding |
| Polymorphic classes have `virtual ~X() = default` and deleted copy | C.35, C.67 |
| Errors are exceptions (`ValidationError`, `BusinessRuleError`); controllers catch them and show a message | E.14, E.15 |
| `User::passwordHash_` is PBKDF2-HMAC-SHA256 with a random salt and 60,000 rounds (own small implementation, checked against published test vectors) | The standard library has no hash. Prototype level: a real system should use libsodium or Argon2. The round count is stored in each hash, so it can be raised later. |
| QR codes and salts come from `std::random_device` on every call | A pseudo-random engine seeded once with 32 bits would make QR codes guessable. (Very old MinGW builds had a non-random `random_device`; use GCC 9.2 or newer on Windows.) |
| Staff and drivers must be logged in before they act (`User::requireLoggedIn()`) | The use case preconditions say so; before this, `login()` set a flag nothing read. |
| `SecurityGuard::authorizeEntry/Exit(vehicle, gate)` check the gate, change the counter and open the gate as one operation | A broken gate used to cost a free slot (the counter changed, then opening failed). |
| `guarded()` also catches unexpected `std::exception`: the user sees a plain message, the detail goes to `std::cerr` | Errors are never silent, and the user never sees internals. |

## 5. Refinements to the Phase 2 class diagram

These are additions made while implementing. Phase 3 asks for a refined design, so update the diagram to match.

1. `AbstractPermit`: base class for `Permit` and `GuestPermit` (they shared four attributes and three operations).
2. `Payable`: interface implemented by `Permit`, `Violation`, `ParkingSession`; makes "a payment settles exactly one of them" enforceable.
3. `UniversityDatabase`, `DriverRepository`: interfaces for what Phase 2 called external services.
4. Controllers and views (MVC) are new; the diagram only had the domain model.
5. `SecurityGuard::authorizeEntry/authorizeExit` take the `Gate` as a second argument (counter and gate change together); `Gate::ensureAvailable()`; `User::requireLoggedIn()`; `Vehicle::normalizePlate()` (static: one place for the plate rule).
6. Small helpers: `Payment::confirm()`, `Permit::extendExpiry()`, `RegisteredDriver::isInside`, `QRCode::plate`, optional extra arguments on `Administrator::issueGuestPermit(guest, visitReason, vehicleLimit, days)`.

## 6. Review notes (what changed after the skill-based review)

The code was reviewed against the C++ Core Guidelines, error-handling, security-review, hexagonal-architecture,
codebase-design and code-review (Fowler smells) checklists, then fixed. Nine problems were found. Five were first
reproduced with a failing check (9 checks failed before the fixes, all pass now); the others were found by reading the
code and are covered by published test vectors and compiler warnings (`tests/automated/point1_regression.cpp`):

| Found | Fix |
|---|---|
| QR codes and salts came from a PRNG seeded with only 32 bits: guessable | `std::random_device` on every call |
| One round of SHA-256 for passwords: too fast to brute-force safely | PBKDF2-HMAC-SHA256, verified against RFC test vectors and Python `hashlib` |
| Staff actions worked without logging in | `requireLoggedIn()` in every staff and driver operation |
| A broken gate still cost a free slot (entry, manual entry, visitor exit) | counter and gate change together, gate checked first |
| A driver could register a username equal to a staff username and block that staff login | `usernameTaken()` also checks staff |
| Looking up a plate created a throw-away `Vehicle` and used up vehicle ids | `Vehicle::normalizePlate()` |
| `.at()` on an unknown category or session crashed with `std::out_of_range` | explicit checks; unexpected exceptions are caught in `guarded()` |
| `gmtime_r` does not exist on Windows | `gmtime_s` under `_WIN32` |
| `snprintf` varargs and C arrays | `zeroPad()`, `std::string_view` |

Judged and left as they are (with the reason): `Registry<T>` is shared static state (I.2) but is the documented
stand-in for point 3; the same-type constructor parameters (name, username) cannot be made safe in C++17
because fields cannot be named at the call site; "can be static" warnings are class diagram operations kept as
members; no login lockout and no username/phone format rules, because Phase 1 asks for neither.

## 6b. Security additions

Password policy, login lockout, session timeout, QR expiry/ownership, and a wider audit log were added after a security review of Phase 1 and 2. See `docs/SECURITY.md` (threat table, tests, and what is still open). Tests: `tests/automated/security_tests.cpp`, `tests/automated/security_qr_audit_tests.cpp`.

## 6c. Point 2: core features

Account, permit, space and violation features from Phase 1, traced one by one in `docs/TRACEABILITY.md`. New controllers: `VehicleController` (second car), `ParkingController` (zones, free slots, closest slot, camera data, reports), `GuestController` (authorized guests). Also: notifications (read/unread, expiring permit, suspend/revoke), in-person permits, payment methods, and driver details shown to the guard. Tests: `tests/automated/point2_account_tests.cpp`, `tests/automated/point2_space_tests.cpp`.

## 6d. Point 3: data management

Data is saved in one local SQLite file (`include/campus/storage.h`, `src/storage.cpp`). `CampusStore` is the interface and `SqliteCampusStore` the adapter, so a JSON or CSV store could replace it without touching the model. Saving runs in one transaction (all or nothing). Passwords are saved only as hashes, the file is created owner-only (0600), every query uses bound values (no SQL built from text) and impossible values in a damaged file are refused with `StorageError`. Details, tables and limits: `docs/DATA.md`. Tests: `tests/automated/point3_storage_tests.cpp` (31 checks).

## 6e. Point 4: manual testing

`campus_cli` is a small console on the same controllers (`make campus_cli && ./campus_cli`, type `help`). 31 manual cases are in `tests/manual/`, with expected and actual results, findings and a sign-off line in `docs/MANUAL_TESTS.md`. Run them all with `bash tests/manual/run_all.sh`.

## 7. Placeholders

Phase 1 gives no permit prices or permit lengths. `include/campus/config.h` holds **placeholder** values (marked PLACEHOLDER). Replace them with your real values; nothing else changes. The visitor fee rule is the real Phase 1 rule.

## 8. Where the other points are

Point 4 (manual testing) is section 6e. Point 5 (automated tests) and point 6 (code quality) are the two sections near the end of this file. `tests/automated/point1_regression.cpp` is only the guard for the point 1 fixes above.

## Point 5: automated and acceptance tests

`tests/automated/point5_acceptance_tests.cpp` runs AT-01 to AT-36 of the Phase 2 plan with the plan's own data (120 checks). Three places where the plan and the Phase 1 rules disagree are listed as GAP lines, not hidden. See `docs/ACCEPTANCE_TESTS.md`.

## Point 6: code quality

Rules, tools run and what point 6 changed: `docs/CODE_QUALITY.md`.

## Web extra

An optional web back end and front end on the same model: `make server && ./campus_server`, then open http://127.0.0.1:8080. Details, routes and limits: `docs/WEB.md`.

## Running without the real university list

`data/university.csv` (real names and IDs) is not published. To try the system anyway, use the built-in demo people:

    make server
    CAMPUS_UNIVERSITY=demo ./campus_server        # then open http://127.0.0.1:8080

Demo drivers: Sara Ahmed 20240001 and Youssef Adel 20240002 (students), Dr. Omar Khaled 30001001 (professor).
Staff logins: admin01 / admin-pass1 and guard01 / guard-pass1.

## Install as an app / phone

Open http://127.0.0.1:8080 in Chrome or Brave and choose "Install app". Phones need HTTPS (tunnel or USB port-forwarding); see `docs/WEB.md`.
