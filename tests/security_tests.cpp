// Security extras (added after the Phase 1/2 security review): password policy, login lockout,
// session idle timeout. Written first (RED), then the code. Run with `make check`.
#include <iostream>
#include <functional>
#include <memory>
#include "campus/people.h"
using namespace campus;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)

static bool throwsValidation(const std::function<void()>& f) {
    try { f(); } catch (const ValidationError&) { return true; } catch (...) { return false; }
    return false;
}

struct FakeTime {
    std::shared_ptr<TimePoint> t = std::make_shared<TimePoint>(now());
    Clock clock() const { auto p = t; return [p] { return *p; }; }
    void advanceMinutes(int m) { *t += std::chrono::minutes{m}; }
};

static std::shared_ptr<Administrator> makeAdmin(const FakeTime& ft) {
    auto a = std::make_shared<Administrator>(1, "A", "admin01", "admin-pass1", "E1");
    a->setClock(ft.clock());
    return a;
}

int main() {
    // ---- password policy ----
    CHECK("P1 8+ characters with a letter and a digit is accepted",
          !throwsValidation([] { Administrator a(1, "A", "u1", "abcdefg1", "E"); }));
    CHECK("P2 shorter than 8 is refused", throwsValidation([] { Administrator a(1, "A", "u1", "abc123x", "E"); }));
    CHECK("P3 no digit is refused", throwsValidation([] { Administrator a(1, "A", "u1", "abcdefghij", "E"); }));
    CHECK("P4 no letter is refused", throwsValidation([] { Administrator a(1, "A", "u1", "1234567890", "E"); }));
    CHECK("P5 a long passphrase with a digit is accepted (no low maximum)",
          !throwsValidation([] { Administrator a(1, "A", "u1", std::string(100, 'a') + "1", "E"); }));
    CHECK("P6 the password may not equal the username",
          throwsValidation([] { Administrator a(1, "A", "admin123", "admin123", "E"); }));

    // ---- lockout ----
    {
        FakeTime ft; auto a = makeAdmin(ft);
        for (int i = 0; i < 4; ++i) a->login("admin01", "wrong-pass1");
        CHECK("L1 4 failures: the right password still works", a->login("admin01", "admin-pass1"));
        a->logout();
        for (int i = 0; i < 4; ++i) a->login("admin01", "wrong-pass1");
        a->login("admin01", "admin-pass1");                      // success resets the counter
        a->logout();
        for (int i = 0; i < 4; ++i) a->login("admin01", "wrong-pass1");
        CHECK("L2 a success resets the failure counter", a->login("admin01", "admin-pass1"));
    }
    {
        FakeTime ft; auto a = makeAdmin(ft);
        for (int i = 0; i < 5; ++i) a->login("admin01", "wrong-pass1");
        CHECK("L3 5 failures lock the account", a->isLocked());
        CHECK("L4 while locked even the right password fails", !a->login("admin01", "admin-pass1"));
        ft.advanceMinutes(14);
        CHECK("L5 still locked after 14 minutes", !a->login("admin01", "admin-pass1"));
        ft.advanceMinutes(2);
        CHECK("L6 unlocked after 15 minutes", a->login("admin01", "admin-pass1"));
    }
    {
        FakeTime ft; auto a = makeAdmin(ft);
        for (int i = 0; i < 5; ++i) a->login("admin01", "wrong-pass1");
        bool audited = false;
        for (const auto& e : a->auditEntries()) audited = audited || e->action().find("locked") != std::string::npos;
        CHECK("L7 a lockout is written to the audit log", audited);
    }

    // ---- session idle timeout ----
    {
        FakeTime ft; auto a = makeAdmin(ft);
        a->login("admin01", "admin-pass1");
        ft.advanceMinutes(10);
        bool ok = true; try { a->requireLoggedIn(); } catch (...) { ok = false; }
        CHECK("S1 active after 10 idle minutes", ok);
        ft.advanceMinutes(10);                                   // 10 minutes after the last action: still fine
        ok = true; try { a->requireLoggedIn(); } catch (...) { ok = false; }
        CHECK("S2 each action refreshes the idle timer", ok);
        ft.advanceMinutes(16);
        ok = true; try { a->requireLoggedIn(); } catch (const BusinessRuleError&) { ok = false; }
        CHECK("S3 expired after 16 idle minutes", !ok);
        CHECK("S4 an expired session reports logged out", !a->isLoggedIn());
    }

    {
        FakeTime ft; auto a = makeAdmin(ft);
        a->login("admin01", "admin-pass1");
        a->login("admin01", "wrong-pass1");                      // someone else guesses on this account
        CHECK("S5 a wrong guess does not end a session that is already open", a->isLoggedIn());
    }

    std::cout << (failures ? "\nFAILURES: " : "\nALL PASS: ") << failures << "\n";
    return failures ? 1 : 0;
}
