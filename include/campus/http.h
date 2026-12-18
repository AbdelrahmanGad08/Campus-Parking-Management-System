#ifndef CAMPUS_HTTP_H
#define CAMPUS_HTTP_H
// A very small HTTP/1.1 server for the web backend (POSIX sockets, no third-party library).
// On purpose it does little: GET and POST, a body with Content-Length, one request per connection,
// one connection at a time, and it listens on 127.0.0.1 only. Every limit is a named constant.
#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>

namespace campus {

struct HttpRequest {
    std::string method;                            // "GET" or "POST"
    std::string path;                              // without the query string
    std::map<std::string, std::string> headers;    // names in lower case
    std::string body;
};

struct HttpResponse {
    int status{200};
    std::string contentType{"application/json"};
    std::string body;
};

class HttpError : public std::runtime_error {
public:
    HttpError(int status, const std::string& message) : std::runtime_error(message), status_{status} {}
    int status() const { return status_; }

private:
    int status_;
};

namespace httplimits {
constexpr std::size_t maxHeadBytes = 16 * 1024;
constexpr std::size_t maxBodyBytes = 64 * 1024;
constexpr std::size_t maxHeaders = 50;
constexpr std::size_t maxPath = 2048;
constexpr std::size_t maxWaitingConnections = 64;   // connections that have not sent anything yet
constexpr int requestSeconds = 10;                 // the whole request must arrive within this time
}  // namespace httplimits

// Pure functions (tested without a socket).
HttpRequest parseHead(const std::string& head);                     // request line + headers, throws HttpError
std::string statusText(int status);
std::string serialize(const HttpResponse& response);               // status line, security headers, body

class HttpServer {
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;
    HttpServer(int port, Handler handler);                          // port 0 = any free port; binds 127.0.0.1
    ~HttpServer();
    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    int port() const { return port_; }
    void serve();                                                   // runs until stop() is called
    void stop() { stopping_ = true; }

private:
    int listenFd_{-1};
    int port_{0};
    Handler handler_;
    std::atomic<bool> stopping_{false};
    void handleConnection(int fd) const;
};

}  // namespace campus

#endif  // CAMPUS_HTTP_H
