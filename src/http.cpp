#include "campus/http.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <iostream>
#include <vector>

namespace campus {

namespace {

std::string lowerCase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

void sendAll(int fd, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (n <= 0) return;                                   // the client went away: nothing more to do
        sent += static_cast<std::size_t>(n);
    }
}

}  // namespace

std::string statusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 413: return "Payload Too Large";
        case 422: return "Unprocessable Content";
        case 429: return "Too Many Requests";
        case 431: return "Request Header Fields Too Large";
        case 501: return "Not Implemented";
        default: return "Internal Server Error";
    }
}

HttpRequest parseHead(const std::string& head) {
    HttpRequest request;
    const auto lineEnd = head.find("\r\n");
    const std::string requestLine = head.substr(0, lineEnd);
    const auto firstSpace = requestLine.find(' ');
    const auto secondSpace = requestLine.find(' ', firstSpace == std::string::npos ? 0 : firstSpace + 1);
    if (firstSpace == std::string::npos || secondSpace == std::string::npos) throw HttpError(400, "bad request line");
    request.method = requestLine.substr(0, firstSpace);
    std::string target = requestLine.substr(firstSpace + 1, secondSpace - firstSpace - 1);
    const std::string version = requestLine.substr(secondSpace + 1);
    if (version != "HTTP/1.1" && version != "HTTP/1.0") throw HttpError(400, "unsupported HTTP version");
    if (request.method != "GET" && request.method != "POST") throw HttpError(405, "method not allowed");
    if (target.empty() || target[0] != '/' || target.size() > httplimits::maxPath) throw HttpError(400, "bad path");
    const auto query = target.find('?');
    if (query != std::string::npos) target.erase(query);                 // the API uses JSON bodies, not query strings
    for (const unsigned char c : target) {
        if (c < 0x21 || c == 0x7F || c == '\\') throw HttpError(400, "bad character in the path");
    }
    request.path = target;

    std::size_t pos = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
    while (pos < head.size()) {
        const auto end = head.find("\r\n", pos);
        const std::string line = head.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
        pos = end == std::string::npos ? head.size() : end + 2;
        if (line.empty()) break;
        const auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0) throw HttpError(400, "bad header");
        if (request.headers.size() >= httplimits::maxHeaders) throw HttpError(431, "too many headers");
        request.headers[lowerCase(line.substr(0, colon))] = trim(line.substr(colon + 1));
    }
    if (request.headers.count("transfer-encoding") != 0) throw HttpError(501, "chunked bodies are not supported");
    return request;
}

std::string serialize(const HttpResponse& response) {
    std::string out = "HTTP/1.1 " + std::to_string(response.status) + " " + statusText(response.status) + "\r\n";
    out += "Content-Type: " + response.contentType + "\r\n";
    out += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
    out += "Connection: close\r\n";
    out += "Cache-Control: no-store\r\n";
    out += "X-Content-Type-Options: nosniff\r\n";
    out += "X-Frame-Options: DENY\r\n";
    out += "Referrer-Policy: no-referrer\r\n";
    out += "Content-Security-Policy: default-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'\r\n";
    out += "\r\n";
    out += response.body;
    return out;
}

HttpServer::HttpServer(int port, Handler handler) : handler_{std::move(handler)} {
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) throw std::runtime_error("cannot create the socket");
    const int yes = 1;
    ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);                   // this computer only
    if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0 || ::listen(listenFd_, 16) != 0) {
        ::close(listenFd_);
        throw std::runtime_error("cannot listen on 127.0.0.1:" + std::to_string(port) + " (is the port in use?)");
    }
    socklen_t length = sizeof address;
    ::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&address), &length);
    port_ = ntohs(address.sin_port);
}

HttpServer::~HttpServer() {
    if (listenFd_ >= 0) ::close(listenFd_);
}

// Browsers open spare connections that stay silent until they are needed. Waiting for each one in turn
// would freeze every other request, so a new connection is only handled once it has something to read.
void HttpServer::serve() {
    using Clock = std::chrono::steady_clock;
    struct Waiting {
        int fd;
        Clock::time_point since;
    };
    std::vector<Waiting> waiting;
    const auto closeAll = [&waiting] { for (const auto& w : waiting) ::close(w.fd); waiting.clear(); };
    while (!stopping_) {
        std::vector<pollfd> watched{{listenFd_, POLLIN, 0}};
        for (const auto& w : waiting) watched.push_back({w.fd, POLLIN, 0});
        if (::poll(watched.data(), static_cast<nfds_t>(watched.size()), 200) < 0) continue;   // wake up often so stop() is noticed
        // connections that have something to read (or hung up), then the ones that waited too long
        std::vector<Waiting> still;
        for (std::size_t i = 0; i < waiting.size(); ++i) {
            const short events = watched[i + 1].revents;
            if ((events & POLLIN) != 0) {
                handleConnection(waiting[i].fd);
                ::close(waiting[i].fd);
            } else if ((events & (POLLHUP | POLLERR | POLLNVAL)) != 0 ||
                       Clock::now() - waiting[i].since > std::chrono::seconds{httplimits::requestSeconds}) {
                ::close(waiting[i].fd);
            } else {
                still.push_back(waiting[i]);
            }
        }
        waiting = std::move(still);
        if ((watched[0].revents & POLLIN) != 0) {
            const int fd = ::accept(listenFd_, nullptr, nullptr);
            if (fd >= 0) {
                if (waiting.size() >= httplimits::maxWaitingConnections) {            // never keep more than this many silent sockets
                    ::close(waiting.front().fd);
                    waiting.erase(waiting.begin());
                }
                waiting.push_back({fd, Clock::now()});
            }
        }
    }
    closeAll();
}

void HttpServer::handleConnection(int fd) const {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds{httplimits::requestSeconds};
    std::string data;
    std::size_t headEnd = std::string::npos;
    auto readMore = [&]() -> bool {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (left <= 0) return false;
        pollfd waiting{fd, POLLIN, 0};
        if (::poll(&waiting, 1, static_cast<int>(left)) <= 0) return false;
        char buffer[4096];
        const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
        if (n <= 0) return false;
        data.append(buffer, static_cast<std::size_t>(n));
        return true;
    };

    HttpResponse response;
    try {
        while ((headEnd = data.find("\r\n\r\n")) == std::string::npos) {
            if (data.size() > httplimits::maxHeadBytes) throw HttpError(431, "request head too large");
            if (!readMore()) throw HttpError(408, "request not received in time");
        }
        HttpRequest request = parseHead(data.substr(0, headEnd + 2));
        // Only our own address is accepted as Host: a web page on another site that points its name at
        // 127.0.0.1 ("DNS rebinding") then gets refused instead of reaching the API.
        const auto host = request.headers.find("host");
        const std::string self = ":" + std::to_string(port_);
        if (host == request.headers.end() || (host->second != "127.0.0.1" + self && host->second != "localhost" + self))
            throw HttpError(400, "unexpected Host header");
        std::size_t length = 0;
        const auto declared = request.headers.find("content-length");
        if (declared != request.headers.end()) {
            const std::string& text = declared->second;
            if (text.empty() || text.size() > 9 || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
                throw HttpError(400, "bad Content-Length");
            length = static_cast<std::size_t>(std::stoul(text));
            if (length > httplimits::maxBodyBytes) throw HttpError(413, "body too large");
        }
        const std::size_t bodyStart = headEnd + 4;
        while (data.size() < bodyStart + length) {
            if (!readMore()) throw HttpError(408, "body not received in time");
        }
        request.body = data.substr(bodyStart, length);
        response = handler_(request);
    } catch (const HttpError& error) {
        response.status = error.status();
        response.contentType = "application/json";
        response.body = "{\"ok\":false,\"error\":\"" + statusText(error.status()) + "\"}";
    } catch (const std::exception& error) {
        std::cerr << "[unexpected] " << error.what() << '\n';
        response.status = 500;
        response.contentType = "application/json";
        response.body = "{\"ok\":false,\"error\":\"Internal Server Error\"}";
    }
    sendAll(fd, serialize(response));
}

}  // namespace campus
