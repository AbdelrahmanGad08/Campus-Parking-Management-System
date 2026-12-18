# Acceptance tests (Point 5)

Source: Phase 2, "Section 10: Acceptance Tests Plan" (AT-01 to AT-36). The tests are in `tests/automated/point5_acceptance_tests.cpp` and use the plan's own data (Sara Ahmed 20251001, Youssef Adel 20251002, Dr. Omar Khaled 30001001, Zone A, the visitor and guest IDs).
Run: `make check` (or `./build/point5_acceptance_tests`, or `ctest`). Result: **120 checks pass, 0 fail, 3 GAP lines**.

The project uses a small hand-written `CHECK` macro because GoogleTest is not installed here. The brief allows unittest, pytest or JUnit; the tests are in C++ to match the code. They can be moved to GoogleTest later: each `tryRun` block is one `TEST`.

## Map

| AT | FR | Test block in point5_acceptance_tests.cpp |
|---|---|---|
| AT-01 | FR1 | `tryRun("AT-01")` |
| AT-02 | FR2, FR53 | `tryRun("AT-02")` |
| AT-03 | FR3, FR4, FR5 | `tryRun("AT-03")` |
| AT-04 | FR6, FR7 | `tryRun("AT-04")` |
| AT-05 | FR8, FR9 | `tryRun("AT-05")` |
| AT-06 | FR10, FR55 | `tryRun("AT-06")` |
| AT-07 | FR11, FR31 | `tryRun("AT-07")` |
| AT-08 | FR12 | `tryRun("AT-08")` |
| AT-09 | FR13 | `tryRun("AT-09")` |
| AT-10 | FR14, FR49 | `tryRun("AT-10")` |
| AT-11 | FR15-FR19 | `tryRun("AT-11")` |
| AT-12 | FR20-FR22 | `tryRun("AT-12")` |
| AT-13 | FR23, FR24, FR40, FR71, FR72 | `tryRun("AT-13")` |
| AT-14 | FR25, FR63, FR65 | `tryRun("AT-14")` |
| AT-15 | FR26 | `tryRun("AT-15")` |
| AT-16 | FR27, FR61 | `tryRun("AT-16")` |
| AT-17 | FR28, FR30 | `tryRun("AT-17")` |
| AT-18 | FR29, FR62 | `tryRun("AT-18")` |
| AT-19 | FR32, FR33 | `tryRun("AT-19")` |
| AT-20 | FR34 | `tryRun("AT-20")` |
| AT-21 | FR35 | `tryRun("AT-21")` |
| AT-22 | FR36, FR37 | `tryRun("AT-22")` |
| AT-23 | FR38, FR39 | `tryRun("AT-23")` |
| AT-24 | FR41, FR68, FR69 | `tryRun("AT-24")` |
| AT-25 | FR42, FR43, FR44 | `tryRun("AT-25")` |
| AT-26 | FR45, FR46 | `tryRun("AT-26")` |
| AT-27 | FR47, FR48 | `tryRun("AT-27")` |
| AT-28 | FR50-FR52 | `tryRun("AT-28")` |
| AT-29 | FR54 | `tryRun("AT-29")` |
| AT-30 | FR56, FR57, FR58 | `tryRun("AT-30")` |
| AT-31 | FR59, FR60 | `tryRun("AT-31")` |
| AT-32 | FR66 | `tryRun("AT-32")` |
| AT-33 | FR70, FR73 | `tryRun("AT-33")` |
| AT-34 | FR74, FR75 | `tryRun("AT-34")` |
| AT-35 | FR76 | `tryRun("AT-35")` |
| AT-36 | FR64, FR67 | `tryRun("AT-36")` |

## Open decisions (GAP lines)

A GAP is a place where the plan and the Phase 1 rules disagree. It is not a failing test. The team must choose which side to change.

| # | Plan says | Code does (Phase 1) | Choose |
|---|---|---|---|
| AT-16 | One zone holds slots of 4 kinds (60/30/5/5) | A zone has one category (FR27) | Change the plan, or add a category to each slot |
| AT-17 | A student sees A-1 to A-4 when 4 are free | 2 slots of a zone near a building are kept for professors (FR62), so a student sees A-1 and A-2 | Change the plan, or the reserve rule |
| AT-25 | 25 min = 30 EGP, 35 min = 45 EGP | 25 min = 45 EGP, 35 min = 60 EGP (first 15 min free, then 30, then +15 per 10 min) | Fix Section 10, or change the fee rule |

The other fee rows (10, 15, 16, 26, 36, 60 min) match and are tested.

## What the plan forced me to add

Writing the tests first showed behaviour the plan expects and the code did not have yet:

- Name check at registration against the university record (AT-04), and the exact wording of the plan's messages (AT-05).
- The violation notice carries the reason and the date (AT-08).
- A camera list and live view for the guard (AT-21, FR35).
- The driver card shows the phone number (AT-22).
- Each permit application records who created it (AT-26).
- Guard can search a driver by name (AT-30) and correct a plate with an audit line holding the old and new value (AT-31, FR59).

Two defects found by the tests:

- The visitor QR was stamped with the real clock, not the injected clock (AT-24). Fixed.
- The test guard had no university database, so the guard's lookup always returned nothing (AT-30). The fixture now connects it.
