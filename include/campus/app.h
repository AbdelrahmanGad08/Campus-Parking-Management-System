#ifndef CAMPUS_APP_H
#define CAMPUS_APP_H
// The web backend: one object that owns the whole system (model, controllers, sessions) and answers HTTP requests.
// It is the composition root of the web version. Rules stay in the model; this class only
//   1. checks who is calling (a session token in the Authorization header, and the caller's role),
//   2. turns the JSON body into controller calls, and
//   3. turns the result into JSON (data for the screen, plus the lines the views would have printed).
// It is deliberately single-threaded: requests are handled one after the other, so no locks are needed.
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "controllers.h"
#include "http.h"
#include "json.h"
#include "storage.h"

namespace campus {

struct AppOptions {
    std::string databasePath;                 // empty = keep everything in memory only
    std::string adminPassword{"admin-pass1"};
    std::string guardPassword{"guard-pass1"};
    std::string universityCsv;                // "id,name,category" file; empty = three built-in demo people
    std::string webRoot{"web"};               // folder with index.html, app.js, style.css
    int campusCapacity{20};
    Clock clock{now};
};

class CampusApp {
public:
    explicit CampusApp(AppOptions options);
    HttpResponse handle(const HttpRequest& request);

private:
    enum class Role { Anyone, SignedIn, Driver, Admin, Guard };
    struct Context {
        const Json& body;
        std::shared_ptr<User> user;           // null on public routes
    };
    using Handler = Json (CampusApp::*)(const Context&);
    struct Route {
        Role role;
        bool changesData;                     // true: the data is saved after a successful call
        Handler handler;
    };
    struct Session {
        std::shared_ptr<User> user;
        TimePoint lastSeen;
    };

    static const std::map<std::string, Route>& routes();          // key: "METHOD /path"
    HttpResponse serveStatic(const std::string& path) const;
    HttpResponse reply(int status, const Json& body) const;
    std::shared_ptr<User> authenticate(const HttpRequest& request);
    HttpResponse dispatch(const Route& route, const HttpRequest& request);
    void save();

    // ---- public ----
    Json health(const Context& ctx);
    Json registerAccount(const Context& ctx);
    Json login(const Context& ctx);
    // ---- any signed-in user ----
    Json logout(const Context& ctx);
    Json me(const Context& ctx);
    Json campusStatus(const Context& ctx);
    // ---- drivers ----
    Json applyForPermit(const Context& ctx);
    Json payPermit(const Context& ctx);
    Json requestQr(const Context& ctx);
    Json freeSlots(const Context& ctx);
    Json closestSlot(const Context& ctx);
    Json requestSecondCar(const Context& ctx);
    Json requestPermit(const Context& ctx);
    Json renewPermit(const Context& ctx);
    Json payViolation(const Context& ctx);
    Json notifications(const Context& ctx);                     // any signed-in role: its own messages and unread count
    Json markNotificationsRead(const Context& ctx);
    // ---- administrator ----
    Json adminPending(const Context& ctx);
    Json adminDrivers(const Context& ctx);
    Json adminReviewPermit(const Context& ctx);
    Json adminSuspendPermit(const Context& ctx);
    Json adminDecideCar(const Context& ctx);
    Json adminReviewViolation(const Context& ctx);
    Json adminConfigureZone(const Context& ctx);
    Json adminAnnounce(const Context& ctx);
    Json adminAudit(const Context& ctx);
    Json adminIssueGuest(const Context& ctx);
    Json adminListGuests(const Context& ctx);
    void requirePlateNotOfAnotherDriver(const std::string& plate, const RegisteredDriver& self) const;
    void requirePlateNotKnown(const std::string& plate, const std::string& guestNationalId) const;
    std::string registeredGuestPlate(const std::string& nationalId, const std::string& typed);
    Json guestPlatesJson(const std::string& nationalId) const;
    // ---- security guard ----
    Json guardScan(const Context& ctx);
    Json guardLookupQr(const Context& ctx);
    Json guardLookupGuest(const Context& ctx);
    Json guardLookupManual(const Context& ctx);
    void endSessionOf(std::map<std::string, Session>::iterator found);
    std::shared_ptr<Permit> approveWaiting(const Context& ctx, const std::string& username);
    std::shared_ptr<RegisteredDriver> findDriverForGate(const std::string& who, const std::string& universityId) const;
    Json driverDetails(const RegisteredDriver& driver) const;
    Json guardManualEntry(const Context& ctx);
    Json guardVisitorEnter(const Context& ctx);
    Json guardVisitorLeave(const Context& ctx);
    Json guardVisitors(const Context& ctx);
    Json guardReportViolation(const Context& ctx);
    Json guardGuestEnter(const Context& ctx);
    Json guardVisitorLookup(const Context& ctx);
    Json guardGuestExit(const Context& ctx);
    Json guardCameraUpdate(const Context& ctx);

    // ---- helpers ----
    RegisteredDriver& driverOf(const Context& ctx) const;
    Administrator& adminOf(const Context& ctx) const;
    SecurityGuard& guardOf(const Context& ctx) const;
    std::shared_ptr<RegisteredDriver> findDriver(const std::string& username) const;
    Json driverSummary(const RegisteredDriver& driver) const;
    static std::string need(const Json& body, const std::string& key);           // required text, else a 400
    static PaymentMethod methodFrom(const std::string& word);
    static PermitDuration durationFrom(const std::string& word);
    std::string startSession(const std::shared_ptr<User>& user);
    void tellAdmin(const std::string& message) { staffInbox_->post(admin_->username(), message); }
    void tellGuard(const std::string& message) { staffInbox_->post(guard_->username(), message); }

    AppOptions options_;
    std::stringstream sink_;                                  // what the views print during one request
    std::shared_ptr<InMemoryUniversityDatabase> university_;
    std::shared_ptr<InMemoryDriverRepository> drivers_;
    std::shared_ptr<CampusParking> campus_;
    std::shared_ptr<Administrator> admin_;
    std::shared_ptr<SecurityGuard> guard_;
    std::shared_ptr<StaffInbox> staffInbox_{std::make_shared<StaffInbox>()};   // messages for the admin and the guard
    std::shared_ptr<Gate> entry_;
    std::shared_ptr<Gate> exit_;
    AccountView accountView_{sink_};
    PermitView permitView_{sink_};
    GateView gateView_{sink_};
    VisitorView visitorView_{sink_};
    ViolationView violationView_{sink_};
    VehicleView vehicleView_{sink_};
    ParkingView parkingView_{sink_};
    GuestView guestView_{sink_};
    std::unique_ptr<AccountController> accounts_;
    std::unique_ptr<PermitController> permits_;
    std::unique_ptr<GateController> gates_;
    std::unique_ptr<VisitorController> visitors_;
    std::unique_ptr<ViolationController> violations_;
    std::unique_ptr<VehicleController> vehicles_;
    std::unique_ptr<ParkingController> parking_;
    std::unique_ptr<GuestController> guests_;
    std::unique_ptr<SqliteCampusStore> store_;
    std::map<std::string, Session> sessions_;                 // token -> session
    struct PermitRequest { PermitDuration duration; std::string plate; };
    std::map<std::string, PermitRequest> pendingPermitRequests_;                      // username -> permit asked for together with a new car
    std::map<std::string, std::shared_ptr<PermitApplication>> pendingApplications_;   // username -> waiting application
    std::map<std::string, PaymentMethod> paidInAdvance_;      // username -> how a student paid; the money is taken when the admin approves
    std::map<std::string, std::shared_ptr<QRCode>> qrCodes_;  // code -> QR a driver is holding
    std::map<std::string, std::string> qrOwners_;             // code -> username of the driver who holds it
    std::vector<std::shared_ptr<ParkingSession>> visitorSessions_;
    std::vector<std::string> visitorPlates_;                               // same order: the plate each visitor came in with
    std::map<std::string, std::shared_ptr<AuthorizedGuest>> guestsById_;   // national ID -> guest
    std::map<std::string, std::vector<std::string>> guestPlates_;          // national ID -> the plates the admin registered (the guard cannot change them)
};

}  // namespace campus

#endif  // CAMPUS_APP_H
