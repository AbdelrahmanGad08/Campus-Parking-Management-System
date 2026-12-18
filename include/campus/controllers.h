#ifndef CAMPUS_CONTROLLERS_H
#define CAMPUS_CONTROLLERS_H
// Controller layer (C of MVC): receives a request, calls the model, then asks a view to show the result.
// Controllers hold no business rules and show nothing to the user themselves: rules live in the model,
// output in the views. (Unexpected failures are also written to the error stream for the developer.)
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

#include "config.h"
#include "people.h"
#include "views.h"

namespace campus {

class Controller {
public:
    virtual ~Controller() = default;
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;

protected:
    explicit Controller(View& errorView) : errorView_{&errorView} {}

    // Runs an action; a business-rule error becomes a message on the view instead of a crash.
    // The result is a null pointer / false / nothing when the action was refused.
    template <class Action>
    auto guarded(Action&& action) -> decltype(action()) {
        try {
            return action();
        } catch (const ParkingError& error) {
            errorView_->error(error.what());
            return decltype(action())();
        } catch (const std::exception& error) {
            // A bug or a system failure, not a rule: the user gets a plain message, the developer gets the detail.
            std::cerr << "[unexpected] " << error.what() << '\n';
            errorView_->error("Something went wrong. The action was not completed.");
            return decltype(action())();
        }
    }

private:
    View* errorView_;
};

using FormData = std::map<std::string, std::string>;

// UC-01: create account and log in (SD1).
class AccountController : public Controller {
public:
    AccountController(AccountView& view, std::shared_ptr<UniversityDatabase> universityDb,
                      std::shared_ptr<DriverRepository> drivers, std::vector<std::shared_ptr<User>> staff = {});
    std::shared_ptr<RegisteredDriver> registerDriver(DriverCategory category, const FormData& data);
    std::shared_ptr<User> login(const std::string& username, const std::string& password);
    // After loading saved accounts: new accounts must get ids above the highest saved one.
    void continueIdsAfter(int highestSavedId) { nextUserId_ = std::max(nextUserId_, highestSavedId); }

private:
    bool usernameTaken(const std::string& username) const;
    std::string registrationProblem(DriverCategory category, const FormData& data) const;   // "" when the form can be accepted

    AccountView* view_;
    std::shared_ptr<UniversityDatabase> universityDb_;
    std::shared_ptr<DriverRepository> drivers_;
    std::vector<std::shared_ptr<User>> staff_;
    int nextUserId_{config::firstDriverId};
};

// UC-02: apply, renew, review, pay for and manage permits (SD3).
class PermitController : public Controller {
public:
    explicit PermitController(PermitView& view) : Controller(view), view_{&view} {}
    std::shared_ptr<PermitApplication> apply(RegisteredDriver& driver, PermitDuration duration);
    std::shared_ptr<PermitApplication> renew(RegisteredDriver& driver, PermitDuration duration);
    std::shared_ptr<Permit> review(Administrator& admin, PermitApplication& application);
    std::shared_ptr<PermitApplication> applyInPerson(Administrator& admin, RegisteredDriver& driver, PermitDuration duration);
    std::shared_ptr<PermitApplication> renewInPerson(Administrator& admin, RegisteredDriver& driver, PermitDuration duration);
    bool payOnline(Student& student, Permit& permit, PaymentMethod method = PaymentMethod::Card);
    bool payFaceToFace(Administrator& admin, Permit& permit);
    bool suspend(Administrator& admin, Permit& permit);
    bool revoke(Administrator& admin, Permit& permit);

private:
    PermitView* view_;
};

// UC-03: enter and exit with a QR code (SD2).
class GateController : public Controller {
public:
    GateController(GateView& view, std::shared_ptr<CampusParking> campus, std::shared_ptr<Gate> entryGate,
                   std::shared_ptr<Gate> exitGate, Clock clock = now);
    std::shared_ptr<QRCode> requestQR(RegisteredDriver& driver, int distanceMeters = 0);   // FR10: only near the gate
    bool scan(SecurityGuard& guard, RegisteredDriver& driver, QRCode& qr, bool guardPressesOk = true);
    bool manualAccess(SecurityGuard& guard, RegisteredDriver& driver, bool entering = true);

private:
    GateView* view_;
    std::shared_ptr<CampusParking> campus_;
    std::shared_ptr<Gate> entryGate_;
    std::shared_ptr<Gate> exitGate_;
    Clock clock_;
    Gate& gateFor(QRType type) const;
};

// UC-04: a second car (FR50-52).
class VehicleController : public Controller {
public:
    explicit VehicleController(VehicleView& view) : Controller(view), view_{&view} {}
    std::shared_ptr<Vehicle> requestSecond(RegisteredDriver& driver, const std::string& plate, const std::string& licenseProof);
    bool decide(Administrator& admin, RegisteredDriver& driver, Vehicle& vehicle, bool accept);

private:
    VehicleView* view_;
};

// Zones, free slots, camera data and occupancy reports (FR27-31, 61, 62, 74-76).
class ParkingController : public Controller {
public:
    ParkingController(ParkingView& view, std::shared_ptr<CampusParking> campus)
        : Controller(view), view_{&view}, campus_{std::move(campus)} {}
    std::shared_ptr<ParkingZone> configureZone(Administrator& admin, const std::string& name, int capacity,
                                               DriverCategory category, const std::vector<std::string>& buildings);
    bool designate(Administrator& admin, ParkingZone& zone, DriverCategory category);
    std::vector<std::shared_ptr<ParkingSlot>> freeSlots(RegisteredDriver& driver);
    std::shared_ptr<ParkingSlot> closestSlot(RegisteredDriver& driver, const std::string& building);
    bool cameraUpdate(int slotId, bool occupied);                       // the cameras tell the system what is occupied
    bool sendOccupancyReport(Administrator& admin, SecurityGuard& guard);
    std::vector<CameraInfo> showCameras(SecurityGuard& guard, const CameraFeed& feed);              // FR35
    std::string openLiveView(SecurityGuard& guard, const CameraFeed& feed, const std::string& cameraId);
    std::shared_ptr<Report> violationReport(Administrator& admin);

private:
    ParkingView* view_;
    std::shared_ptr<CampusParking> campus_;
};

// UC-07: an authorized guest (for example a contractor) comes in and goes out (FR25, 63-67, 80).
class GuestController : public Controller {
public:
    GuestController(GuestView& view, std::shared_ptr<CampusParking> campus, std::shared_ptr<Gate> entryGate,
                    std::shared_ptr<Gate> exitGate)
        : Controller(view), view_{&view}, campus_{std::move(campus)}, entryGate_{std::move(entryGate)}, exitGate_{std::move(exitGate)} {}
    std::shared_ptr<GuestPermit> issue(Administrator& admin, AuthorizedGuest& guest, const std::string& reason, int vehicleLimit = 1);
    bool sendToGuard(Administrator& admin, const std::shared_ptr<AuthorizedGuest>& guest, SecurityGuard& guard);
    bool enter(SecurityGuard& guard, const std::string& nationalId, const std::string& plate);
    bool exit(SecurityGuard& guard, const std::string& nationalId, const std::string& plate);

private:
    GuestView* view_;
    std::shared_ptr<CampusParking> campus_;
    std::shared_ptr<Gate> entryGate_;
    std::shared_ptr<Gate> exitGate_;
    std::map<std::string, std::set<std::string>> carsUsed_;     // permit id -> plates seen (limit 1-2 per permit)
    std::map<std::string, std::set<std::string>> carsInside_;   // national ID -> plates now inside
};

// UC-05 / UC-06: a visitor enters, then pays the stay fee at exit (SD4).
class VisitorController : public Controller {
public:
    VisitorController(VisitorView& view, std::shared_ptr<CampusParking> campus, std::shared_ptr<Gate> entryGate,
                      std::shared_ptr<Gate> exitGate, Clock clock = now);
    std::shared_ptr<ParkingSession> admit(SecurityGuard& guard, const std::string& identityNumber,
                                          const std::vector<std::string>& passengerIds, const std::string& plate);
    bool leave(SecurityGuard& guard, ParkingSession& session, PaymentMethod method = PaymentMethod::Cash);

private:
    VisitorView* view_;
    std::shared_ptr<CampusParking> campus_;
    std::shared_ptr<Gate> entryGate_;
    std::shared_ptr<Gate> exitGate_;
    Clock clock_;
    std::map<int, std::shared_ptr<Vehicle>> vehicles_;      // session id -> the visitor's car
};

// UC-08 / UC-09: the guard reports a violation, the Administrator reviews it (SD5).
class ViolationController : public Controller {
public:
    ViolationController(ViolationView& view, std::shared_ptr<DriverRepository> drivers)
        : Controller(view), view_{&view}, drivers_{std::move(drivers)} {}
    std::shared_ptr<Violation> report(SecurityGuard& guard, const std::string& plate, const std::string& description,
                                      const std::string& cameraProof = "");
    std::vector<std::shared_ptr<Violation>> pending();
    bool review(Administrator& admin, Violation& violation, bool approve, Money fineAmount = Money{});
    bool payFine(RegisteredDriver& driver, Violation& violation, PaymentMethod method = PaymentMethod::Card);
    bool payFaceToFace(Administrator& admin, Violation& violation);

private:
    ViolationView* view_;
    std::shared_ptr<DriverRepository> drivers_;
};

}  // namespace campus

#endif  // CAMPUS_CONTROLLERS_H
