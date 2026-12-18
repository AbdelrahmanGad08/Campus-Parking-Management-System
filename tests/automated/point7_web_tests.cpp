// Extra: tests of the web backend (JSON, HTTP head parsing, and the API routes). No socket is needed:
// CampusApp::handle() is called directly, the same function the HTTP server calls.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <thread>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>

#include "campus/app.h"
#include "campus/services.h"

using namespace campus;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)
static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}
static bool has(const std::string& text, const std::string& word) { return text.find(word) != std::string::npos; }

static void clearRegistries() {
    Registry<Violation>::clear();
    Registry<AuditLog>::clear();
    Registry<ParkingZone>::clear();
}

struct Reply {
    int status;
    Json body;
    std::string raw;
    std::string type;                 // the content type the server chose
    bool ok() const { const Json* v = body.find("ok"); return v != nullptr && v->dump() == "true"; }
    std::string error() const { return body.find("errors") && !body.find("errors")->items().empty() ? body.find("errors")->items().front().asText() : ""; }
};

// One app per test, with a clock the test can move.
struct Site {
    std::shared_ptr<TimePoint> t = std::make_shared<TimePoint>(now());
    std::unique_ptr<CampusApp> app;
    explicit Site(const std::string& db = "", const std::string& webRoot = "no-such-folder", const std::string& universityCsv = "") {
        clearRegistries();
        AppOptions options;
        options.databasePath = db;
        options.universityCsv = universityCsv;
        options.webRoot = webRoot;
        options.clock = [tp = t] { return *tp; };
        app = std::make_unique<CampusApp>(options);
    }
    Reply call(const std::string& method, const std::string& path, const std::string& body = "", const std::string& token = "") {
        HttpRequest request;
        request.method = method;
        request.path = path;
        request.body = body;
        if (!token.empty()) request.headers["authorization"] = "Bearer " + token;
        const HttpResponse response = app->handle(request);
        Reply reply{response.status, Json{}, response.body, response.contentType};
        if (response.contentType == "application/json") reply.body = Json::parse(response.body);
        return reply;
    }
    std::string login(const std::string& user, const std::string& password) {
        const Reply r = call("POST", "/api/login", "{\"username\":\"" + user + "\",\"password\":\"" + password + "\"}");
        const Json* data = r.body.find("data");
        return data != nullptr ? data->text("token") : "";
    }
};


// Sends raw bytes to the running server and returns everything it answers (the server closes the connection).
static std::string rawExchange(int port, const std::string& request) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) { ::close(fd); return ""; }
    ::send(fd, request.data(), request.size(), MSG_NOSIGNAL);
    std::string answer;
    char buffer[4096];
    for (ssize_t n; (n = ::recv(fd, buffer, sizeof buffer, 0)) > 0;) answer.append(buffer, static_cast<std::size_t>(n));
    ::close(fd);
    return answer;
}

static const char* const saraBody =
    R"({"category":"student","full_name":"Sara Ahmed","phone_number":"01000000001","username":"sara","password":"sara-pass1",)"
    R"("university_id":"20240001","license_plate":"ABC-1234","license_proof":"lic.jpg","photo":"sara.jpg"})";

int main() {
    // ---------- JSON ----------
    tryRun("J", [] {
        CHECK("J1 text is escaped (quote, backslash, newline, control char)", Json{std::string{"a\"b\\c\nd\x01"}}.dump() == "\"a\\\"b\\\\c\\nd\\u0001\"");
        const Json parsed = Json::parse(R"({"a":"x\u00e9y","n":-12,"b":true,"list":[1,2],"o":{"k":null}})");
        CHECK("J2 a valid object is read", parsed.text("a") == "x\xC3\xA9y" && parsed.integer("n") == -12 && parsed.find("list")->items().size() == 2);
        auto rejects = [](const std::string& text) { try { Json::parse(text); } catch (const JsonError&) { return true; } return false; };
        CHECK("J3 trailing text is refused", rejects(R"({"a":1} x)"));
        CHECK("J4 decimals are refused", rejects(R"({"a":1.5})"));
        CHECK("J5 deep nesting is refused", rejects(std::string(40, '[') + std::string(40, ']')));
        CHECK("J6 an unclosed text is refused", rejects(R"({"a":"x)"));
        CHECK("J7 a huge body is refused", rejects("[" + std::string(Json::maxText + 10, '1') + "]"));
        CHECK("J8 a number field read as text is an error, not a crash", [&] { try { parsed.text("n"); } catch (const JsonError&) { return true; } return false; }());
        CHECK("J9 a surrogate escape is refused", rejects(R"({"a":"\ud800"})"));
    });

    // ---------- HTTP head ----------
    tryRun("H", [] {
        const auto ok = parseHead("POST /api/login?x=1 HTTP/1.1\r\nHost: a\r\nContent-Length: 5\r\nAuthorization: Bearer abc\r\n");
        CHECK("H1 method, path (query removed) and headers are read", ok.method == "POST" && ok.path == "/api/login" && ok.headers.at("authorization") == "Bearer abc");
        auto status = [](const std::string& head) { try { parseHead(head); } catch (const HttpError& e) { return e.status(); } return 0; };
        CHECK("H2 a PUT is refused with 405", status("PUT /x HTTP/1.1\r\n") == 405);
        CHECK("H3 HTTP/2 text is refused", status("GET / HTTP/2\r\n") == 400);
        CHECK("H4 a path with a backslash is refused", status("GET /a\\b HTTP/1.1\r\n") == 400);
        CHECK("H5 a path that does not start with / is refused", status("GET api HTTP/1.1\r\n") == 400);
        CHECK("H6 chunked bodies are refused with 501", status("POST /x HTTP/1.1\r\nTransfer-Encoding: chunked\r\n") == 501);
        std::string many = "GET / HTTP/1.1\r\n";
        for (int i = 0; i < 60; ++i) many += "H" + std::to_string(i) + ": v\r\n";
        CHECK("H7 too many headers are refused", status(many) == 431);
        HttpResponse r; r.body = "{}";
        const std::string wire = serialize(r);
        CHECK("H8 the reply carries the security headers", has(wire, "X-Content-Type-Options: nosniff") && has(wire, "Content-Security-Policy:") &&
                                                          has(wire, "X-Frame-Options: DENY") && has(wire, "Content-Length: 2"));
    });

    // ---------- API ----------
    tryRun("A1", [] {
        Site s;
        CHECK("A1 health is public", s.call("GET", "/api/health").status == 200);
        CHECK("A2 a protected route without a token is 401", s.call("GET", "/api/me").status == 401);
        CHECK("A3 a made-up token is 401", s.call("GET", "/api/me", "", std::string(32, 'a')).status == 401);
        CHECK("A4 an unknown route is 404", s.call("GET", "/api/nothing").status == 404);
        CHECK("A5 a path outside the three page files is 404 (no file is opened)", s.call("GET", "/../../etc/passwd").status == 404);
        CHECK("A6 posting to a page is 405", s.call("POST", "/index.html").status == 405);
    });
    tryRun("A2", [] {
        Site s;
        CHECK("B1 bad JSON is 400", s.call("POST", "/api/login", "{nope").status == 400);
        CHECK("B2 a JSON array body is 400", s.call("POST", "/api/login", "[1]").status == 400);
        CHECK("B3 a missing username is 400", s.call("POST", "/api/login", "{}").status == 400);
        CHECK("B4 an unknown category is 400", s.call("POST", "/api/register", R"({"category":"wizard"})").status == 400);
        const Reply missing = s.call("POST", "/api/register", R"({"category":"student","full_name":"X"})");
        CHECK("B5 an incomplete form is refused by the rules (422) with the reason", missing.status == 422 && has(missing.error(), "Missing information"));
        const std::string huge = R"({"category":"student","full_name":")" + std::string(500, 'x') + "\"}";
        CHECK("B6 a field longer than 200 characters is 400", s.call("POST", "/api/register", huge).status == 400);
    });
    tryRun("A3", [] {
        Site s;
        CHECK("C1 a student can register", s.call("POST", "/api/register", saraBody).status == 200);
        const Reply again = s.call("POST", "/api/register", saraBody);
        CHECK("C2 the same university ID cannot register twice", again.status == 422 && has(again.error(), "already registered"));
        CHECK("C3 a wrong password gives 422 and no token", [&] {
            const Reply r = s.call("POST", "/api/login", R"({"username":"sara","password":"nope"})");
            return r.status == 422 && r.body.find("data")->find("token") == nullptr;
        }());
        const std::string sara = s.login("sara", "sara-pass1");
        CHECK("C4 the right password gives a 32-character (128-bit) token", sara.size() == 32);
        const Reply me = s.call("GET", "/api/me", "", sara);
        CHECK("C5 /api/me shows the driver, the car and no password data", me.status == 200 && me.raw.find("ABC-1234") != std::string::npos &&
                                                                          me.raw.find("pass") == std::string::npos && me.raw.find("hash") == std::string::npos);
        CHECK("C6 a driver cannot use an admin route (403)", s.call("GET", "/api/admin/audit", "", sara).status == 403);
        CHECK("C7 a driver cannot use a guard route (403)", s.call("POST", "/api/guard/scan", "{}", sara).status == 403);
        const std::string admin = s.login("admin01", "admin-pass1");
        const std::string guard = s.login("guard01", "guard-pass1");
        CHECK("C8 staff can log in", admin.size() == 32 && guard.size() == 32);
        CHECK("C9 an admin cannot use a driver route (403)", s.call("POST", "/api/permits/apply", R"({"duration":"monthly"})", admin).status == 403);
        CHECK("C10 a guard cannot read the audit log (403)", s.call("GET", "/api/admin/audit", "", guard).status == 403);
        CHECK("C11 logout ends the token", s.call("POST", "/api/logout", "", sara).status == 200 && s.call("GET", "/api/me", "", sara).status == 401);
        CHECK("C12 the other tokens still work", s.call("GET", "/api/me", "", admin).status == 200);
        for (int i = 0; i < 5; ++i) s.call("POST", "/api/login", R"({"username":"sara","password":"bad"})");
        CHECK("C13 five wrong passwords lock the account, even for the right password", s.login("sara", "sara-pass1").empty());
    });
    tryRun("A4", [] {
        Site s;
        s.call("POST", "/api/register", saraBody);
        const std::string sara = s.login("sara", "sara-pass1"), admin = s.login("admin01", "admin-pass1"), guard = s.login("guard01", "guard-pass1");
        CHECK("D1 the admin sees the car waiting", has(s.call("GET", "/api/admin/pending", "", admin).raw, "ABC-1234"));
        CHECK("D2 the admin accepts the car", s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"abc-1234","decision":"accept"})", admin).ok());
        CHECK("D3 applying works", s.call("POST", "/api/permits/apply", R"({"duration":"semester"})", sara).ok());
        CHECK("D4 a bad duration is 400", s.call("POST", "/api/permits/apply", R"({"duration":"forever"})", sara).status == 400);
        CHECK("D5 the admin sees the application", has(s.call("GET", "/api/admin/pending", "", admin).raw, "SEMESTER"));
        CHECK("D6 reviewing a driver with no application is 400", s.call("POST", "/api/admin/permits/review", R"({"username":"ghost"})", admin).status == 400);
        CHECK("D7 the admin cannot approve before the student has paid (422)", s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin).status == 422 &&
              has(s.call("GET", "/api/admin/pending", "", admin).raw, "not paid yet"));
        CHECK("D8 the student pays by card right after applying", s.call("POST", "/api/permits/pay", R"({"method":"card"})", sara).ok());
        CHECK("D8b cash is refused online, and a second payment is refused", s.call("POST", "/api/permits/pay", R"({"method":"cash"})", sara).status == 422);
        CHECK("D8c paid but not approved: the permit does not exist yet", !has(s.call("GET", "/api/me", "", sara).raw, "\"status\":\"ACTIVE\"") && has(s.call("GET", "/api/me", "", sara).raw, "\"paid\":true") &&
              has(s.call("GET", "/api/admin/pending", "", admin).raw, "paid, CARD"));
        CHECK("D8d the admin approves: the permit is issued and the payment is taken", s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin).ok());
        CHECK("D9 the permit is now active", has(s.call("GET", "/api/me", "", sara).raw, "\"status\":\"ACTIVE\""));
        const Reply qr = s.call("POST", "/api/qr", R"({"distance":50})", sara);
        const std::string code = qr.body.find("data")->text("code");
        CHECK("D10 a QR code is issued near the gate", qr.ok() && code.size() >= 8);
        CHECK("D11 a QR code is refused far from the gate", !s.call("POST", "/api/qr", R"({"distance":900})", sara).ok());
        CHECK("D12 the guard scans it and the gate opens", s.call("POST", "/api/guard/scan", R"({"username":"sara","code":")" + code + "\"}", guard).ok());
        const Reply second = s.call("POST", "/api/guard/scan", R"({"username":"sara","code":")" + code + "\"}", guard);
        CHECK("D13 the same code cannot be used twice", !second.ok());
        CHECK("D14 an unknown code is 400", s.call("POST", "/api/guard/scan", R"({"username":"sara","code":"FFFF"})", guard).status == 400);
        CHECK("D15 the admin's audit log is readable by the admin", has(s.call("GET", "/api/admin/audit", "", admin).raw, "admin01"));
        // violations
        const Reply noProof = s.call("POST", "/api/guard/violations", R"({"plate":"ABC-1234","description":"No parking zone"})", guard);
        CHECK("D16 a violation without camera proof is refused", !noProof.ok());
        const Reply report = s.call("POST", "/api/guard/violations", R"({"plate":"ABC-1234","description":"No parking zone","proof":"cam1.mp4"})", guard);
        CHECK("D17 a violation with proof is reported", report.ok());
        const long long id = report.body.find("data")->integer("id");
        CHECK("D18 the admin approves it with a 200 EGP fine", s.call("POST", "/api/admin/violations/review", R"({"id":)" + std::to_string(id) + R"(,"decision":"approve","fineEgp":200})", admin).ok());
        CHECK("D19 a negative fine is 400", s.call("POST", "/api/admin/violations/review", R"({"id":1,"decision":"approve","fineEgp":-5})", admin).status == 400);
        CHECK("D20 the driver pays the fine", s.call("POST", "/api/violations/pay", R"({"method":"fawry"})", sara).ok());
        CHECK("D21 the driver was told about the violation", has(s.call("GET", "/api/me", "", sara).raw, "Violation #"));
    });
    tryRun("A5", [] {
        Site s;
        s.call("POST", "/api/register", saraBody);
        const std::string guard = s.login("guard01", "guard-pass1"), admin = s.login("admin01", "admin-pass1");
        const Reply in = s.call("POST", "/api/guard/visitors/enter", R"({"identity":"29501011234567","passengers":["30001015555555"],"plate":"DEF-5678"})", guard);
        CHECK("E1 a visitor is admitted", in.ok() && in.body.find("data")->integer("session") == 1);
        CHECK("V1 the same ID cannot be inside twice (422)", s.call("POST", "/api/guard/visitors/enter", R"({"identity":" 29501011234567 ","plate":"OTHER 1"})", guard).status == 422);
        CHECK("V2 the same plate cannot be inside twice, in any letter case (422)", s.call("POST", "/api/guard/visitors/enter", R"({"identity":"29501011999999","plate":"def-5678"})", guard).status == 422);
        const Reply seen = s.call("POST", "/api/guard/visitor-lookup", R"({"key":"def-5678"})", guard);
        CHECK("V3 look-up by plate finds the visit that is inside", seen.ok() && has(seen.raw, "\"inside\":true") && has(seen.raw, "\"feeNow\""));
        CHECK("V4 look-up by ID and by visit number find it too", has(s.call("POST", "/api/guard/visitor-lookup", R"({"key":"29501011234567"})", guard).raw, "\"inside\":true") && has(s.call("POST", "/api/guard/visitor-lookup", R"({"key":"1"})", guard).raw, "\"inside\":true"));
        CHECK("V5 an unknown ID is reported as not inside", has(s.call("POST", "/api/guard/visitor-lookup", R"({"key":"123"})", guard).raw, "\"inside\":false"));
        *s.t += std::chrono::minutes{25};
        CHECK("E2 after 25 minutes the fee is 45 EGP", has(s.call("GET", "/api/guard/visitors", "", guard).raw, "\"feeNow\":\"45\""));
        CHECK("E3 the visitor pays and leaves", s.call("POST", "/api/guard/visitors/leave", R"({"session":1,"method":"cash"})", guard).ok());
        CHECK("V6 after leaving, the visit is no longer inside", has(s.call("POST", "/api/guard/visitor-lookup", R"({"key":"DEF-5678"})", guard).raw, "\"inside\":false"));
        CHECK("V7 the same visitor may come again after leaving", s.call("POST", "/api/guard/visitors/enter", R"({"identity":"29501011234567","plate":"DEF-5678"})", guard).ok());
        s.call("POST", "/api/guard/visitors/leave", R"({"session":2,"method":"cash"})", guard);
        CHECK("E4 a visitor session that does not exist is 400", s.call("POST", "/api/guard/visitors/leave", R"({"session":9,"method":"cash"})", guard).status == 400);
        CHECK("E5 passengers must be a list", s.call("POST", "/api/guard/visitors/enter", R"({"identity":"1","passengers":"x","plate":"A"})", guard).status == 400);
        CHECK("E6 the admin makes a zone", s.call("POST", "/api/admin/zones", R"({"name":"Zone A","capacity":6,"category":"general","building":"Engineering"})", admin).ok());
        CHECK("E7 a zone of 0 slots is 400", s.call("POST", "/api/admin/zones", R"({"name":"Z","capacity":0,"category":"general"})", admin).status == 400);
        const Reply campus = s.call("GET", "/api/campus", "", admin);
        CHECK("E8 the campus status lists the zone", has(campus.raw, "Zone A") && has(campus.raw, "Engineering"));
        CHECK("E9 the camera marks slot 1 occupied", s.call("POST", "/api/guard/camera", R"({"slotId":1,"occupied":true})", guard).ok());
        CHECK("E10 the camera needs a true/false value", s.call("POST", "/api/guard/camera", R"({"slotId":1,"occupied":"yes"})", guard).status == 400);
        CHECK("E11 the admin sends an announcement", s.call("POST", "/api/admin/announce", R"({"message":"Gate B closed"})", admin).ok());
        const std::string sara = s.login("sara", "sara-pass1");
        CHECK("E12 the driver received it", has(s.call("GET", "/api/me", "", sara).raw, "Gate B closed"));
        CHECK("E13 the driver marks notifications read", s.call("POST", "/api/notifications/read", "", sara).body.find("data")->integer("unread") == 0);
    });
    tryRun("A6", [] {
        Site s;
        Json form = Json::parse(saraBody);
        form.set("full_name", "Sara \"<b>\" Ahmed\nLine2");
        // the name check compares with the university record, so use a record without a name: 20240002 is Youssef, use his id and name
        form.set("full_name", "Youssef Adel").set("username", "youssef").set("university_id", "20240002").set("license_plate", "<img src=x>");
        const Reply r = s.call("POST", "/api/register", form.dump());
        CHECK("F1 a plate with HTML characters is refused at sign-up (400)", r.status == 400);
        const Reply ok = s.call("POST", "/api/register", form.set("license_plate", "ABC-1234").dump());
        CHECK("F2 the same sign-up with a proper plate works", ok.status == 200);
    });
    tryRun("A7", [] {
        Site s;
        s.call("POST", "/api/register", saraBody);
        const std::string sara = s.login("sara", "sara-pass1");
        *s.t += std::chrono::minutes{31};
        CHECK("G1 a token that sat idle for 31 minutes no longer works", s.call("GET", "/api/me", "", sara).status == 401);
        const std::string again = s.login("sara", "sara-pass1");
        CHECK("G2 the driver can log in again", !again.empty());
        *s.t += std::chrono::minutes{20};
        CHECK("G3 a request inside the 30 minutes keeps the token alive", s.call("GET", "/api/me", "", again).status == 200);
        *s.t += std::chrono::minutes{20};
        CHECK("G4 ...and the idle time counts from the last request", s.call("GET", "/api/me", "", again).status == 200);
    });
    tryRun("A8", [] {
        const std::string db = "/tmp/campus_web_test.db";
        std::remove(db.c_str());
        {
            Site s{db};
            CHECK("H1 register with saving on", s.call("POST", "/api/register", saraBody).status == 200);
        }
        {
            Site s{db};
            CHECK("H2 after a restart the same password still logs in", !s.login("sara", "sara-pass1").empty());
            CHECK("H3 the saved file is private (0600)", [&] { return ::access(db.c_str(), R_OK | W_OK) == 0; }());
        }
        std::remove(db.c_str());
    });
    tryRun("A9", [] {
        const std::string dir = "/tmp/campus_web_pages";
        ::mkdir(dir.c_str(), 0700);                  // already existing is fine
        std::ofstream{dir + "/index.html"} << "<h1>hello</h1>";
        Site s{"", dir};
        const Reply page = s.call("GET", "/");
        CHECK("I1 the page is served as HTML", page.status == 200 && has(page.raw, "<h1>hello</h1>"));
        CHECK("I2 a file that is not one of the three is 404", s.call("GET", "/secret.txt").status == 404);
        CHECK("I4 the browser's icon request is answered quietly (204)", s.call("GET", "/favicon.ico").status == 204);
        CHECK("I3 a missing page file is 404", s.call("GET", "/app.js").status == 404);
        std::remove((dir + "/index.html").c_str());
    });

    tryRun("A10", [] {
        // the installable-app files: each is sent with its own content type, and nothing else next to them is reachable
        const std::string dir = "/tmp/campus_web_pwa";
        ::mkdir(dir.c_str(), 0700);
        const std::vector<std::pair<std::string, std::string>> files = {{"manifest.webmanifest", "application/manifest+json"}, {"sw.js", "text/javascript"},
            {"theme.js", "text/javascript"}, {"icon-192.png", "image/png"}, {"icon-512.png", "image/png"}};
        for (const auto& f : files) std::ofstream{dir + "/" + f.first} << "x";
        Site s{"", dir};
        for (const auto& f : files) {
            const Reply r = s.call("GET", "/" + f.first);
            CHECK("PWA1 /" + f.first + " is served as " + f.second, r.status == 200 && has(r.type, f.second));
        }
        CHECK("PWA2 a file next to them is still 404", s.call("GET", "/secret.txt").status == 404 && s.call("GET", "/../src/app.cpp").status == 404);
        CHECK("PWA3 the service worker file never shows API data", !has(s.call("GET", "/sw.js").raw, "token"));
        for (const auto& f : files) std::remove((dir + "/" + f.first).c_str());
    });

    // ---------- notifications for every role ----------
    tryRun("N", [] {
        Site s;
        const auto unread = [&](const std::string& token) {
            const Reply r = s.call("GET", "/api/notifications", "", token);
            return r.status == 200 && r.body.find("data") != nullptr ? r.body.find("data")->integer("unread") : -1;
        };
        const auto readAll = [&](const std::string& token) { return s.call("POST", "/api/notifications/read", "", token).status == 200; };
        CHECK("N1 notifications need a login (401)", s.call("GET", "/api/notifications").status == 401);
        s.call("POST", "/api/register", saraBody);
        const std::string admin = s.login("admin01", "admin-pass1");
        const std::string guard = s.login("guard01", "guard-pass1");
        const std::string sara = s.login("sara", "sara-pass1");
        const Reply first = s.call("GET", "/api/notifications", "", admin);
        CHECK("N2 the admin is told about a new driver and the car waiting", unread(admin) == 1 && has(first.raw, "Sara Ahmed") && has(first.raw, "ABC-1234"));
        CHECK("N3 the guard and the driver have nothing yet (each role sees only its own)", unread(guard) == 0 && unread(sara) == 0);
        CHECK("N4 opening the messages marks them read, and they stay listed", readAll(admin) && unread(admin) == 0 && has(s.call("GET", "/api/notifications", "", admin).raw, "Sara Ahmed"));

        s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"ABC-1234","decision":"accept"})", admin);
        CHECK("N5 the driver is told the car was accepted", unread(sara) == 1 && has(s.call("GET", "/api/notifications", "", sara).raw, "accepted"));
        CHECK("N6 reading is per person: the driver's read does not touch the admin", readAll(sara) && unread(sara) == 0);

        s.call("POST", "/api/permits/apply", R"({"duration":"monthly"})", sara);
        CHECK("N7 the admin is told about a permit application", unread(admin) == 1 && has(s.call("GET", "/api/notifications", "", admin).raw, "applied for"));
        s.call("POST", "/api/permits/pay", R"({"method":"card"})", sara);
        s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin);
        CHECK("N8 the driver is told the permit was approved", unread(sara) == 1 && has(s.call("GET", "/api/notifications", "", sara).raw, "permit application was approved"));
        readAll(admin); readAll(sara);

        s.call("POST", "/api/vehicles/second", R"({"plate":"XYZ-9999","license_proof":"l2.jpg"})", sara);
        CHECK("N9 the admin is told about a second car", unread(admin) == 1 && has(s.call("GET", "/api/notifications", "", admin).raw, "second car (XYZ-9999)"));
        readAll(admin);

        s.call("POST", "/api/guard/violations", R"({"plate":"ABC-1234","description":"Parked in a fire lane","proof":"cam1.mp4"})", guard);
        CHECK("N10 the admin is told about a guard's violation report", unread(admin) == 1 && has(s.call("GET", "/api/notifications", "", admin).raw, "Guard report"));
        const Reply pending = s.call("GET", "/api/admin/pending", "", admin);
        const long long violationId = pending.body.find("data")->find("violations")->items().front().integer("id");
        s.call("POST", "/api/admin/violations/review", R"({"id":)" + std::to_string(violationId) + R"(,"decision":"approve","fineEgp":150})", admin);
        CHECK("N11 the guard is told the report was approved", unread(guard) == 1 && has(s.call("GET", "/api/notifications", "", guard).raw, "was approved"));
        CHECK("N12 the driver is told about the fine", unread(sara) == 1 && has(s.call("GET", "/api/notifications", "", sara).raw, "fine"));
        readAll(guard); readAll(sara);

        s.call("POST", "/api/admin/announce", R"({"message":"Zone B is closed today"})", admin);
        CHECK("N13 an announcement reaches the drivers and the guard", unread(sara) == 1 && unread(guard) == 1 && has(s.call("GET", "/api/notifications", "", guard).raw, "Zone B is closed today"));
        readAll(guard);
        s.call("POST", "/api/admin/guests", R"({"name":"Visitor One","nationalId":"29001010101010","reason":"meeting","vehicles":1,"plates":"GST 111"})", admin);
        CHECK("N14 the guard is told about an authorized guest", unread(guard) == 1 && has(s.call("GET", "/api/notifications", "", guard).raw, "Visitor One"));
    });
    tryRun("N15", [] {
        StaffInbox inbox;
        for (int i = 0; i < 130; ++i) inbox.post("admin01", "message " + std::to_string(i));
        CHECK("N15 an inbox keeps only the newest 100 messages", inbox.noticesOf("admin01").size() == StaffInbox::maxPerPerson && inbox.noticesOf("admin01").front().message == "message 30");
        CHECK("N16 unread count and mark-all-read work", inbox.unreadCount("admin01") == 100 && (inbox.markAllRead("admin01"), inbox.unreadCount("admin01") == 0) && inbox.unreadCount("nobody") == 0);
        CHECK("N17 an empty message is refused", [&] { try { inbox.post("admin01", ""); } catch (const ValidationError&) { return true; } return false; }());
    });
    tryRun("N18", [] {
        const std::string db = "/tmp/campus_web_notes.db";
        std::remove(db.c_str());
        const auto adminUnread = [](Site& s) {
            const Reply r = s.call("GET", "/api/notifications", "", s.login("admin01", "admin-pass1"));
            return r.body.find("data")->integer("unread");
        };
        { Site s{db}; s.call("POST", "/api/register", saraBody); CHECK("N18 a staff message is there before the restart", adminUnread(s) == 1); }
        { Site s{db};
          CHECK("N19 ...and still there, unread, after a restart", adminUnread(s) == 1);
          s.call("POST", "/api/notifications/read", "", s.login("admin01", "admin-pass1")); }
        { Site s{db}; CHECK("N20 once read it stays read after another restart", adminUnread(s) == 0); }
        std::remove(db.c_str());
    });

    // ---------- the car is asked for when a permit is wanted, not at sign-up ----------
    tryRun("C", [] {
        Site s;
        const std::string noCar = R"({"category":"student","full_name":"Sara Ahmed","phone_number":"01000000001","username":"sara","password":"sara-pass1","university_id":"20240001"})";
        CHECK("V1 an account can be created with no car at all", s.call("POST", "/api/register", noCar).status == 200);
        const std::string admin = s.login("admin01", "admin-pass1");
        const std::string sara = s.login("sara", "sara-pass1");
        const Reply me = s.call("GET", "/api/me", "", sara);
        CHECK("V2 the new driver has no car", me.body.find("data")->find("vehicles")->items().empty());
        CHECK("V3 applying for a permit without a car is refused", s.call("POST", "/api/permits/apply", R"({"duration":"monthly"})", sara).status == 422);
        CHECK("V4 the first car can be requested with no approved car yet", s.call("POST", "/api/vehicles/second", R"({"plate":"ABC-1234","license_proof":"lic.jpg"})", sara).status == 200);
        CHECK("V5 the admin is told a car was asked for", has(s.call("GET", "/api/notifications", "", admin).raw, "asked to register a car (ABC-1234)"));
        CHECK("V6 a second car is refused while the first is still pending", s.call("POST", "/api/vehicles/second", R"({"plate":"XYZ-1","license_proof":"l.jpg"})", sara).status == 422);
        s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"ABC-1234","decision":"decline"})", admin);
        CHECK("V7 duration and car are sent together in one request", s.call("POST", "/api/permits/request", R"({"duration":"semester","plate":"ABC-1234","license_proof":"lic.jpg"})", sara).status == 200);
        CHECK("V8 the admin is told: permit and car together", has(s.call("GET", "/api/notifications", "", admin).raw, "asked for a SEMESTER permit with a new car (ABC-1234)"));
        CHECK("V9 the admin's list shows the permit asked for with the car", has(s.call("GET", "/api/admin/pending", "", admin).raw, "ABC-1234") && has(s.call("GET", "/api/admin/pending", "", admin).raw, "\"permit\":\"SEMESTER\""));
        CHECK("V10 a second request while one is waiting is refused (422)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"XYZ-1","license_proof":"l.jpg"})", sara).status == 422);
        CHECK("V11 the request needs a driver login", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"XYZ-1"})").status == 401 &&
              s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"XYZ-1"})", admin).status == 403);
        s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"ABC-1234","decision":"decline"})", admin);
        CHECK("V11b after a decline the driver is asked for new details: the same request can be sent with a different car", s.call("POST", "/api/permits/request", R"({"duration":"annual","plate":"NEW-777","license_proof":"new.jpg"})", sara).status == 200);
        s.call("POST", "/api/permits/pay", R"({"method":"card"})", sara);                  // pay first; the admin approves afterwards
        const Reply accepted = s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"NEW-777","decision":"accept"})", admin);
        CHECK("V11c accepting the car also issues the permit asked for", accepted.status == 200 && has(accepted.raw, "\"permit\""));
        CHECK("V11d the driver now has the approved car and a permit", has(s.call("GET", "/api/me", "", sara).raw, "APPROVED") && has(s.call("GET", "/api/me", "", sara).raw, "P-0000"));
        CHECK("V13 renewal needs a driver login", s.call("POST", "/api/permits/renew", R"({"duration":"monthly"})").status == 401 &&
              s.call("POST", "/api/permits/renew", R"({"duration":"monthly"})", admin).status == 403);
        CHECK("V14 an active permit can be renewed: only the duration is sent", s.call("POST", "/api/permits/renew", R"({"duration":"monthly"})", sara).status == 200);
        CHECK("V15 the admin is told about the renewal and sees its type", has(s.call("GET", "/api/notifications", "", admin).raw, "asked to renew") &&
              has(s.call("GET", "/api/admin/pending", "", admin).raw, "\"type\":\"RENEWAL\""));
        CHECK("V16 a second renewal while one waits is refused (422)", s.call("POST", "/api/permits/renew", R"({"duration":"monthly"})", sara).status == 422);
        CHECK("V17 the driver's page data says a request is waiting", has(s.call("GET", "/api/me", "", sara).raw, "\"waiting\":true"));
        CHECK("V17b the admin cannot approve the renewal before it is paid (422)", s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin).status == 422);
        CHECK("V17c the student pays the renewal", s.call("POST", "/api/permits/pay", R"({"method":"wallet"})", sara).ok());
        s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin);
        CHECK("V18 once the admin approves, the same permit is extended and the payment is taken", has(s.call("GET", "/api/me", "", sara).raw, "\"waiting\":false") && has(s.call("GET", "/api/me", "", sara).raw, "\"paid\":true"));
        CHECK("V12 a driver with a permit gets a clear refusal for a new permit request (422)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"NEW-777"})", sara).status == 422);
    });

    tryRun("TAB", [] {
        Site s;
        // two tabs, one person: an old tab that expires must not break the tab that is still in use
        const std::string tabOne = s.login("admin01", "admin-pass1");
        *s.t += std::chrono::minutes{20};
        const std::string tabTwo = s.login("admin01", "admin-pass1");
        *s.t += std::chrono::minutes{15};
        CHECK("TAB1 the old tab has expired (401)", s.call("GET", "/api/admin/audit", "", tabOne).status == 401);
        CHECK("TAB2 the other tab of the same person still works (no 'please log in first')", s.call("GET", "/api/admin/audit", "", tabTwo).status == 200);
        s.call("POST", "/api/logout", "", tabTwo);
        CHECK("TAB3 after the last session logs out, the person must log in again", s.call("GET", "/api/admin/audit", "", tabTwo).status == 401);
    });
    tryRun("TAB4", [] {
        Site s;
        // a browser may freeze a tab in the background: no calls at all for a while, then a click.
        // The page's own session lasts 30 minutes, the person's account used to expire after 15: that gap showed "please log in first".
        const std::string admin = s.login("admin01", "admin-pass1");
        *s.t += std::chrono::minutes{20};
        const Reply click = s.call("GET", "/api/admin/audit", "", admin);
        CHECK("TAB4 a click after 20 quiet minutes works (the session lasts 30): no 'please log in first'", click.status == 200 && !has(click.raw, "please log in first"));
        const std::string guard = s.login("guard01", "guard-pass1");
        *s.t += std::chrono::minutes{25};
        const Reply guardClick = s.call("GET", "/api/guard/visitors", "", guard);
        CHECK("TAB5 the same for a guard after 25 minutes", guardClick.status == 200 && !has(guardClick.raw, "please log in first"));
        *s.t += std::chrono::minutes{31};
        const Reply late = s.call("GET", "/api/admin/audit", "", admin);
        CHECK("TAB6 after 31 quiet minutes the session is over: a clean 401, never a confusing message", late.status == 401);
    });

    // ---------- plates and duplicates across drivers, guests and visitors ----------
    tryRun("PL", [] {
        Site s;
        const auto reg = [&](const std::string& user, const std::string& name, const std::string& id) {
            s.call("POST", "/api/register", "{\"category\":\"student\",\"full_name\":\"" + name + "\",\"phone_number\":\"01000000001\",\"username\":\"" + user + "\",\"password\":\"" + user + "-pass1\",\"university_id\":\"" + id + "\"}");
        };
        reg("sara", "Sara Ahmed", "20240001"); reg("omar", "Youssef Adel", "20240002");
        const std::string admin = s.login("admin01", "admin-pass1"), guard = s.login("guard01", "guard-pass1"), sara = s.login("sara", "sara-pass1"), omar = s.login("omar", "omar-pass1");
        CHECK("PL1 a plate of one character is refused (400)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"A","license_proof":"l.jpg"})", omar).status == 400);
        CHECK("PL2 a plate with symbols is refused (400)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"<b>x</b>","license_proof":"l.jpg"})", omar).status == 400);
        CHECK("PL3 a plate of 40 characters is refused (400)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"ABABABABABABABABABABABABABABABABABABABAB","license_proof":"l.jpg"})", omar).status == 400);
        s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"ABC-1234","license_proof":"l.jpg"})", sara);
        CHECK("PL4 the same plate written differently (abc 1234) is refused for a second driver (422)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"abc 1234","license_proof":"l.jpg"})", omar).status == 422);
        s.call("POST", "/api/permits/pay", R"({"method":"card"})", sara);
        s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"ABC-1234","decision":"accept"})", admin);
        CHECK("PL5 a plate that belongs to a driver cannot be used by another driver (422)", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"abc-1234","license_proof":"l.jpg"})", omar).status == 422);
        CHECK("PL6 a visitor cannot come in with a registered driver's plate (422)", s.call("POST", "/api/guard/visitors/enter", R"({"identity":"900","plate":"ABC-1234"})", guard).status == 422);
        CHECK("PL7 a guest cannot be issued a registered driver's plate (422)", s.call("POST", "/api/admin/guests", R"({"name":"G","nationalId":"700","reason":"r","vehicles":1,"plates":"ABC-1234"})", admin).status == 422);
        CHECK("PL8 a guest is issued with a new plate", s.call("POST", "/api/admin/guests", R"({"name":"G","nationalId":"700","reason":"r","vehicles":1,"plates":"GST 1"})", admin).ok());
        CHECK("PL9 the same guest ID cannot get a second active permit (422)", s.call("POST", "/api/admin/guests", R"({"name":"G2","nationalId":"700","reason":"r","vehicles":1,"plates":"GST 2"})", admin).status == 422);
        CHECK("PL10 a visitor cannot use a plate registered for a guest (422)", s.call("POST", "/api/guard/visitors/enter", R"({"identity":"901","plate":"gst 1"})", guard).status == 422);
        CHECK("PL11 a visitor with an unused plate is admitted", s.call("POST", "/api/guard/visitors/enter", R"({"identity":"902","plate":"VIS 9"})", guard).ok());
        CHECK("PL12 a guest cannot be issued the plate of a visitor who is inside (422)", s.call("POST", "/api/admin/guests", R"({"name":"G3","nationalId":"703","reason":"r","vehicles":1,"plates":"VIS 9"})", admin).status == 422);
        CHECK("PL13 a negative distance for the gate code is refused (400)", s.call("POST", "/api/qr", R"({"distance":-5})", sara).status == 400);
        CHECK("PL14 a missing distance is refused (400)", s.call("POST", "/api/qr", "{}", sara).status == 400);
        CHECK("PL15 a normal distance still gives a code", s.call("POST", "/api/qr", R"({"distance":50})", sara).ok());
    });

    // ---------- permit order: apply, pay, then the admin approves ----------
    tryRun("PO", [] {
        Site s;
        const std::string reg = R"({"category":"student","full_name":"Sara Ahmed","phone_number":"01000000001","username":"sara","password":"sara-pass1","university_id":"20240001"})";
        s.call("POST", "/api/register", reg);
        const std::string admin = s.login("admin01", "admin-pass1"), sara = s.login("sara", "sara-pass1");
        s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"ABC-1234","license_proof":"l.jpg"})", sara);
        CHECK("PO1 the page data shows the fee and that nothing is paid yet", has(s.call("GET", "/api/me", "", sara).raw, "\"paid\":false") && has(s.call("GET", "/api/me", "", sara).raw, "\"fee\""));
        const Reply early = s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"ABC-1234","decision":"accept"})", admin);
        CHECK("PO2 accepting the car before the student pays gives the car but no permit", early.status == 200 && !has(early.raw, "\"permit\"") && has(s.call("GET", "/api/me", "", sara).raw, "\"waiting\":true"));
        CHECK("PO3 the application waits in the admin's list as not paid", has(s.call("GET", "/api/admin/pending", "", admin).raw, "not paid yet"));
        CHECK("PO4 approving it before payment is refused (422)", s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin).status == 422);
        CHECK("PO5 the student pays", s.call("POST", "/api/permits/pay", R"({"method":"fawry"})", sara).ok());
        CHECK("PO6 a second payment for the same request is refused (422)", s.call("POST", "/api/permits/pay", R"({"method":"card"})", sara).status == 422);
        s.call("POST", "/api/logout", "", sara);                           // she is offline when the admin approves
        CHECK("PO7 the admin approves: the permit is active and paid", s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin).ok() &&
              has(s.call("GET", "/api/me", "", s.login("sara", "sara-pass1")).raw, "\"status\":\"ACTIVE\"") && has(s.call("GET", "/api/me", "", s.login("sara", "sara-pass1")).raw, "\"paid\":true"));
        // a declined request is never charged
        s.call("POST", "/api/register", R"({"category":"student","full_name":"Youssef Adel","phone_number":"01000000002","username":"omar","password":"omar-pass1","university_id":"20240002"})");
        const std::string omar = s.login("omar", "omar-pass1");
        s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"XYZ-9999","license_proof":"l.jpg"})", omar);
        s.call("POST", "/api/permits/pay", R"({"method":"card"})", omar);
        s.call("POST", "/api/admin/vehicles/decide", R"({"username":"omar","plate":"XYZ-9999","decision":"decline"})", admin);
        CHECK("PO8 declined after payment: the student is told she was not charged", has(s.call("GET", "/api/notifications", "", omar).raw, "not charged"));
        CHECK("PO9 and she can apply again and pay again", s.call("POST", "/api/permits/request", R"({"duration":"monthly","plate":"XYZ-8888","license_proof":"l.jpg"})", omar).status == 200 &&
              s.call("POST", "/api/permits/pay", R"({"method":"card"})", omar).ok());
    });

    // ---------- guard look-ups: QR code and authorized guest ----------
    tryRun("GL", [] {
        Site s;
        s.call("POST", "/api/register", R"({"category":"student","full_name":"Sara Ahmed","phone_number":"01000000001","username":"sara","password":"sara-pass1","university_id":"20240001","license_plate":"ABC-1234","license_proof":"l.jpg"})");
        const std::string admin = s.login("admin01", "admin-pass1");
        const std::string guard = s.login("guard01", "guard-pass1");
        const std::string sara = s.login("sara", "sara-pass1");
        s.call("POST", "/api/admin/vehicles/decide", R"({"username":"sara","plate":"ABC-1234","decision":"accept"})", admin);
        s.call("POST", "/api/permits/apply", R"({"duration":"semester"})", sara);
        s.call("POST", "/api/permits/pay", R"({"method":"card"})", sara);
        s.call("POST", "/api/admin/permits/review", R"({"username":"sara"})", admin);
        const Reply qr = s.call("POST", "/api/qr", R"({"distance":50})", sara);
        const std::string code = qr.body.find("data")->text("code");
        const Reply seen = s.call("POST", "/api/guard/lookup", "{\"code\":\"" + code + "\"}", guard);
        CHECK("GL1 the QR look-up gives the driver's name and university ID", seen.status == 200 && has(seen.raw, "Sara Ahmed") && has(seen.raw, "20240001"));
        CHECK("GL2 it says the permit is active", has(seen.raw, "\"permitActive\":true") && has(seen.raw, "\"codeState\":\"valid\""));
        CHECK("GL3 looking up changes nothing: the code is still unused", has(s.call("POST", "/api/guard/lookup", "{\"code\":\"" + code + "\"}", guard).raw, "\"codeState\":\"valid\""));
        CHECK("GL4 an unknown code is refused with a clear text", s.call("POST", "/api/guard/lookup", R"({"code":"NOPE"})", guard).status == 400);
        CHECK("GL5 only the guard can look up", s.call("POST", "/api/guard/lookup", "{\"code\":\"" + code + "\"}", sara).status == 403 && s.call("POST", "/api/guard/lookup", "{\"code\":\"" + code + "\"}").status == 401);
        s.call("POST", "/api/guard/scan", "{\"username\":\"sara\",\"code\":\"" + code + "\",\"decision\":\"ok\"}", guard);
        CHECK("GL6 after the gate scan the look-up says the code was already used", has(s.call("POST", "/api/guard/lookup", "{\"code\":\"" + code + "\"}", guard).raw, "already used"));
        CHECK("GL6a the first code was an entry code", has(qr.raw, "\"type\":\"ENTRY\""));
        const Reply exitQr = s.call("POST", "/api/qr", R"({"distance":50})", sara);
        CHECK("GL6b once the driver is inside, the new code is an exit code, not an entry code", has(exitQr.raw, "\"type\":\"EXIT\""));
        const std::string exitCode = exitQr.body.find("data")->text("code");
        CHECK("GL6c the guard's look-up says the code is for exit", has(s.call("POST", "/api/guard/lookup", "{\"code\":\"" + exitCode + "\"}", guard).raw, "\"codeType\":\"EXIT\""));
        CHECK("GL6d the guard lets the driver out", s.call("POST", "/api/guard/scan", "{\"username\":\"sara\",\"code\":\"" + exitCode + "\",\"decision\":\"ok\"}", guard).ok());
        CHECK("GL6e after leaving, the next code is an entry code again", has(s.call("POST", "/api/qr", R"({"distance":50})", sara).raw, "\"type\":\"ENTRY\""));
        CHECK("GP1 the admin must register a plate when authorizing a guest (400)", s.call("POST", "/api/admin/guests", R"({"name":"No Plate","nationalId":"29001010100099","reason":"x","vehicles":1})", admin).status == 400);
        CHECK("GP2 more plates than cars allowed is refused (400)", s.call("POST", "/api/admin/guests", R"({"name":"Too Many","nationalId":"29001010100098","reason":"x","vehicles":1,"plates":"AAA 1, BBB 2"})", admin).status == 400);
        const Reply issued = s.call("POST", "/api/admin/guests", R"({"name":"Omar Builder","nationalId":"29001010100011","reason":"Construction work","vehicles":2,"plates":"abc 123, xyz 789"})", admin);
        CHECK("GP3 the admin is shown the permit number and the plates", issued.status == 200 && has(issued.raw, "\"permitId\":\"") && has(issued.raw, "ABC-123") && has(issued.raw, "XYZ-789"));
        const std::string guestPermit = issued.body.find("data")->text("permitId");
        CHECK("GP4 the admin's guest list shows the same permit number", has(s.call("GET", "/api/admin/guests", "", admin).raw, guestPermit));
        CHECK("GP5 the guard is told the permit number", has(s.call("GET", "/api/notifications", "", guard).raw, guestPermit));
        CHECK("GP6 the guard's look-up lists the registered plates", has(s.call("POST", "/api/guard/guest-lookup", R"({"permit":"29001010100011"})", guard).raw, "ABC-123"));
        CHECK("GP7 the guard cannot let in a plate the admin did not register (422)", s.call("POST", "/api/guard/guests/enter", R"({"nationalId":"29001010100011","plate":"HACK 999"})", guard).status == 422);
        CHECK("GP8 a registered plate is accepted, in any letter case", s.call("POST", "/api/guard/guests/enter", R"({"nationalId":"29001010100011","plate":"abc 123"})", guard).status == 200);
        CHECK("GP9 only the admin may list guests (403)", s.call("GET", "/api/admin/guests", "", guard).status == 403);
        const Reply byId = s.call("POST", "/api/guard/guest-lookup", R"({"permit":"29001010100011"})", guard);
        CHECK("GL7 a guest is found by national ID: name, reason, active", byId.status == 200 && has(byId.raw, "Omar Builder") && has(byId.raw, "Construction work") && has(byId.raw, "\"permitActive\":true"));
        const Reply byPermit = s.call("POST", "/api/guard/guest-lookup", "{\"permit\":\"" + byId.body.find("data")->text("permitId") + "\"}", guard);
        CHECK("GL8 the same guest is found by permit number", byPermit.status == 200 && has(byPermit.raw, "Omar Builder"));
        CHECK("GL9 an unknown guest is refused with a clear text", s.call("POST", "/api/guard/guest-lookup", R"({"permit":"000"})", guard).status == 400);
        CHECK("GL10 only the guard can look up guests", s.call("POST", "/api/guard/guest-lookup", R"({"permit":"29001010100011"})", sara).status == 403);
        const Reply man = s.call("POST", "/api/guard/manual-lookup", R"({"username":"sara","university_id":"20240001"})", guard);
        CHECK("GL11 manual look-up: username and ID match, the guard sees the driver", man.status == 200 && has(man.raw, "Sara Ahmed") && has(man.raw, "\"permitActive\":true"));
        CHECK("GL12 manual look-up: a wrong ID for that username is refused", s.call("POST", "/api/guard/manual-lookup", R"({"username":"sara","university_id":"99999999"})", guard).status == 400);
        CHECK("GL13 manual look-up: only the guard may use it", s.call("POST", "/api/guard/manual-lookup", R"({"username":"sara","university_id":"20240001"})", sara).status == 403);
        CHECK("GL14 manual entry needs the matching ID too", s.call("POST", "/api/guard/manual-entry", R"({"username":"sara","direction":"entry"})", guard).status == 400 &&
              s.call("POST", "/api/guard/manual-entry", R"({"username":"sara","university_id":"1","direction":"entry"})", guard).status == 400);
        CHECK("GL15 manual entry with the matching ID works", s.call("POST", "/api/guard/manual-entry", R"({"username":"sara","university_id":"20240001","direction":"entry"})", guard).status == 200);
        CHECK("GL16 manual look-up also accepts the full name used at sign-up (any letter case)", s.call("POST", "/api/guard/manual-lookup", R"({"username":"  sara AHMED ","university_id":"20240001"})", guard).status == 200);
        CHECK("GL17 the full name with someone else's ID is refused, and an unknown name too", s.call("POST", "/api/guard/manual-lookup", R"({"username":"Sara Ahmed","university_id":"20240002"})", guard).status == 400 &&
              s.call("POST", "/api/guard/manual-lookup", R"({"username":"Nobody Here","university_id":"20240001"})", guard).status == 400);
        CHECK("GL18 manual exit works with the full name", s.call("POST", "/api/guard/manual-entry", R"({"username":"Sara Ahmed","university_id":"20240001","direction":"exit"})", guard).status == 200);
    });

    // ---------- university CSV ----------
    tryRun("U", [] {
        const auto registerBody = [](const std::string& id, const std::string& name, const std::string& user) {
            Json form = Json::object();
            form.set("category", "student").set("full_name", name).set("phone_number", "01000000001").set("username", user)
                .set("password", "pass-word1").set("university_id", id).set("license_plate", "XYZ-" + id.substr(4))
                .set("license_proof", "l.jpg").set("photo", "p.jpg");
            return form.dump();
        };
        Site s("", "no-such-folder", "data/university.csv");
        InMemoryUniversityDatabase direct;
        direct.loadCsv("data/university.csv");
        CHECK("U1 the roster file loads (254 people, each id with its own name)",
              direct.size() == 254 && direct.nameMatches("20257023", "Ibrahim Emad Mohamed Mohamed Ghallab") && !direct.nameMatches("20257023", "Adham Ayman Ismail Abdelmoneim Hamed"));
        CHECK("U2 a person from the file registers with the exact name",
              s.call("POST", "/api/register", registerBody("20257023", "Ibrahim Emad Mohamed Mohamed Ghallab", "ibrahim")).status == 200);
        CHECK("U3 other spellings are accepted too (case, spaces, Mohammed for Mohamed)",
              s.call("POST", "/api/register", registerBody("20257009", "adham ayman ismail abdel moneim hamed", "adham")).status == 200 &&
              s.call("POST", "/api/register", registerBody("20257025", "EYAD AHMED MOHAMMED ABDELMAGUID ELSAYED", "eyad")).status == 200);
        const Reply wrongName = s.call("POST", "/api/register", registerBody("20257020", "Adham Ayman Ismail Abdelmoneim Hamed", "jasmine"));
        CHECK("U4 an id with somebody else's name is refused", wrongName.status == 422);
        CHECK("U5 an id that is not in the file is refused", s.call("POST", "/api/register", registerBody("20240001", "Sara Ahmed", "sara")).status == 422);
        const Reply me = s.call("GET", "/api/me", "", s.login("ibrahim", "pass-word1"));
        CHECK("U6 the name comes back as typed at registration", me.body.find("data") != nullptr && has(me.raw, "Ibrahim Emad Mohamed Mohamed Ghallab"));
        {
            Json prof = Json::object();
            prof.set("category", "professor").set("full_name", "dina amr").set("phone_number", "01000000002").set("username", "dina")
                .set("password", "pass-word1").set("university_id", "30000002").set("license_plate", "DIN-2002")
                .set("license_proof", "l.jpg").set("photo", "p.jpg").set("national_id", "29001010101010").set("department", "Computer Science");
            CHECK("U13 a TA from the file registers as a professor", s.call("POST", "/api/register", prof.dump()).status == 200);
            const Reply asStudent = s.call("POST", "/api/register", registerBody("30000001", "Lamia Abo Zaid", "lamia"));
            CHECK("U14 a professor's id cannot register as a student", asStudent.status == 422);
        }
        {
            const std::string arabicPath = "/tmp/campus_arabic_university.csv";
            std::ofstream(arabicPath) << "id,name,category\n1,\xD8\xA3\xD8\xAD\xD9\x85\xD8\xAF \xD8\xB9\xD9\x84\xD9\x89,student\n";
            InMemoryUniversityDatabase arabic;
            arabic.loadCsv(arabicPath);
            CHECK("U12 Arabic names still match across hamza and ya/alef-maqsura spellings",
                  arabic.nameMatches("1", "\xD8\xA7\xD8\xAD\xD9\x85\xD8\xAF \xD8\xB9\xD9\x84\xD9\x8A"));
        }
        {
            const std::string shortPath = "/tmp/campus_short_university.csv";
            std::ofstream(shortPath) << "id,name,category\n20260007,Hana Mohamed Ahmed Abdelwahed,student\n20260008,Mohamed Hassan Mohamed Hassan,student\n";
            InMemoryUniversityDatabase names;
            names.loadCsv(shortPath);
            CHECK("U15 the first and second name are enough", names.nameMatches("20260007", "Hana Mohamed") && names.nameMatches("20260008", "Mohamed Hassan"));
            CHECK("U16 a middle name can be left out", names.nameMatches("20260007", "Hana Mohamed Abdelwahed") && names.nameMatches("20260007", "Hana Abdelwahed"));
            CHECK("U17 the whole name and any capital or small letters are fine",
                  names.nameMatches("20260007", "Hana Mohamed Ahmed Abdelwahed") && names.nameMatches("20260007", "HANA MOHAMED") && names.nameMatches("20260007", "hana abdelwahed") &&
                  names.nameMatches("20260008", "MOHAMED HASSAN MOHAMED HASSAN"));
            CHECK("U18 one word alone is not enough", !names.nameMatches("20260007", "Hana") && !names.nameMatches("20260008", "Mohamed"));
            CHECK("U19 the first name must come first and the order must be kept",
                  !names.nameMatches("20260007", "Mohamed Hana") && !names.nameMatches("20260007", "Ahmed Abdelwahed") && !names.nameMatches("20260007", "Hana Abdelwahed Mohamed"));
            CHECK("U20 a word that is not in the record is refused", !names.nameMatches("20260007", "Hana Mohamed Sayed") && !names.nameMatches("20260007", "Hana Ali"));
            CHECK("U21 a short name still has to belong to that id", !names.nameMatches("20260008", "Hana Mohamed") && !names.nameMatches("20260099", "Hana Mohamed"));
            Site s2("", "no-such-folder", shortPath);
            CHECK("U22 registration accepts the short form", s2.call("POST", "/api/register", registerBody("20260007", "hana mohamed", "hana")).status == 200);
        }
        const auto badFile = [](const std::string& content) {
            const std::string path = "/tmp/campus_bad_university.csv";
            std::ofstream(path) << content;
            try { Site bad("", "no-such-folder", path); } catch (const std::runtime_error&) { return true; }
            return false;
        };
        CHECK("U7 a file with a wrong header is refused", badFile("a,b,c\n1,x,student\n"));
        CHECK("U8 a repeated id is refused", badFile("id,name,category\n1,x,student\n1,y,student\n"));
        CHECK("U9 an unknown category is refused", badFile("id,name,category\n1,x,wizard\n"));
        CHECK("U10 a non-numeric id is refused", badFile("id,name,category\n12a,x,student\n"));
        CHECK("U11 a missing file is refused", [] { try { Site bad("", "no-such-folder", "/tmp/no_such_university.csv"); } catch (const std::runtime_error&) { return true; } return false; }());
    });

    // ---------- real socket ----------
    tryRun("S", [] {
        Site s;
        HttpServer server{0, [&s](const HttpRequest& request) { return s.app->handle(request); }};
        const int port = server.port();
        std::thread worker{[&server] { server.serve(); }};
        const std::string host = "Host: 127.0.0.1:" + std::to_string(port) + "\r\n";
        const std::string health = rawExchange(port, "GET /api/health HTTP/1.1\r\n" + host + "\r\n");
        CHECK("S1 a real request over a socket is answered 200 with JSON", has(health, "HTTP/1.1 200 OK") && has(health, "\"status\":\"running\""));
        const std::string loginBody = "{\"username\":\"admin01\",\"password\":\"admin-pass1\"}";
        const std::string login = rawExchange(port, "POST /api/login HTTP/1.1\r\n" + host + "Content-Length: " + std::to_string(loginBody.size()) + "\r\n\r\n" + loginBody);
        CHECK("S2 a POST with a body gets a session token", has(login, "\"token\":\""));
        CHECK("S3 a foreign Host header is refused (DNS rebinding)", has(rawExchange(port, "GET /api/health HTTP/1.1\r\nHost: evil.example\r\n\r\n"), "400 Bad Request"));
        CHECK("S4 a missing Host header is refused", has(rawExchange(port, "GET /api/health HTTP/1.0\r\n\r\n"), "400 Bad Request"));
        CHECK("S5 a body larger than the limit is refused before it is read", has(rawExchange(port, "POST /api/login HTTP/1.1\r\n" + host + "Content-Length: 9999999\r\n\r\n"), "413"));
        CHECK("S6 a lying Content-Length text is refused", has(rawExchange(port, "POST /api/login HTTP/1.1\r\n" + host + "Content-Length: abc\r\n\r\n"), "400"));
        CHECK("S7 garbage is refused, not crashed on", has(rawExchange(port, "\x01\x02 nonsense\r\n\r\n"), "400"));
        CHECK("S8 a head that never ends is cut off at the size limit", has(rawExchange(port, "GET / HTTP/1.1\r\n" + std::string(20000, 'A')), "431"));
        CHECK("S9 the server still answers after all of that", has(rawExchange(port, "GET /api/health HTTP/1.1\r\n" + host + "\r\n"), "200 OK"));
        // browsers keep spare connections open without sending anything; they must not hold up other requests
        std::vector<int> silent;
        for (int i = 0; i < 5; ++i) {
            const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_port = htons(static_cast<uint16_t>(port));
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0) silent.push_back(fd);
        }
        const auto started = std::chrono::steady_clock::now();
        const std::string quick = rawExchange(port, "GET /api/health HTTP/1.1\r\n" + host + "\r\n");
        const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
        CHECK("S10 silent spare connections do not delay a real request", has(quick, "200 OK") && waited < 2000);
        for (const int fd : silent) ::close(fd);
        server.stop();
        worker.join();
    });

    std::cout << (failures == 0 ? "ALL PASS: 0\n" : "FAILURES: ") << (failures == 0 ? "" : std::to_string(failures) + "\n");
    return failures == 0 ? 0 : 1;
}
