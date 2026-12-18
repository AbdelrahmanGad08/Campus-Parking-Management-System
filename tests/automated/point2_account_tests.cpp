// Point 2, part A: notifications (FR12-14, 49, 79), in-person permits (FR46, 48), payments (FR15-19, 26).
// Written first (RED), then the code.
#include "test_world.h"
using namespace campus;
using testing_support::World;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)
static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}
template <class F> static bool refused(F&& f) {
    try { f(); } catch (const BusinessRuleError&) { return true; } catch (...) { return false; }
    return false;
}

static std::shared_ptr<Student> student(World& w, const std::string& username = "sara", const std::string& uid = "20240001",
                                        const std::string& plate = "ABC 1") {
    w.uni->addRecord(uid, DriverCategory::Student);
    FormData f = w.student(username);
    f["university_id"] = uid;
    f["license_plate"] = plate;
    auto s = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, f));
    w.admin->reviewVehicleRequest(*s->vehicles().front());
    return s;
}

static int unreadWith(const RegisteredDriver& d, const std::string& word) {
    int n = 0;
    for (const auto& m : d.notifications()) n += !m.isRead() && m.message().find(word) != std::string::npos;
    return n;
}

int main() {
    tryRun("read-unread", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        w.admin->announce(*sara, "Gate B closed today");
        CHECK("N1 a new notification is unread", sara->unreadCount() == 1);
        sara->markNotificationRead(0);
        CHECK("N2 marking it read lowers the unread count", sara->unreadCount() == 0);
        CHECK("N3 the stored notification is read", sara->notifications().front().isRead());
        CHECK("N4 a wrong index is refused", refused([&] { sara->markNotificationRead(5); }));
    });
    tryRun("suspend-notify", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        PermitController pc{w.pv};
        auto p = pc.review(*w.admin, *pc.apply(*sara, PermitDuration::Semester));
        pc.payOnline(*sara, *p);
        pc.suspend(*w.admin, *p);
        CHECK("N5 suspending a permit notifies the driver", unreadWith(*sara, "suspended") == 1);
        pc.revoke(*w.admin, *p);
        CHECK("N6 revoking a permit notifies the driver", unreadWith(*sara, "revoked") == 1);
    });
    tryRun("expiring", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        auto soon = std::make_shared<Permit>(PermitDuration::Monthly, Money{300}, now() - Days{25});   // 5 days left
        soon->activate();
        sara->addPermit(soon);
        const auto list = w.drivers->all();
        CHECK("N7 a permit that ends within 7 days is announced", w.admin->warnExpiringPermits(list, now(), 7) == 1);
        CHECK("N8 the warning reaches the driver", unreadWith(*sara, "expires") == 1);
        w.admin->warnExpiringPermits(list, now(), 7);
        CHECK("N9 the same warning is not sent twice", unreadWith(*sara, "expires") == 1);
    });
    tryRun("not-expiring", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        auto later = std::make_shared<Permit>(PermitDuration::Annual, Money{2500}, now());
        later->activate();
        sara->addPermit(later);
        CHECK("N10 a permit with a long time left is not announced", w.admin->warnExpiringPermits(w.drivers->all(), now(), 7) == 0);
    });
    tryRun("broadcast", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto a = student(w, "sara", "20240001", "ABC 1");
        auto b = student(w, "mona", "20240002", "MON 2");
        CHECK("N11 an announcement reaches every driver", w.admin->announceToAll(w.drivers->all(), "Holiday hours") == 2);
        CHECK("N12 both drivers got it", a->notifications().size() == 1 && b->notifications().size() == 1);
        w.admin->logout();
        CHECK("N13 announcing needs a login", refused([&] { w.admin->announceToAll(w.drivers->all(), "x"); }));
    });

    tryRun("in-person", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w);                                  // NOT logged in: she is standing at the desk
        PermitController pc{w.pv};
        auto app = pc.applyInPerson(*w.admin, *sara, PermitDuration::Semester);
        CHECK("I1 the admin can create an application for a driver who is not logged in", app && app->status() == ApplicationStatus::Pending);
        auto permit = pc.review(*w.admin, *app);
        pc.payFaceToFace(*w.admin, *permit);
        CHECK("I2 the in-person permit becomes active after cash payment", permit->status() == PermitStatus::Active);
        auto renewal = pc.renewInPerson(*w.admin, *sara, PermitDuration::Monthly);
        CHECK("I3 the admin can renew in person", renewal && renewal->applicationType() == ApplicationType::Renewal);
        const auto before = permit->expiryDate();
        pc.review(*w.admin, *renewal);
        CHECK("I4 renewal extends the same permit", sara->permits().size() == 1 && permit->expiryDate() > before);
    });
    tryRun("in-person-rules", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        w.uni->addRecord("20240009", DriverCategory::Student);
        FormData f = w.student("newbie"); f["university_id"] = "20240009";
        auto newbie = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, f));   // car not approved
        PermitController pc{w.pv};
        CHECK("I5 no in-person application without an approved car", pc.applyInPerson(*w.admin, *newbie, PermitDuration::Monthly) == nullptr);
        auto sara = student(w, "sara2", "20240003", "SAR 3");
        w.admin->logout();
        CHECK("I6 in-person work needs the admin logged in", refused([&] { w.admin->createApplication(*sara, ApplicationType::New, PermitDuration::Monthly); }));
    });

    tryRun("payments", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        PermitController pc{w.pv};
        auto p = pc.review(*w.admin, *pc.apply(*sara, PermitDuration::Semester));
        CHECK("Y1 cash cannot be used in the app", !pc.payOnline(*sara, *p, PaymentMethod::Cash));
        CHECK("Y2 Fawry works", pc.payOnline(*sara, *p, PaymentMethod::Fawry));
        CHECK("Y3 Fawry is the gateway name", gatewayName(PaymentMethod::Fawry) == "Fawry");
        CHECK("Y4 cards go through Paymob", gatewayName(PaymentMethod::Card) == "Paymob");
        CHECK("Y5 wallets are named", gatewayName(PaymentMethod::OnlineWallet).find("wallet") != std::string::npos);
    });
    tryRun("violation-payments", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        auto mona = student(w, "mona", "20240002", "MON 2"); mona->login("mona", "sara-pass1");
        ViolationController vc{w.xv, w.drivers};
        auto v = vc.report(*w.guard, "ABC 1", "double parking", "cam.jpg");
        vc.review(*w.admin, *v, true, Money{100});
        CHECK("Y6 another driver cannot pay my fine", !vc.payFine(*mona, *v, PaymentMethod::Card));
        CHECK("Y7 cash cannot be used in the app for a fine", !vc.payFine(*sara, *v, PaymentMethod::Cash));
        CHECK("Y8 the owner pays by wallet", vc.payFine(*sara, *v, PaymentMethod::OnlineWallet) && v->isPaid());
        auto v2 = vc.report(*w.guard, "ABC 1", "blocking a gate", "cam2.jpg");
        vc.review(*w.admin, *v2, true, Money{50});
        CHECK("Y9 the admin clears a fine paid face to face (FR26)", vc.payFaceToFace(*w.admin, *v2) && v2->isPaid());
    });

    std::cout << (failures ? "\nFAILURES: " : "\nALL PASS: ") << failures << "\n";
    return failures ? 1 : 0;
}
