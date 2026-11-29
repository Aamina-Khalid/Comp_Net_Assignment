// chat_server.cpp - multi-user chat server: ONE thread, select(), up to 60 clients.
// Usage: chat_server [PORT]      (default 6000)
#include <algorithm>
#include <cctype>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include "net.hpp"

constexpr size_t MAX_CLIENTS = 60;   // R1
constexpr size_t MAX_LINE    = 1024; // maximum line length
constexpr size_t MAX_NAME    = 16;   // R5

struct Client {
    net::Socket sock;
    std::string name;
    std::string inbuf;   // bytes received but not yet a full line (R9)
    std::string addr;
    bool closing = false;
};

using ClientMap = std::map<socket_t, Client>;  // ordered by socket number

static std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static bool valid_name(const std::string& n) {
    if (n.empty() || n.size() > MAX_NAME) return false;
    return std::all_of(n.begin(), n.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_';
    });
}

static bool name_in_use(const ClientMap& clients, const std::string& n, const Client* self) {
    for (const auto& kv : clients)
        if (&kv.second != self && lower(kv.second.name) == lower(n)) return true;
    return false;
}

// Send one line to one client. On failure, mark the client for removal.
static void send_line(Client& c, const std::string& text) {
    if (c.closing) return;
    std::string line = text + "\n";
    if (!net::send_all(c.sock.get(), line.data(), line.size())) c.closing = true;
}

// Send one line to every client except "except" (may be nullptr).
static void broadcast(ClientMap& clients, const std::string& text, const Client* except) {
    for (auto& kv : clients)
        if (&kv.second != except) send_line(kv.second, text);
}

static void handle_line(ClientMap& clients, Client& c, const std::string& line) {
    if (line.empty()) return;

    if (line[0] != '/') {                               // R4: chat text
        broadcast(clients, c.name + ": " + line, &c);
        return;
    }
    // Split the command and its argument.
    size_t sp = line.find(' ');
    std::string cmd = lower(line.substr(0, sp));
    std::string arg = (sp == std::string::npos) ? "" : line.substr(sp + 1);
    while (!arg.empty() && arg.front() == ' ') arg.erase(arg.begin());
    while (!arg.empty() && arg.back() == ' ') arg.pop_back();

    if (cmd == "/nick") {                               // R5
        if (!valid_name(arg)) {
            send_line(c, "Error: name must be 1-16 letters, digits or _");
        } else if (name_in_use(clients, arg, &c)) {
            send_line(c, "Error: that name is in use");
        } else if (arg != c.name) {
            std::string old = c.name;
            c.name = arg;
            broadcast(clients, old + " is now " + c.name, nullptr);   // R8
        }
    } else if (cmd == "/who") {                         // R6
        std::string list = "Users:";
        for (const auto& kv : clients) list += " " + kv.second.name;
        send_line(c, list);
    } else if (cmd == "/quit") {                        // R7
        send_line(c, "Goodbye");
        c.closing = true;
    } else {
        send_line(c, "Error: unknown command " + cmd);
    }
}

// Remove all clients that are marked "closing" and tell the others (R8).
static void reap(ClientMap& clients) {
    bool again = true;
    while (again) {
        again = false;
        for (auto it = clients.begin(); it != clients.end(); ++it) {
            if (!it->second.closing) continue;
            std::string name = it->second.name;
            std::string addr = it->second.addr;
            clients.erase(it);                          // Socket destructor closes it
            std::cout << "[-] " << name << " (" << addr << ") left, "
                      << clients.size() << " online" << std::endl;
            broadcast(clients, name + " left", nullptr);
            again = true;                               // broadcast may mark others
            break;
        }
    }
}

int main(int argc, char** argv) {
    const char* port = (argc > 1) ? argv[1] : "6000";
    try {
        net::Runtime runtime;
        net::Socket listener = net::tcp_listen(port, 64);
        std::cout << "Chat server on port " << port << " (max " << MAX_CLIENTS
                  << " clients)" << std::endl;

        ClientMap clients;
        int next_id = 1;

        for (;;) {
            // 1. Build the fd_set: listener + every client.
            fd_set rd;
            FD_ZERO(&rd);
            FD_SET(listener.get(), &rd);
            socket_t maxfd = listener.get();
            for (auto& kv : clients) {
                FD_SET(kv.first, &rd);
                if (kv.first > maxfd) maxfd = kv.first;
            }

            // 2. Wait for activity.
            if (select(static_cast<int>(maxfd) + 1, &rd, nullptr, nullptr, nullptr) < 0) {
                if (net::was_interrupted()) continue;
                net::fail("select");
            }

            // 3. New connection?
            if (FD_ISSET(listener.get(), &rd)) {
                sockaddr_storage peer{};
                sock_len peer_len = sizeof peer;
                net::Socket ns(accept(listener.get(), reinterpret_cast<sockaddr*>(&peer), &peer_len));
                if (ns.valid()) {
                    std::string addr = net::peer_name(reinterpret_cast<sockaddr*>(&peer), peer_len);
                    if (clients.size() >= MAX_CLIENTS) {
                        const std::string msg = "Error: server full\n";
                        net::send_all(ns.get(), msg.data(), msg.size());
                    } else {
                        Client c;
                        do { c.name = "user" + std::to_string(next_id++); }   // R3
                        while (name_in_use(clients, c.name, nullptr));
                        c.addr = addr;
                        socket_t key = ns.get();
                        c.sock = std::move(ns);
                        Client& ref = clients.emplace(key, std::move(c)).first->second;
                        std::cout << "[+] " << ref.name << " (" << addr << ") joined, "
                                  << clients.size() << " online" << std::endl;
                        send_line(ref, "Welcome, " + ref.name +
                                       ". Commands: /nick NAME, /who, /quit");
                        broadcast(clients, ref.name + " joined", &ref);       // R8
                    }
                }
            }

            // 4. Data from existing clients.
            for (auto& kv : clients) {
                Client& c = kv.second;
                if (c.closing || !FD_ISSET(kv.first, &rd)) continue;

                char buf[2048];
                long long n = net::recv_some(c.sock.get(), buf, sizeof buf);
                if (n <= 0) { c.closing = true; continue; }
                c.inbuf.append(buf, static_cast<size_t>(n));

                // Handle every complete line; keep the rest for next time (R9).
                size_t pos;
                while (!c.closing && (pos = c.inbuf.find('\n')) != std::string::npos) {
                    std::string line = c.inbuf.substr(0, pos);
                    c.inbuf.erase(0, pos + 1);
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    if (line.size() > MAX_LINE) { send_line(c, "Error: line too long"); continue; }
                    handle_line(clients, c, line);
                }
                if (c.inbuf.size() > MAX_LINE) {        // no newline for too long
                    send_line(c, "Error: line too long");
                    c.closing = true;
                }
            }

            // 5. Remove closed clients.
            reap(clients);
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
