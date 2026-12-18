// The web version: starts the backend (HTTP + JSON API) and serves the web page from the folder "web".
// Settings come from environment variables so that no password sits in the source code:
//   CAMPUS_UNIVERSITY (default data/university.csv; "demo" = three built-in people)
//   CAMPUS_PORT (default 8080)   CAMPUS_DB (default campus_server.db)   CAMPUS_WEB (default web)
//   CAMPUS_ADMIN_PASSWORD, CAMPUS_GUARD_PASSWORD (default: the demo passwords, with a warning)
// The server listens on 127.0.0.1 only: it is not reachable from other computers.
#include <csignal>
#include <cstdlib>
#include <iostream>

#include "campus/app.h"

using namespace campus;   // allowed here: not a header (SF.7)

namespace {

HttpServer* runningServer = nullptr;
void onSignal(int) {
    if (runningServer != nullptr) runningServer->stop();
}

std::string setting(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return (value != nullptr && *value != '\0') ? value : fallback;
}

}  // namespace

int main() {
    try {
        AppOptions options;
        options.databasePath = setting("CAMPUS_DB", "campus_server.db");
        options.webRoot = setting("CAMPUS_WEB", "web");
        const std::string university = setting("CAMPUS_UNIVERSITY", "data/university.csv");
        options.universityCsv = university == "demo" ? "" : university;
        const bool demoPasswords = std::getenv("CAMPUS_ADMIN_PASSWORD") == nullptr || std::getenv("CAMPUS_GUARD_PASSWORD") == nullptr;
        options.adminPassword = setting("CAMPUS_ADMIN_PASSWORD", options.adminPassword);
        options.guardPassword = setting("CAMPUS_GUARD_PASSWORD", options.guardPassword);
        const int port = std::stoi(setting("CAMPUS_PORT", "8080"));

        CampusApp app{options};
        HttpServer server{port, [&app](const HttpRequest& request) { return app.handle(request); }};
        runningServer = &server;
        std::signal(SIGINT, onSignal);
        std::signal(SIGTERM, onSignal);

        std::cout << "Campus Parking is running: open http://127.0.0.1:" << server.port() << "/ in your browser (Ctrl+C to stop).\n" << std::flush;
        if (demoPasswords) {
            std::cout << "WARNING: staff use the demo passwords (admin01 / admin-pass1, guard01 / guard-pass1).\n"
                         "         Set CAMPUS_ADMIN_PASSWORD and CAMPUS_GUARD_PASSWORD before using real data.\n" << std::flush;
        }
        server.serve();
        runningServer = nullptr;
        std::cout << "Stopped.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Could not start: " << error.what() << '\n';
        return 1;
    }
}
