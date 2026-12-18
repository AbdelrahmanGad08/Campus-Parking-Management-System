# Manual testing (requirement 4)

**What this is.** 31 manual test cases for the main use cases of Phase 2 (UC-01 to UC-09) and the rules around them.
Each case is a short script of console commands in `tests/manual/MTxx.txt`. You can type the same lines yourself in the console
(`make campus_cli && ./campus_cli`, then `help`) or run all of them with `bash tests/manual/run_all.sh`. The raw output of the last run is in `tests/manual/results/`.

**How these were run.** The commands were piped into the console by the developer's tool, not typed by a person. Before you hand this in,
a team member should type at least cases MT07, MT09, MT16, MT21 and MT30 by hand and fill the sign-off line at the bottom. A real manual test needs a human at the keyboard.

**Console limits (say so in the demo).**
- The console acts as one Administrator (`admin01`) and one Security Guard (`guard01`). Staff commands need that person to be logged in, and the model checks it (MT17, MT25).
- "A student acts as Administrator" cannot be typed: the controllers take an `Administrator&`, so the compiler already forbids it. That is why there is no such manual case.
- Time only moves for visitor stays (`wait <minutes>`). Session idle expiry, QR expiry and permit expiry are covered by the automated tests, not here.

| ID | What is tested | Script | Expected | Actual (last run) | Result |
|---|---|---|---|---|---|
| MT01 | UC-01 create account (valid student) | `tests/manual/MT01.txt` | Account created, status ACTIVE, car ABC 1234 PENDING | Account created, status ACTIVE, car ABC 1234 PENDING. | Pass |
| MT02 | UC-01 unknown university ID | `tests/manual/MT02.txt` | Registration refused; no account | "Verification failed"; later login as ghost: "Incorrect username or password". | Pass |
| MT03 | UC-01 weak password | `tests/manual/MT03.txt` | Registration refused (password too short / needs a letter and a digit) | "at least 8 characters", then "needs at least one letter and one digit". | Pass |
| MT04 | UC-01 duplicate username | `tests/manual/MT04.txt` | Second registration refused | "This username is already taken. Please choose another." | Pass |
| MT05 | UC-01 login: wrong password and lockout | `tests/manual/MT05.txt` | Wrong password refused; after 5 failures the account is locked and even the right password is refused | Five wrong tries each refused; the sixth try with the right password is refused too (locked). | Pass |
| MT06 | UC-02 apply before the car is approved | `tests/manual/MT06.txt` | Application refused until the car is approved | "register a vehicle and wait for approval first". | Pass |
| MT07 | UC-02 permit flow: apply, admin approves, student pays | `tests/manual/MT07.txt` | Permit ACTIVE after payment | Permit P-00001 PENDING after admin review, ACTIVE after the Fawry payment (1000 EGP). | Pass |
| MT08 | UC-02 cash cannot be paid online | `tests/manual/MT08.txt` | Cash payment refused in the app; permit stays unpaid | "cash is paid face to face to the administrator"; permit stays PENDING. | Pass |
| MT09 | UC-03 enter with QR near the gate | `tests/manual/MT09.txt` | QR sent, guard scan lets the car in, free-slot counter drops by 1 | QR sent; guard scan shows the driver card and the gate OPENs, free slots 5 -> 4. | Pass |
| MT10 | UC-03 QR requested too far from the gate | `tests/manual/MT10.txt` | QR refused (more than 200 m) | "You are too far from the gate: no QR code yet." | Pass |
| MT11 | UC-03 QR without an active permit | `tests/manual/MT11.txt` | No QR is generated | "Permit not active: no QR code generated." | Pass |
| MT12 | UC-03 same QR scanned twice | `tests/manual/MT12.txt` | Second scan refused (code is single-use) | First scan OPEN; second scan: "Invalid code: the gate stays closed." | Pass |
| MT13 | UC-04 second car, then a third | `tests/manual/MT13.txt` | Second car accepted by admin; a third request is refused (maximum 2) | Second car KLM 55 approved; third request: "a driver can register at most two vehicles". | Pass |
| MT14 | UC-05/06 visitor stays 14 min | `tests/manual/MT14.txt` | Leaves free (first 15 minutes) | 14 min -> 0 EGP. | Pass |
| MT15 | UC-05/06 visitor stays 16 min | `tests/manual/MT15.txt` | Fee 30 EGP | 16 min -> 30 EGP. | Pass |
| MT16 | UC-05/06 visitor stays 24 and 25 min | `tests/manual/MT16.txt` | 24 min = 30 EGP, 25 min = 45 EGP (Phase 1 rule) | 24 min -> 30 EGP; 25 min -> 45 EGP. | Pass |
| MT17 | UC-05 staff action without logging in | `tests/manual/MT17.txt` | Visitor entry is refused when the guard has not logged in; after login it works | First attempt "please log in first"; after guard login the ticket is printed. | Pass |
| MT18 | UC-07 authorized guest: enter and exit | `tests/manual/MT18.txt` | Admin issues permit, guard admits the guest with the right plate and lets them leave | Permit issued, "Guest sent" confirmation, guest admitted (free slots 5 -> 4) and leaves (back to 5). | Pass |
| MT19 | UC-07 guest with a second and third car | `tests/manual/MT19.txt` | Limit is 1 car for this permit: the second car is refused | Second car refused: "The permit allows only 1 vehicle(s)." | Pass |
| MT20 | UC-07 unknown guest at the gate | `tests/manual/MT20.txt` | Guard cannot admit a national ID that has no permit | "No authorization was sent for this ID." | Pass |
| MT21 | UC-08/09 violation: report, approve, pay by card | `tests/manual/MT21.txt` | Violation reported, admin approves with a 200 EGP fine, driver pays by card, status PAID | Request shows car, time, text and camera proof; admin approves 200 EGP; student sees the notification; pays by card; status PAID. | Pass |
| MT22 | UC-08/09 violation rejected by admin | `tests/manual/MT22.txt` | No fine; the driver has nothing to pay | REJECTED, fine 0 EGP; "nothing to pay". | Pass |
| MT23 | UC-08 violation for a plate that is not registered | `tests/manual/MT23.txt` | Report refused | "The car is not a registered driver's car: no request created." | Pass |
| MT24 | UC-09 fine cannot be paid in cash in the app | `tests/manual/MT24.txt` | Cash payment refused | "cash is paid face to face to the administrator". | Pass |
| MT25 | Staff action after logging out | `tests/manual/MT25.txt` | Admin logs out, then creating a zone and reviewing a permit are both refused; after logging in again both work | Both actions refused with "please log in first"; after logging in again the zone is created and the permit reviewed. | Pass |
| MT26 | Zones: free slots and the reserved slots rule | `tests/manual/MT26.txt` | Student sees fewer free slots than the zone has when buildings are near (2 slots kept for professors); camera marks a slot occupied | Student sees 2 of the 4 slots (2 kept for professors); closest slot is Zone A-1; after the camera marks A-1 occupied only A-2 is left. The campus counter still says 5 free (see finding F1). | Pass |
| MT27 | Permit suspended by admin | `tests/manual/MT27.txt` | Student gets a notification and no QR is issued while suspended | Permit SUSPENDED, student notified, QR refused ("Permit not active"). | Pass |
| MT28 | Reports: occupancy report to the guard | `tests/manual/MT28.txt` | With a zone defined and one slot occupied, the report lists the zone and its occupancy and is sent to the guard | "Zone A: 1/4 occupied, 3 free" and a "Report sent" line naming guard01. | Pass |
| MT29 | Audit log: admin sees it | `tests/manual/MT29.txt` | Admin sees an entry for the decision taken (car accepted). Logins are not audited, by design: decisions and manual gate actions are | One entry: admin01 accepted vehicle ABC 1234 for sara. | Pass |
| MT30 | Persistence: save, reload, log in with the old password | `tests/manual/MT30.txt` | After load the student is back and the old password works | After save and load: login works with the old password, the car-accepted notification is still there, a new account can be created. | Pass |
| MT31 | UC-05/06 visitor stays exactly 15 minutes | `tests/manual/MT31.txt` | Free: the first 15 minutes cost nothing | 15 min -> 0 EGP. | Pass |

All 31 cases match their expected result in the last run.

## Findings from manual testing

| # | Finding | Status |
|---|---|---|
| F1 | **Two free-slot counts can disagree.** The campus counter (gate entry/exit, FR27) said 5 free while the camera had marked a slot occupied and the zone listed fewer free slots (MT26). Phase 1 defines both sources but never says which one the driver should trust. | Open. Needs a team decision; not changed. |
| F2 | Admin sending a guest to the guard printed nothing on success (MT18). | Fixed: "Guest sent" line. |
| F3 | A camera update printed nothing (MT26). | Fixed: "Camera update" line. |
| F4 | Sending the occupancy report to the guard printed the report but never said it was sent (MT28). | Fixed: "Report sent" line. |
| F5 | My first expectation for MT29 ("logins are audited") was wrong. Logins are not audited, by design; decisions and manual gate actions are. | Expectation corrected, no code change. If the TA expects login auditing, that is a design change. |
| F6 | The exact 15-minute boundary (MT31) is free in the code. Phase 1 says "first 15 minutes free, then 30 EGP"; confirm with the team that minute 15 itself is free. | Passes as coded; wording to confirm. |

Fixes F2 to F4 only add one line of text to a view. All 170 automated checks still pass after them.

## Not covered by manual cases
Idle-session expiry, QR expiry (10 min), permit expiry warnings, the 3-second and 2-second response times (NFR), and anything that needs a real camera, payment gateway or GPS. They are simulated in code (see `docs/TRACEABILITY.md`).

## Sign-off (fill in by hand)

Tester: ______________   Date: ___________   Cases typed by hand: ______________
