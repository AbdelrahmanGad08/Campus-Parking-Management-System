// Security extras, part 2: QR expiry, QR ownership, one active code, wider audit log.
// Written first (RED), then the code.
#include "test_world.h"
using namespace campus;
using testing_support::World;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)

static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}

// A logged-in student with an approved car and an active permit.
static std::shared_ptr<Student> activeStudent(World& w, const std::string& username, const std::string& uid, const std::string& plate) {
    w.uni->addRecord(uid, DriverCategory::Student);
    FormData f = w.student(username);
    f["university_id"] = uid;
    f["license_plate"] = plate;
    auto s = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, f));
    w.admin->reviewVehicleRequest(*s->vehicles().front());
    s->login(username, "sara-pass1");
    PermitController pc{w.pv};
    auto p = pc.review(*w.admin, *pc.apply(*s, PermitDuration::Semester));
    pc.payOnline(*s, *p);
    return s;
}

static int auditCount(const User& u, const std::string& word) {
    int n = 0;
    for (const auto& e : u.auditEntries()) n += e->action().find(word) != std::string::npos;
    return n;
}

int main() {
    tryRun("qr-expiry", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = activeStudent(w, "sara", "20240001", "ABC 1");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara);
        *w.t += std::chrono::minutes{9};
        CHECK("Q1 a QR code works 9 minutes after it was made", gc.scan(*w.guard, *sara, *qr));
    });
    tryRun("qr-expired", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = activeStudent(w, "sara", "20240001", "ABC 1");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara);
        const int before = w.counter->getFreeSlotCount();
        *w.t += std::chrono::minutes{11};
        CHECK("Q2 a QR code is refused after 10 minutes", !gc.scan(*w.guard, *sara, *qr));
        CHECK("Q3 an expired code does not change the counter", w.counter->getFreeSlotCount() == before);
    });
    tryRun("qr-owner", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = activeStudent(w, "sara", "20240001", "ABC 1");
        auto mona = activeStudent(w, "mona", "20240002", "MON 2");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara);
        CHECK("Q4 a code made for one driver is refused for another", !gc.scan(*w.guard, *mona, *qr));
        CHECK("Q5 the owner can still use it afterwards", gc.scan(*w.guard, *sara, *qr));
    });
    tryRun("qr-one-active", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = activeStudent(w, "sara", "20240001", "ABC 1");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto first = gc.requestQR(*sara);
        auto second = gc.requestQR(*sara);
        CHECK("Q6 a new code cancels the older unused one", !gc.scan(*w.guard, *sara, *first));
        CHECK("Q7 the newest code works", gc.scan(*w.guard, *sara, *second));
    });
    tryRun("visitor-qr", [] {
        Gate g{1, "in"};
        QRCode v; v.generate(QRType::Visitor, "ABC 1", now());
        QRCode e; e.generate(QRType::Entry, "", now());
        CHECK("Q8 a visitor code does not expire", g.validateQR(v, now() + Days{1}));
        CHECK("Q9 an entry code expires", !g.validateQR(e, now() + Days{1}));
    });

    tryRun("audit", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        auto sara = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, w.student()));
        w.admin->reviewVehicleRequest(*sara->vehicles().front());
        CHECK("A1 a vehicle decision is audited", auditCount(*w.admin, "vehicle") == 1);
        sara->login("sara", "sara-pass1");
        auto app = sara->applyForPermit(PermitDuration::Semester);
        w.admin->reviewPermitApplication(*app);
        CHECK("A2 a permit decision is audited", auditCount(*w.admin, "permit application") == 1);
        AuthorizedGuest g{"Guest", "29001011234567"};
        w.admin->issueGuestPermit(g);
        CHECK("A3 issuing a guest permit is audited", auditCount(*w.admin, "guest permit") == 1);
        ViolationController vc{w.xv, w.drivers};
        auto v = vc.report(*w.guard, "ABC 1", "double parking", "cam.jpg");
        w.admin->reviewViolation(*v, true, Money{100});
        CHECK("A4 a violation decision is audited", auditCount(*w.admin, "violation") == 1);
    });
    tryRun("audit-visitor-payment", [] {
        World w; w.guard->login("guard01", "guard-pass1");
        VisitorController vc{w.vv, w.counter, w.entry, w.exit, w.clock};
        auto s = vc.admit(*w.guard, "29501011234567", {}, "DEF 1");
        *w.t += std::chrono::minutes{30};
        vc.leave(*w.guard, *s);
        CHECK("A5 a visitor payment is audited", auditCount(*w.guard, "visitor payment") == 1);
    });
    tryRun("audit-manual", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = activeStudent(w, "sara", "20240001", "ABC 1");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        gc.manualAccess(*w.guard, *sara);
        CHECK("A9 a manual entry is audited", auditCount(*w.guard, "manual entry") == 1);
    });
    tryRun("audit-once", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto e = std::make_shared<AuditLog>(*w.admin, "test");
        e->record(); e->record();
        CHECK("A6 recording the same entry twice keeps one copy", w.admin->auditEntries().size() == 1);
    });
    tryRun("audit-view", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        w.admin->audit("one"); w.guard->audit("two");
        CHECK("A7 the administrator reads everyone's entries", w.admin->viewAuditLog().size() == 2);
        w.admin->logout();
        bool refused = false;
        try { w.admin->viewAuditLog(); } catch (const BusinessRuleError&) { refused = true; }
        CHECK("A8 reading the audit log needs a login", refused);
    });

    std::cout << (failures ? "\nFAILURES: " : "\nALL PASS: ") << failures << "\n";
    return failures ? 1 : 0;
}
