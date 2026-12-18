# Security (Phase 3 additions)

Phase 1 and 2 gave only a few security rules (FR59, FR60, NFR on passwords). This file closes the gaps
found in the security review. Each row names the attacker, the control, where it lives, and the test.

## Threat table

| # | Who / what | Attack or mistake | Control | Code | Test |
|---|---|---|---|---|---|
| 1 | Outsider | Guess a password | 8+ chars, one letter, one digit, not the username; no low maximum length | `requireStrongPassword` (security.cpp) | P1-P6 |
| 2 | Outsider | Try many passwords | 5 wrong tries lock the account for 15 min, a success resets the counter, the lock is audited | `User::login` | L1-L7 |
| 3 | Outsider | Read the password file | PBKDF2-HMAC-SHA256, 60,000 rounds, random 16-hex salt, never readable | `hashPassword` | point1 sha256/hmac/pbkdf2 vectors and match checks |
| 4 | Passer-by | Use a logged-in screen left open | Session ends after 15 idle minutes; every action refreshes it | `User::requireLoggedIn` | S1-S4 |
| 5 | Staff | Act without logging in | Every staff and driver action calls `requireLoggedIn` | people.cpp | point1 T3 |
| 6 | Driver | Take a staff username | Registration also checks staff usernames | `AccountController` | point1 T6 |
| 7 | Anyone | Reuse a photographed QR code | A code works once and for 10 minutes (visitor codes: once, no timer) | `QRCode::isExpiredAt`, `Gate::validateQR` | Q1-Q3, Q8-Q9 |
| 8 | Driver | Use another driver's QR code | A code is accepted only for the driver it was issued to | `RegisteredDriver::ownsQRCode` | Q4-Q5 |
| 9 | Driver | Collect many valid codes | A new request cancels the older unused code | `GateController::requestQR` | Q6-Q7 |
| 10 | Guard | Open the gate by hand without trace | Manual entry or exit is written to the audit log (FR60) | `GateController::manualAccess` | A9 |
| 11 | Insider | Hide a decision | Vehicle, permit-application, violation, suspend/revoke, guest-permit, offline-payment and visitor-payment actions are audited | `User::audit` | A1-A5 |
| 12 | Insider | Edit or duplicate log entries | Entries attach themselves only through `record()`, once; `addAuditEntry` is private; only the Administrator reads the log | `AuditLog::record`, `Administrator::viewAuditLog` | A6-A8 |
| 13 | Broken hardware | Gate fails after the counter changed | Counter and gate change together or not at all | `SecurityGuard::authorizeEntry/Exit` | point1 T4 |
| 14 | Anyone | Crash the app with odd input | Known errors show a message; unknown errors show a generic message and go to stderr | `Controller::guarded` | point1 T7, T8, T9, T9b |
| 15 | Outsider | Kick a logged-in user out by guessing wrong passwords on their account | A wrong guess never ends an open session | `User::login` | S5 |

## Changed assumptions

- The password minimum rose from 6 to 8, and a letter plus a digit are required. Demo and test passwords changed (for example `sara-pass1`).
- A wrong password now counts. After 5, the same "Incorrect username or password." message appears, so a lock does not tell an attacker the username exists.
- All limits are constants in `config.h` (`maxFailedLogins`, `lockoutMinutes`, `sessionIdleMinutes`, `qrValidMinutes`).

## Proposed non-functional requirements (not in Phase 1)

- NFR-S1: Passwords are stored only as salted, slow hashes.
- NFR-S2: An account locks after repeated failures and a session ends after inactivity.
- NFR-S3: A QR code is single-use, short-lived, and bound to its owner.
- NFR-S4: Every sensitive staff action is recorded with who, what and when, and the record cannot be edited.

## Known trade-offs

- Lockout can be used to annoy a user: anyone who knows a username can lock it for 15 minutes. The alternative (no lockout) is worse for guessing. A production system would add a per-device limit.
- `AuditLog` keeps a raw pointer to its user, and logs live in a global registry. This is safe while users live as long as the program (as in `main.cpp`). Point 3 saves and reloads the log (`AuditLog::restored`), but the raw pointer stays.

## Not done yet (honest list)

Point 3 added storage (see `docs/DATA.md`: hashes only, private file, bound queries, one transaction). Still open:

- Backup and recovery, data retention and deletion rules. Each save replaces the previous one; there is no history.
- Encryption of the stored file and key management. Anyone with the owner's account or a disk copy can read names, phone numbers and plates.
- A tamper-evident audit log (hash chain). Anyone who can write the file can edit audit rows.
- Access control for camera photos and footage.
- Rate limiting by device or network address (this prototype has no network layer).
- Production hash cost: OWASP advises 600,000 PBKDF2 rounds; 60,000 keeps the demo and tests fast. The count is stored in each hash, so it can be raised without breaking old passwords.
