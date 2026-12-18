#ifndef CAMPUS_VIEWS_H
#define CAMPUS_VIEWS_H
// View layer (V of MVC): formats and shows what a controller gives it.
// Views never change the model.
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "people.h"

namespace campus {

// The controller only knows these two methods (Dependency Inversion).
class View {
public:
    virtual ~View() = default;
    View(const View&) = delete;
    View& operator=(const View&) = delete;
    virtual void show(const std::string& title, const std::vector<std::string>& lines) = 0;
    virtual void error(const std::string& message) = 0;

protected:
    View() = default;
};

class ConsoleView : public View {
public:
    explicit ConsoleView(std::ostream& out = std::cout) : out_{&out} {}   // tests can pass a stringstream
    void show(const std::string& title, const std::vector<std::string>& lines) override;
    void error(const std::string& message) override;

private:
    std::ostream* out_;
};

class AccountView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showRegistration(const RegisteredDriver& driver);
    void showLogin(const User& user);                       // menuOptions() is polymorphic
};

class PermitView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showApplication(const PermitApplication& application);
    void showPermit(const Permit& permit);
    void showPayment(const Payment& payment);
};

class GateView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showQR(const QRCode& qr);
    void showDecision(const std::string& action, bool allowed, int freeSlots);
    void showDriver(const RegisteredDriver& driver, const Vehicle& vehicle);     // FR36: what the guard checks
};

class VisitorView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showTicket(const QRCode& qr, const Visitor& visitor);
    void showFee(int minutes, Money fee);
    void showExit(Money fee, int freeSlots);
};

class ViolationView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showPending(const std::vector<std::shared_ptr<Violation>>& violations);
    void showDecision(const Violation& violation);
    void showRequest(const Violation& violation);                               // FR40: car, time, what happened, history
};

class VehicleView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showRequest(const Vehicle& vehicle);
    void showDecision(const Vehicle& vehicle);
};

class ParkingView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showZone(const ParkingZone& zone);
    void showFreeSlots(const std::vector<std::shared_ptr<ParkingSlot>>& slots, int campusFree);
    void showSlot(const ParkingSlot& slot);
    void showReport(const Report& report);
};

class GuestView : public ConsoleView {
public:
    using ConsoleView::ConsoleView;
    void showPermit(const AuthorizedGuest& guest, const GuestPermit& permit);
    void showArrival(const AuthorizedGuest& guest, const std::string& plate, bool allowed, int freeSlots);   // FR67
    void showDeparture(const AuthorizedGuest& guest, const std::string& plate, int freeSlots);
};

}  // namespace campus

#endif  // CAMPUS_VIEWS_H
