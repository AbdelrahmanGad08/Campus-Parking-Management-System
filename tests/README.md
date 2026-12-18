# Tests

| Folder | What | How to run |
|---|---|---|
| `automated/` | The computer runs and checks these by itself: 8 test programs (`point1_regression`, `point2_account_tests`, `point2_space_tests`, `point3_storage_tests`, `point5_acceptance_tests`, `point7_web_tests`, `security_tests`, `security_qr_audit_tests`) and `test_world.h`, the shared fake campus with a fake clock | `make check` from the project folder |
| `automated/web/` | The browser test (`e2e_browser.js`, headless Chrome clicks through all three roles), a screenshot tour (`tour.js`) and the QR picture check (`qr_check.sh`) | see `docs/WEB.md` |
| `manual/` | 31 scripts (`MT01.txt` to `MT31.txt`) that a person types into the console, with the saved output of a scripted run in `manual/results/` | `bash tests/manual/run_all.sh` after `make campus_cli`, or type the lines yourself |

Explanations: `docs/MANUAL_TESTS.md` (manual cases, findings), `docs/ACCEPTANCE_TESTS.md` and `docs/TRACEABILITY.md` (what each test covers).
Every `PASS` or `FAIL` line names its check; a final line like `ALL PASS: 0` means 0 failures.
