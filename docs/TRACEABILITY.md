# Traceability: Phase 1 functional requirements to code

Status key: **Done** = coded and covered by a check. **Partial** = the model exists, the use is missing or incomplete.
**Missing** = nothing yet. **Sim** = hardware, simulated by a field or a method (no real camera or app).
The "Status before" column is the state before point 2. The "Point 2 work" column says what was added. See "Status after point 2" at the end.

| FR | Short text | Status before | Code | Point 2 work |
|---|---|---|---|---|
| 1-2 | Account, login | Done | `AccountController`, `User::login` | none |
| 3 | Photo at registration | Done (optional field) | `RegisteredDriver::photo` | none |
| 4-5 | Plate, university ID, department | Done | `registerDriver`, `Professor::department` | none |
| 6-9 | Validate, match university DB, reject missing, one account per ID | Done | `AccountController::registerDriver` | none |
| 10 | QR within 200 m of the gate | Partial | `GateController::requestQR` has no distance | add `distanceMeters` check |
| 11 | "No free slots" notification | Done | `requestQR` | none |
| 12 | Violation notification | Done | `Administrator::reviewViolation` | none |
| 13 | Permit-expiring notification | Missing | | `NotificationController::notifyExpiringPermits` |
| 14 | Admin updates to users | Missing | | `Administrator::sendAnnouncement` |
| 15-16 | Pay violations and permits | Partial | permit: card only | payment method chosen by the user |
| 17-19 | Fawry, wallet, card (Paymob) | Missing | enum only | `PaymentGateway` interface, three simulated adapters |
| 20-22 | Issue, suspend, revoke permits | Done | `Administrator` | none |
| 23 | Admin sees past violations | Partial | `hasPastViolations` not shown | show in review view |
| 24, 72 | Approve + fine; decline = no action | Done | `reviewViolation` | none |
| 25 | Temporary guest permits | Partial | `issueGuestPermit`, no controller | `GuestController` |
| 26 | Remove dues paid offline | Partial | permits only | also violations |
| 27, 61 | Designate slots per category, zones | Partial | `ParkingZone::assignCategory` | `ParkingController` |
| 28 | Slot data from cameras | Partial (Sim) | `ParkingSlot::updateOccupancy` | `ParkingController::cameraUpdate` |
| 29-31 | Closest slot, free slots, all full | Partial | `viewAvailableSlots` | closest-to-building, "full" message |
| 32-33 | Counter on OK (QR, manual, visitor, guest) | Partial | guest missing | guest entry/exit |
| 34, 37 | Manual open, OK or decline | Done | `manualAccess`, `scan` | none |
| 35 | Guard views cameras | Sim | camera proof text only | documented, not built |
| 36 | Guard sees driver details after scan | Partial | decision shown, details not | show driver, car, permit in `GateView` |
| 38-39, 70 | Visitor fee at guard or kiosk | Done | `VisitorController::leave` | none |
| 40, 71 | Violation request details and proof | Partial | past violations not in the request | show in view |
| 41-44 | Visitor QR and fee | Done | `ParkingSession` | none |
| 45, 47 | Apply, renew | Done | `PermitController` | none |
| 46, 48 | Admin applies or renews in person | Missing | | `PermitController::applyInPerson`, `renewInPerson` |
| 49 | Notify on suspend or revoke | Missing | | notification in `suspendPermit`, `revokePermit` |
| 50-52 | Second car request, decision, max 2 | Partial | model only | `VehicleController` |
| 53-54 | Staff accounts, role limits | Done | role classes | none |
| 55-56 | Disable QR after scan, tell guard | Done | `QRCode::invalidate` | none |
| 57 | Guard searches user | Done | `searchDriver` | none |
| 58 | Guard looks up university DB | Partial | searches registered drivers only | `SecurityGuard::lookUpUniversityRecord` |
| 59 | Guard cannot edit a plate | Done | no setter | none |
| 60 | Audit log | Done | `AuditLog` (widened in the security work) | none |
| 62 | Professor priority near teaching building | Missing | | `ParkingController::closestSlot` ranks professors first in zones near their department |
| 63-64, 67 | Send guest permission to guard, record ID, show ID and photo | Missing | | `GuestController` |
| 65-66 | Random 10-digit guest permit ID, 2 months, 1-2 cars | Partial | ID is sequential | random digits |
| 68-69 | Visitor IDs and plate on QR | Done | `VisitorController::admit` | none |
| 73 | Record payments | Done | `Payment` | none |
| 74-76 | Occupancy report, send to guard, violation report with proof | Partial | proof not in report | add proof to violation report |
| 77 | Exit QR even with no free slots | Done | `requestQR` | none |
| 78 | One active permit except renewal | Done | `submit` | none |
| 79 | Read or unread notifications | Partial | flag only on a copy | `RegisteredDriver::markNotificationRead`, `unreadNotifications` |
| 80 | Guard lets a guest out | Missing | | `GuestController::exit` |

Not planned: real GPS, real cameras, the real Paymob, Fawry and wallet services (all simulated, stated in the README).

## Status after point 2

All rows above are now **Done** and covered by checks in `tests/automated/point2_account_tests.cpp` and `tests/automated/point2_space_tests.cpp`,
except these, which are simulated on purpose:

| FR | What is simulated |
|---|---|
| 10, 77 | GPS: the caller passes `distanceMeters`; 200 m comes from `config::gateRangeMeters`. |
| 17-19 | Fawry, wallet and Paymob: `gatewayName()` names the gateway; no money moves. Cash is refused in the app. |
| 28 | Cameras: `ParkingController::cameraUpdate(slotId, occupied)` stands in for the camera feed. |
| 35 | Guard views cameras: not built. Camera proof is a file name on the violation. |

Design decisions not stated in Phase 1 (marked `DESIGN DECISION` in the code):

- "Closest slot" means the first free slot in a zone near the building the driver names (FR29).
- FR62 priority: in a zone with nearby buildings, the last 2 free slots are kept for professors (`config::professorReservedSlots`). A zone of 2 slots or fewer is therefore closed to students.
- "Change car" (FR50) uses the same second-car request. A declined car does not count toward the limit of two.
- A guest permit's car limit counts the different cars used under that permit, not cars inside at one time.

## Status after point 3

| Need | Where | Check |
|---|---|---|
| Object structures saved and loaded (Req 3) | `SqliteCampusStore::save/load`, `takeSnapshot` | R1-R22 |
| No duplicates on repeated saves | one transaction, full replace | R23 |
| Hostile or damaged data | bound queries, enum range checks, `StorageError` | R25-R27 |
| All-or-nothing save | `BEGIN IMMEDIATE` / `ROLLBACK` | R28-R29 |
| File protection | mode 0600 | R30 |
| New accounts after a restart | `AccountController::continueIdsAfter` | R31 |

## Status after point 5

| Need | Where | Check |
|---|---|---|
| 36 acceptance tests from Section 10 | `tests/automated/point5_acceptance_tests.cpp`, `docs/ACCEPTANCE_TESTS.md` | AT-01 to AT-36 (120 checks) |
| Plan and rules that disagree | AT-16, AT-17, AT-25 | GAP lines, team decision |

## Status after point 6

| Need | Where | Check |
|---|---|---|
| Code quality and readability (Req 6) | `docs/CODE_QUALITY.md`, `.clang-format` | strict build 0 warnings, clang-tidy 0 findings, ASan/UBSan clean |

## Status after the web extra

| Need | Where | Check |
|---|---|---|
| Back end (JSON API, sessions, roles) | `src/app.cpp`, `src/http.cpp`, `src/json.cpp`, `server.cpp` | `tests/automated/point7_web_tests.cpp` (140 checks) |
| Front end (login, driver, admin, guard) | `web/index.html`, `web/app.js`, `web/style.css` | `tests/automated/web/e2e_browser.js` (21 steps, headless Chrome) |
| University records from a CSV file | `data/university.csv`, `InMemoryUniversityDatabase::loadCsv` | U1–U14 |
