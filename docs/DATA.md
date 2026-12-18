# Data management (point 3)

Local SQLite file, written by `SqliteCampusStore` (interface: `CampusStore`).

## What is saved

| Table | Holds |
|---|---|
| drivers | account, category, password hash (never the password), contact data, inside/outside |
| vehicles | plate, licence proof, status, order |
| permits | id, dates, status, fee, and the payment (method, amount, time) |
| violations | driver, plate, description, camera proof, fine, status |
| notifications | message, time, read flag, per driver |
| zones, zone_buildings, zone_slots | zone settings and which slots are occupied |
| audit_log | actor, action, time |
| staff_notices | messages for the admin and the guard: owner (username), message, time, read flag |
| campus | free-slot counter and capacity |

## What is not saved (on purpose)

- Staff accounts: they are set up by the university, like configuration. Audit entries refer to them by username and are reattached on load.
- Visitor stays, guest permits, QR codes, parking sessions: short-lived. A restart ends them.
- Permit applications: only the resulting permit is kept.

## Rules the code follows

- **One transaction per save.** Delete everything, insert everything, commit. Any error rolls back, so the last good save stays (R28-R29). Cost: the whole file is rewritten each time. Fine for this size; a larger system would write only what changed.
- **Bound values only.** No SQL is built from user text (R25).
- **Enums are integers, range-checked on load.** A bad value stops the load (R27).
- **Money in piasters** (whole numbers), **time in seconds.**
- **Private file.** Created with mode 0600 (R30). SQLite sidecar files follow the same directory rules.
- **Passwords:** only `pbkdf2-sha256$...` hashes are written. A loaded hash must verify the original password (R3).

## Limits

No encryption at rest, no backup history, no schema migration yet (`PRAGMA user_version` is set to 1 so a later version can detect the old layout). One process at a time.
