// Point 1 regression checks: one check per defect found when point 1 was reviewed, plus published
// test vectors for the password hashing. Run with `make check`. Requirement 5 (automated tests)
// will add the real unit and acceptance tests; this file only protects the point 1 fixes.
#include "test_world.h"
using namespace campus;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)

using testing_support::World;

static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}

static void eq(const char* name, const std::string& got, const std::string& want) {
    CHECK(name, got == want);
    if (got != want) std::cout << "  got  " << got << "\n  want " << want << "\n";
}
static void cryptoVectors() {
    eq("sha256(abc)", sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    eq("sha256(empty)", sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    eq("hmac fox", toHex(hmacSha256("key", "The quick brown fox jumps over the lazy dog")), "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8");
    eq("pbkdf2 c=1", toHex(pbkdf2HmacSha256("password", "salt", 1)), "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    eq("pbkdf2 c=2", toHex(pbkdf2HmacSha256("password", "salt", 2)), "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    eq("pbkdf2 c=4096", toHex(pbkdf2HmacSha256("password", "salt", 4096)), "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    eq("pbkdf2 long key+salt", toHex(pbkdf2HmacSha256("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096)), "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1");
    const std::string h = hashPassword("sara-pass1");
    eq("match right", passwordMatches("sara-pass1", h) ? "yes" : "no", "yes");
    eq("match wrong", passwordMatches("sara-pasx", h) ? "yes" : "no", "no");
    eq("two hashes differ", hashPassword("sara-pass1") != h ? "yes" : "no", "yes");
    eq("garbage record", passwordMatches("x", "abc$def") ? "yes" : "no", "no");
    eq("zero rounds record", passwordMatches("x", "pbkdf2-sha256$0$AA$BB") ? "yes" : "no", "no");
    eq("old format record", passwordMatches("x", "0123456789ABCDEF$deadbeef") ? "yes" : "no", "no");
    eq("randomHex length", std::to_string(randomHex(12).size()), "12");
}

struct ProbeController : Controller {
    explicit ProbeController(View& v) : Controller(v) {}
    template <class A> auto run(A&& a) { return guarded(std::forward<A>(a)); }
};

static void unexpectedFailure() {
    World w;
    ProbeController probe{w.vv};
    bool escaped = false;
    bool result = true;
    try { result = probe.run([]() -> bool { throw std::out_of_range("simulated bug"); }); } catch (...) { escaped = true; }
    CHECK("T9 an unexpected exception does not escape a controller", !escaped && !result);
    CHECK("T9b the user sees a plain message, not the internal detail",
          w.sink.str().find("Something went wrong") != std::string::npos && w.sink.str().find("simulated bug") == std::string::npos);
}

int main() {
    cryptoVectors();
    unexpectedFailure();
    tryRun("auth", [] {
        World w;
        Vehicle v{"ABC 1", "proof"};
        bool threw = false;
        try { w.admin->reviewVehicleRequest(v); } catch (const BusinessRuleError&) { threw = true; }
        CHECK("T3 staff action refused when not logged in", threw);
        w.admin->login("admin01", "admin-pass1");
        bool ok = false;
        try { ok = w.admin->reviewVehicleRequest(v); } catch (...) {}
        CHECK("T3b staff action works after login", ok);
    });
    tryRun("gate-admit", [] {
        World w;
        w.guard->login("guard01", "guard-pass1");
        VisitorController vc{w.vv, w.counter, w.entry, w.exit, w.clock};
        w.entry->setStatus(GateStatus::Unavailable);
        const int before = w.counter->getFreeSlotCount();
        auto s = vc.admit(*w.guard, "29501011234567", {}, "DEF 1");
        CHECK("T4a unavailable entry gate: no session", s == nullptr);
        CHECK("T4b unavailable entry gate: counter unchanged", w.counter->getFreeSlotCount() == before);
    });
    tryRun("gate-leave", [] {
        World w;
        w.guard->login("guard01", "guard-pass1");
        VisitorController vc{w.vv, w.counter, w.entry, w.exit, w.clock};
        auto s = vc.admit(*w.guard, "29501011234567", {}, "DEF 1");
        const int before = w.counter->getFreeSlotCount();
        w.exit->setStatus(GateStatus::Unavailable);
        vc.leave(*w.guard, *s);
        CHECK("T4c unavailable exit gate: counter unchanged", w.counter->getFreeSlotCount() == before);
        CHECK("T4d unavailable exit gate: session still active", s->isActive());
    });
    tryRun("gate-manual", [] {
        World w;
        w.guard->login("guard01", "guard-pass1");
        w.admin->login("admin01", "admin-pass1");
        auto sara = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, w.student()));
        w.admin->reviewVehicleRequest(*sara->vehicles().front());
        sara->login("sara", "sara-pass1");
        PermitController pc{w.pv};
        auto p = pc.review(*w.admin, *pc.apply(*sara, PermitDuration::Semester));
        pc.payOnline(*sara, *p);
        GateController gc{w.gv, w.counter, w.entry, w.exit};
        w.entry->setStatus(GateStatus::Unavailable);
        const int before = w.counter->getFreeSlotCount();
        gc.manualAccess(*w.guard, *sara);
        CHECK("T4e manual entry with unavailable gate: counter unchanged", w.counter->getFreeSlotCount() == before);
        CHECK("T4f manual entry with unavailable gate: driver not marked inside", !sara->isInside());
    });
    tryRun("vehicle-ids", [] {
        World w;
        w.guard->login("guard01", "guard-pass1");
        auto sara = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, w.student()));
        const Vehicle a{"A 1"};
        w.guard->verifyDriver(*sara, "ABC 1");
        const Vehicle b{"B 2"};
        CHECK("T5 looking up a plate does not burn vehicle ids", b.vehicleId() == a.vehicleId() + 1);
    });
    tryRun("squatting", [] {
        World w;
        auto d = w.accounts->registerDriver(DriverCategory::Student, w.student("admin01"));
        CHECK("T6 a driver cannot take a staff username", d == nullptr);
    });
    tryRun("foreign-session", [] {
        World w;
        w.guard->login("guard01", "guard-pass1");
        VisitorController a{w.vv, w.counter, w.entry, w.exit, w.clock};
        VisitorController b{w.vv, w.counter, w.entry, w.exit, w.clock};
        auto s = a.admit(*w.guard, "29501011234567", {}, "DEF 1");
        bool ok = true;
        try { ok = b.leave(*w.guard, *s); } catch (...) { ok = true; }
        CHECK("T7 foreign session: refused, no crash", !ok);
    });
    tryRun("unsupported-category", [] {
        World w;
        bool crashed = false;
        try { w.accounts->registerDriver(DriverCategory::General, w.student()); } catch (...) { crashed = true; }
        CHECK("T8 unsupported category: message, no crash", !crashed);
    });
    std::cout << (failures ? "\nFAILURES: " : "\nALL PASS: ") << failures << "\n";
    return failures ? 1 : 0;
}
