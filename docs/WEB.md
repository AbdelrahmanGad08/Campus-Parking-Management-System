# Web back end and front end (extra, not graded)

A small web layer on top of the same C++ model. It adds no business rules: every route calls the same controllers the console demo uses.

## Run it

    make server            # builds ./campus_server
    ./campus_server        # then open http://127.0.0.1:8080

Settings are environment variables:

| Variable | Default | Meaning |
|---|---|---|
| CAMPUS_PORT | 8080 | port (127.0.0.1 only) |
| CAMPUS_DB | campus_server.db | SQLite file, saved after every change |
| CAMPUS_UNIVERSITY | data/university.csv | people the "university" knows (see below); `demo` = 3 built-in people |
| CAMPUS_WEB | web | folder with index.html, app.js, style.css |
| CAMPUS_ADMIN_PASSWORD | admin-pass1 | admin01 password (demo value prints a WARNING) |
| CAMPUS_GUARD_PASSWORD | guard-pass1 | guard01 password (demo value prints a WARNING) |

## Who can register

Only people in `data/university.csv` (249 students from the OOP coursework list: ID and English name only, no grades; the English spelling is a transliteration of the Arabic names). Five staff rows are included as category `professor` (a TA is treated as a professor): 30000001 Lamia Abo Zaid, 30000002 Dina Amr, 30000003 Ahmed Abdelaziz, 30000004 Shrouk Mahmoud, 30000005 Doaa Ghaleb. Change the IDs in the file if the real ones differ. A professor registers with category professor, plus National ID and Department. Registration needs the ID and the name of the same row. Names are in English (for example `20257023` = `Ibrahim Emad Mohamed Mohamed Ghallab`). Name matching ignores case, spaces and doubled letters, so `abdel rahman` and `Mohammed` also work. Arabic names in the file still work too (hamza on alef, ى/ي, ة/ه are ignored).

File format: first line `id,name,category`, then one person per line; category is `student` or `professor`. To add a person, add a line (a professor line makes a professor account). A bad file stops the server with the line number.

`CAMPUS_UNIVERSITY=demo` uses 3 built-in people instead (20240001 Sara Ahmed, 20240002 Youssef Adel, 30001001 Dr. Omar Khaled, professor); the browser test uses this.

Not included on purpose: 3 rows of the list with a missing or short ID (2023600, two with no ID). The "(وافد ...)" notes after a few names were removed from the names. English spellings are best guesses (Mohamed, Abdel..., Elsayed): check yours in the file.

**Privacy:** the file holds real classmates' names and IDs. Do not put it in a public GitHub repo (add `data/university.csv` to `.gitignore` and keep a small sample instead).

## Shape

    browser (web/*.js)  ->  HTTP (src/http.cpp)  ->  CampusApp (src/app.cpp)  ->  controllers  ->  model  ->  SQLite

`CampusApp` is the composition root. Every reply is `{"ok","messages","errors","data"}`; errors give HTTP 422.
Sessions: a random 128-bit token in `Authorization: Bearer`, 30 min idle expiry, at most 500 sessions.

## Routes

| Who | Routes |
|---|---|
| Anyone | GET /api/health, POST /api/register, POST /api/login |
| Signed in | POST /api/logout, GET /api/me, GET /api/campus |
| Driver | POST /api/permits/apply, /permits/pay, /qr, /slots/closest, /vehicles/second, /violations/pay, /notifications/read; GET /api/slots |
| Admin | GET /api/admin/pending, /drivers, /audit; POST /api/admin/permits/review, /permits/suspend, /vehicles/decide, /violations/review, /zones, /announce, /guests |
| Guard | POST /api/guard/scan, /manual-entry, /visitors/enter, /visitors/leave, /violations, /guests/enter, /guests/exit, /camera; GET /api/guard/visitors |

Wrong role gives 403, no token gives 401, unknown path 404, wrong method 405, bad JSON or field 400.

## Security notes

- Listens on 127.0.0.1 only. The `Host` header must be 127.0.0.1 or localhost with our port (blocks DNS rebinding).
- Headers on every reply: nosniff, X-Frame-Options DENY, CSP `default-src 'self'`, no-store, Referrer-Policy.
- Front end uses `textContent` only (no inline script, no innerHTML), so stored text cannot run as code.
- Limits: head 16 KB, body 64 KB, 50 headers, 10 s per request, JSON depth 16, text fields 200 characters.
- Only four static files are served; path traversal gives 404.
- Passwords use the same PBKDF2 hashing as the console build; lockout after 5 wrong logins.

## Tests

- `tests/automated/point7_web_tests.cpp`: 140 checks (JSON, HTTP head, every role, bad input, lockout, full permit-to-scan flow, expiry, restart, static files, real socket).
- `tests/automated/web/e2e_browser.js`: headless Chrome drives the real page through all three roles. Needs Chrome and Node, and a fresh database:
  `CAMPUS_UNIVERSITY=demo CAMPUS_DB=/tmp/e2e.db CAMPUS_PORT=8099 ./campus_server &` then `CAMPUS_URL=http://127.0.0.1:8099 node tests/automated/web/e2e_browser.js`.

## Limits (be honest in the demo)

- One request at a time. A connection that has sent nothing yet (browsers open spare ones) is left waiting without holding anything up, and is dropped after 10 s. A client that sends half a request and stops can still hold the server for up to 10 s.
- No TLS, no rate limit per IP. Not a production server.
- Demo staff passwords unless the env variables are set.
- The university database is simulated (a CSV file).
- Pending permit applications and held QR codes live in memory and are lost on restart (the SQLite store does not hold them).
- The session token is kept in `sessionStorage` of the browser tab.

## Signed-out screens

Welcome ("Hello, welcome to Campus Parking") with two choices. **Log in** opens the login form. **Create account** first shows a "Before you apply" checklist of what to have ready, then **Continue** opens the form (the professor-only fields appear only when "professor" is chosen). After a successful registration the page goes straight to the login form. The licence proof is a file *name* typed as text; no file is uploaded.

A wrong password or a refused sign-up is shown inside the form it came from (for example "Incorrect username or password."). The Messages list appears only after signing in, and it is emptied at each login and logout, so old errors never carry over.

## Short names at registration

The name only has to be a short form of the name in `data/university.csv`: at least two words, the first name first, the other words in the same order (middle names may be left out), any capital or small letters. For `Hana Mohamed Ahmed Abdelwahed`, "Hana Mohamed", "Hana Mohamed Abdelwahed" and the whole name are accepted; "Hana" alone, "Mohamed Hana" and a word that is not in the record are refused. The university ID must still belong to that person. The account keeps the name as typed.

## Notifications (bell) and pop-ups

Every role has a bell in the top bar. A red number shows how many messages are new; opening the bell lists them (newest first, the new ones marked) and marks them read, so the number disappears. The page asks the server every 4 seconds, so a message from another person appears without a reload.

| Who gets it | When |
|---|---|
| Admin | a new driver account with its car; a permit application; a second-car request; a guard's violation report |
| Guard | the admin approves or declines the guard's violation report; the admin authorizes a guest; an announcement |
| Driver | car accepted or declined; permit approved, suspended or revoked; a fine; an announcement; expiry warnings |

Driver messages are the model's `Notification` objects. Admin and guard messages are kept in `StaffInbox` (`include/campus/data.h`), saved in the `staff_notices` table, at most 100 per person. Routes: `GET /api/notifications` and `POST /api/notifications/read`, for any signed-in role; each person only ever sees their own.

The old Messages list under every screen is gone. What an action did (for example a scan result, or "Done.") shows as a short pop-up in the corner that hides itself, longer text stays longer, and a click hides it at once. Errors on the login and sign-up forms appear inside the form.

## The car is asked for with the permit, not at sign-up

Creating an account asks for the university details only. No car, no licence proof.

The **Permit** tab is the whole permit process on one page, with a step bar: Apply -> Pay -> Admin approval -> Active (professors skip Pay: their permits are free).
- Apply: duration, plate and licence proof, then "Submit to admin" (`POST /api/permits/request`).
- Pay (students): right after applying, the same page shows the fee and "Pay now" (`POST /api/permits/pay`, card, wallet or fawry). The payment is only recorded at this point; the money is **taken when the admin approves**, so a declined request is never charged (the student is told "You were not charged").
- Admin approval: the admin checks the information and the payment. A student's application cannot be approved before she has paid (422 "has not paid the permit fee yet"); the admin list has a Payment column (not paid yet / paid, CARD / free). One **Accept** under Car requests approves the car and, if she has paid, issues the permit and takes the payment; if she has not paid yet, the car is approved and the application waits in the Permit applications list. Taking the payment does not need the student to be logged in.
- Renewal follows the same order: choose the duration, pay, then the admin approves and the same permit is extended.
- Active: permit number and expiry; the Gate QR tab is used at the gate.
- After a decline the form is shown again and the driver gives new details. There is no "request again with the same details" shortcut.
- A car that is already approved is not asked for twice: sending its plate sends only the permit application.
- A driver who already has a permit (pending payment, active or suspended) is refused a new request (422). A second car is added from **My account** (Cars card, once a permit exists; `POST /api/vehicles/second`, at most two live cars). There is no separate car-request form on the Permit page.
- The permit asked for with a car is kept in memory until the admin answers (like pending applications); a server restart in between leaves the car pending without the permit, and the old application route `POST /api/permits/apply` still works afterwards.
- The permit created on Accept is recorded as created by the admin ("in person") in the audit log.

Phase 1 / Phase 2 note: the original SRS asked for the plate at registration (alternative flow A1) and acceptance test AT-05 A checked it. Both changed on request: AT-05 A now uses a missing phone number, and a new check says a missing plate no longer blocks sign-up.

## Renewal

When the driver is not in the middle of a request, the Permit page shows two options: **Apply for a permit** and **Renew my permit**. With no permit it opens on Apply (Renew explains that a permit is needed first). With an active permit it opens on Renew, and Apply says to renew instead.

Renewal asks only for the duration (`POST /api/permits/renew`). It goes to the admin as a permit application of type RENEWAL (the admin's table has a Type column), is approved with the same Approve button, and extends the same permit. Students then pay on the same page (step 3); professors do not. A driver with a request waiting cannot send another (422).


## Guard Gate page: look-ups

The guard's Gate tab has two boxes. Neither one needs a username.

| Box | Route | Input | Shows |
|---|---|---|---|
| Driver QR code | `POST /api/guard/lookup` | the code the driver shows | name, university ID, category, approved cars, permit ACTIVE or INACTIVE (with id and expiry), and the code state: valid, already used, or expired |
| Authorized guest | `POST /api/guard/guest-lookup` | a guest permit number or a national ID | name, national ID, visit reason, cars allowed, permit ACTIVE or INACTIVE |

- A look-up only reads. It does not use up the code. The gate is opened or refused when the guard presses **Accept** or **Decline** (`POST /api/guard/scan`), which is where the one-use rule is applied.
- An unknown code or guest gives HTTP 400 with a plain message. Only the guard role may call these routes (401 without a login, 403 for other roles).
- The old "Scan a QR code" form (username, code, decision) is replaced by the first box. "Manual entry or exit (scanner broken)" is unchanged.
- Tests: `GL1`-`GL10` in `tests/automated/point7_web_tests.cpp`; the browser test types a code into the box, checks name, ID and ACTIVE, then lets the driver in.

### Manual entry and guest entry (same check-then-decide way)

- **Manual entry or exit (scanner broken):** the guard types the username and the university ID and presses Check (`POST /api/guard/manual-lookup`). If they belong to the same driver he sees the driver and the permit; if not, he gets "the username and the university ID do not match". Then he picks entry or exit and presses **Accept** (`POST /api/guard/manual-entry`, which also needs `university_id` and checks it again) or **Decline** (nothing is recorded).
- **Authorized guest:** Check with the permit number or national ID, read the guest and the permit, then type the car plate, pick entry or exit and press **Accept** (`/api/guard/guests/enter` or `/exit`) or **Decline**. A guest with no active permit shows a red note and no Accept button.
- The separate "Guests" tab (one form for entry, one for exit) was removed; the guard now has 4 tabs: Gate, Visitors, Violations, Cameras.
- Tests: `GL11`-`GL15` in `tests/automated/point7_web_tests.cpp`; the browser test covers both flows.

### Permit not active

When the driver has no ACTIVE permit, the **Gate QR** tab and both cards on the **Parking** tab show a red line inside the page (not a pop-up): "Your permit is not active." plus the reason (no permit yet, waiting for payment, suspended, expired). No QR code is made in that state. The line comes from `/api/me`, so it disappears as soon as a permit is active.

### Where the permit payment is kept

The payment made before approval (`paidInAdvance_`) lives in memory like the waiting applications. If the server restarts before the admin approves, the application and the recorded payment are both gone and nothing was charged; the student applies again. The money itself is only recorded in the database when the admin approves.

### Entry and exit codes

The driver's Gate QR page makes an **entry** code when the driver is outside and an **exit** code when the driver is inside (the server decides; the driver cannot ask for an entry code while inside). The page shows which one it is and makes a new code by itself as soon as the guard has accepted the driver's code (it checks every 4 seconds). The guard's Driver QR box shows "for entry" or "for exit" and offers **Accept** (it lets the driver in or out, depending on the code), plus **Decline**. A used or expired code shows a note and no Accept button.

### Several tabs, one person

If the same person is signed in from several tabs, ending one session (idle for 30 minutes, or pushed out by the session limit) no longer logs the person out of the other tabs. Before this fix the other tabs showed "please log in first" on the next click. Logging out on purpose still ends all of the person's sessions.

### Manual entry: username or full name

In "Manual entry or exit (scanner broken)" the first box takes the **username or the full name** given at sign-up (letter case and extra spaces do not matter), together with the university ID. The ID decides between drivers with the same name. If the name or username is unknown, or the ID belongs to someone else, the guard sees a red message and cannot open the gate. The Accept button follows the Direction choice (Accept entry / Accept exit).


## Look and feel (design pass)

- **Readability:** body text is 17 px with darker grey for secondary text; card titles are larger serif headings with a gold underline; labels, table headings and buttons are bold. Important words (permit number, status, amount, date, plate) are set in bold navy (`key()` in `app.js`); warnings are bold with a coloured left bar.
- **Gate QR page:** the code is shown as a scannable QR picture, with a large "Entry code" or "Exit code" tag and the code text under it. The picture is drawn by a small encoder inside `app.js` (`qrMatrix`, byte mode, error correction M, up to 84 characters). `tests/automated/web/qr_check.sh` decodes 71 generated codes with OpenCV (needs `python3` with `cv2`).
- **Guard results:** a green or red answer banner comes first ("Code is valid, permit is active", "Code already used", "Permit is not active"), then the details; the driver's name is the largest line.
- **Stat tiles** on My account (permit, cars, fines, inside campus) and on the admin Pending tab (what needs attention). **Zones** tab lists each zone with a fill bar.
- **Empty states** say what is missing and what to do. Tabs have icons, scroll sideways and stay in view. A thin bar at the top shows while the server is answering. Duplicate pop-ups are not shown twice.
- **Phones:** tables become stacks of small cards (each value shows its column name); the header shows initials instead of the full name; buttons are at least 40 px high on touch screens; no sideways page scrolling.
- Motion respects "reduce motion". No inline styles or scripts are used (the page policy stays `default-src 'self'`); the zone bar width is set from script.
- `tests/automated/web/tour.js` takes a screenshot of every tab of every role at desktop and phone width, for a visual review.

## Dark mode and installable app (v35)

- **Dark mode:** the moon/sun button in the header switches the theme and remembers it in the browser. First visit follows the system setting. `web/theme.js` runs before the page draws, so there is no white flash.
- **Installable app (PWA):** `manifest.webmanifest`, `sw.js` and two icons make the site installable ("Install app" in Chrome or Brave). The service worker caches only the page files (never `/api/`), so the app opens its shell offline but all data always comes from the server.
- **Phone:** browsers allow service workers and GPS only on HTTPS or `localhost`. The server has no TLS, so for a phone demo use a tunnel (for example `cloudflared tunnel --url http://127.0.0.1:8080`) or Chrome USB port-forwarding (`chrome://inspect`).

## Session fix (v35)

The page's own session lasts 30 minutes from the last request, but the account's internal timer used to end after 15 minutes of no *actions*. A page left open then showed "please log in first" on the first click. Every valid request now keeps the account session alive too (`User::keepAlive`), and a session that really ends gives a clean 401 that sends the person to the login page. Tests: `TAB4`–`TAB6`.

## Guests and visitors (v37)

- **Guest permits:** the admin types the guest's car plate(s) when issuing the permit (as many as "Cars allowed"). The admin sees the permit number at once and in the "Issued guest permits" table (`GET /api/admin/guests`). The guard is told the permit number in a notification, and the guard's look-up shows it with the registered plates. At the gate the guard **picks** one of those plates; a plate the admin did not register is refused (422). Only the admin can add or change plates.
- **Visitors:** the same ID or the same plate cannot be inside twice (422); after the visit ends they may come again. The Visitors tab has the entry form (ID, plate, passengers, **Accept entry**) and a "Visitor leaves" look-up (ID, plate or visit number). For a visit inside: the time, the fee to pay now and the payment method are shown first, then **Take payment and accept exit** or **Decline** (`POST /api/guard/visitor-lookup`). Tests: GP1–GP9, V1–V7 (visitors) in `point7_web_tests`.

## Rules found in the v41 re-check

- A licence plate is 2 to 15 characters: letters (any script), digits, spaces and dashes. `abc 1234`, `ABC  1234` and `ABC-1234` are the same plate (stored as `ABC-1234`).
- A plate that belongs to a registered driver cannot be asked for by another driver, issued to a guest or used by a visitor. A plate registered for a guest with an active permit cannot be used by a visitor, and the other way round while the visitor is inside.
- A guest ID that already has an active permit cannot be issued a second one.
- The gate-code request needs a distance between 0 and 100000 metres.
Tests: PL1–PL15 in `point7_web_tests`.

## Live numbers (v42)
No refresh is needed for the numbers that change by themselves. A small helper `live()` in `web/app.js` re-reads the server every 3 s while the part of the page is on screen (it pauses when the browser tab is hidden and stops when the part is gone).
- Free slots: the bar at the top, the driver's "Free slots for me" list (now shown as soon as the tab opens, no button) and the admin's Zones meters.
- Visitors: the guard's list (minutes and fee) and the open "Visitor leaves" result (time inside and fee to pay), so the amount taken is the current one.
- Limit: minutes come from the server, so the counter moves when the server's minute changes (checked every 3 s). Tested in `tests/automated/web/e2e_browser.js` ("live:" checks).
