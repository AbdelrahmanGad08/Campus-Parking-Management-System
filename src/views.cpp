#include "campus/views.h"

namespace campus {

void ConsoleView::show(const std::string& title, const std::vector<std::string>& lines) {
    *out_ << "\n== " << title << " ==\n";
    for (const auto& line : lines) *out_ << "  " << line << '\n';
}

void ConsoleView::error(const std::string& message) { *out_ << "  [!] " << message << '\n'; }

void AccountView::showRegistration(const RegisteredDriver& driver) {
    std::string vehicles;
    for (const auto& v : driver.vehicles()) {
        vehicles += (vehicles.empty() ? "" : ", ") + v->getLicensePlate() + " [" + toString(v->registrationStatus()) + "]";
    }
    show("Account created", {driver.role() + ": " + driver.fullName() + " (university ID " + driver.universityId() + ")",
                             "Username: " + driver.username() + "   Status: " + toString(driver.accountStatus()),
                             "Vehicles: " + vehicles});
}

void AccountView::showLogin(const User& user) {
    show("Welcome " + user.fullName() + " (" + user.role() + ")", user.menuOptions());
}

void PermitView::showApplication(const PermitApplication& a) {
    show("Permit application", {"#" + std::to_string(a.applicationId()) + " " + toString(a.applicationType()) + " " +
                                toString(a.requestedDuration()) + " -> " + toString(a.status()) +
                                (a.createdBy().empty() ? std::string{} : "   (created by administrator " + a.createdBy() + ")")});
}

void PermitView::showPermit(const Permit& p) {
    show("Permit " + p.permitId(), {"Status: " + toString(p.status()) + "   Fee: " + p.fee().toString() + " EGP",
                                    "Valid " + formatDate(p.issueDate()) + " to " + formatDate(p.expiryDate())});
}

void PermitView::showPayment(const Payment& p) {
    show("Payment recorded", {"#" + std::to_string(p.paymentId()) + ": " + p.getAmount().toString() + " EGP by " +
                              toString(p.getMethod()) + " (" + gatewayName(p.getMethod()) + ")"});
}

void GateView::showQR(const QRCode& qr) { show("QR code", {toString(qr.codeType()) + " code " + qr.codeId()}); }

void GateView::showDecision(const std::string& action, bool allowed, int freeSlots) {
    show("Gate: " + action, {std::string{allowed ? "OPEN" : "CLOSED"} + "   free slots now: " + std::to_string(freeSlots)});
}

void GateView::showDriver(const RegisteredDriver& driver, const Vehicle& vehicle) {
    const auto permit = driver.activePermit();
    show("Driver at the gate", {"Name: " + driver.fullName() + "   University ID: " + driver.universityId(),
                                "Phone: " + driver.phoneNumber() + "   Plate: " + vehicle.getLicensePlate() + "   Permit: " + (permit ? permit->permitId() + " until " + formatDate(permit->expiryDate()) : std::string{"none"}),
                                "Photo: " + (driver.photo().empty() ? std::string{"not provided"} : driver.photo())});
}

void VisitorView::showTicket(const QRCode& qr, const Visitor& visitor) {
    show("Visitor ticket printed", {"Code " + qr.codeId() + "   plate " + qr.plate() + "   passengers " +
                                    std::to_string(visitor.passengerIds().size())});
}

void VisitorView::showFee(int minutes, Money fee) {
    show("Stay fee", {std::to_string(minutes) + " min -> " + fee.toString() + " EGP"});
}

void VisitorView::showExit(Money fee, int freeSlots) {
    show("Visitor left", {"Paid " + fee.toString() + " EGP, gate open, free slots now: " + std::to_string(freeSlots)});
}

void ViolationView::showPending(const std::vector<std::shared_ptr<Violation>>& violations) {
    std::vector<std::string> lines;
    lines.reserve(violations.size() + 1);
    for (const auto& v : violations) {
        lines.push_back("#" + std::to_string(v->violationId()) + " " + v->vehicle()->getLicensePlate() + ": " + v->description() +
                        " (past violations: " + (v->driver().hasPastViolations() ? "yes" : "no") + ")");
    }
    if (lines.empty()) lines.emplace_back("none");
    show("Pending violations", lines);
}

void ViolationView::showRequest(const Violation& v) {
    show("Violation request #" + std::to_string(v.violationId()),
         {"Car: " + v.vehicle()->getLicensePlate() + " (" + v.driver().fullName() + ")",
          "Time: " + formatDateTime(v.violationDate()),
          "What happened: " + v.description(),
          "Camera proof: " + v.cameraEvidence(),
          std::string{"past violations: "} + (v.driver().hasPastViolations() ? "yes" : "no")});
}

void ViolationView::showDecision(const Violation& v) {
    show("Violation #" + std::to_string(v.violationId()),
         {toString(v.status()) + "   fine " + v.fineAmount().toString() + " EGP"});
}

void VehicleView::showRequest(const Vehicle& v) {
    show("Car request", {v.getLicensePlate() + " [" + toString(v.registrationStatus()) + "]   proof: " + v.licenseProof()});
}

void VehicleView::showDecision(const Vehicle& v) {
    show("Car decision", {v.getLicensePlate() + " -> " + toString(v.registrationStatus())});
}

void ParkingView::showZone(const ParkingZone& zone) {
    std::string buildings;
    for (const auto& b : zone.nearbyBuildings()) buildings += (buildings.empty() ? "" : ", ") + b;
    show("Zone " + zone.zoneName(), {"Capacity " + std::to_string(zone.capacity()) + "   for " + toString(zone.assignedCategory()),
                                     "Near: " + (buildings.empty() ? std::string{"-"} : buildings)});
}

void ParkingView::showFreeSlots(const std::vector<std::shared_ptr<ParkingSlot>>& slots, int campusFree) {
    std::vector<std::string> lines;
    lines.reserve(slots.size() + 1);
    if (slots.empty()) lines.emplace_back("All parking slots are occupied for you right now.");
    for (const auto& s : slots) lines.push_back("Free: " + s->location());
    lines.push_back("Campus counter: " + std::to_string(campusFree) + " free");
    show("Free slots", lines);
}

void ParkingView::showSlot(const ParkingSlot& slot) { show("Closest free slot", {slot.location()}); }

void ParkingView::showReport(const Report& report) {
    show(toString(report.reportType()) + " report #" + std::to_string(report.reportId()), {report.getContent()});
}

void GuestView::showPermit(const AuthorizedGuest& guest, const GuestPermit& permit) {
    show("Guest permit " + permit.permitId(), {guest.fullName() + "   reason: " + permit.getVisitReason(),
                                               "Valid until " + formatDate(permit.expiryDate()) + "   vehicles: " + std::to_string(permit.vehicleLimit())});
}

void GuestView::showArrival(const AuthorizedGuest& guest, const std::string& plate, bool allowed, int freeSlots) {
    show("Guest at the gate", {"Name: " + guest.fullName() + "   National ID: " + guest.getNationalId(),
                               "Photo: " + (guest.photo().empty() ? std::string{"not provided"} : guest.photo()) + "   Plate: " + plate,
                               std::string{allowed ? "OPEN" : "CLOSED"} + "   free slots now: " + std::to_string(freeSlots)});
}

void GuestView::showDeparture(const AuthorizedGuest& guest, const std::string& plate, int freeSlots) {
    show("Guest leaves", {guest.fullName() + "   Plate: " + plate, "free slots now: " + std::to_string(freeSlots)});
}

}  // namespace campus
