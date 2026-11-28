// select_server.cpp - echo server, one thread, many clients, select()
#include <iostream>
#include <vector>
#include "net.hpp"

int main(int argc, char** argv) {
  const char* port = (argc > 1) ? argv[1] : "5000";
  try {
    net::Runtime runtime;
    net::Socket listener = net::tcp_listen(port);
    std::vector<net::Socket> clients;
    std::cout << "Select server on port " << port << std::endl;

    for (;;) {
      // 1. Build the set of sockets to watch: the listener + every client.
      fd_set readset;
      FD_ZERO(&readset);
      FD_SET(listener.get(), &readset);
      socket_t maxfd = listener.get();
      for (auto& c : clients) {
        FD_SET(c.get(), &readset);
        if (c.get() > maxfd) maxfd = c.get();
      }

      // 2. Sleep until something happens.
      int ready = select(static_cast<int>(maxfd) + 1, &readset, nullptr, nullptr, nullptr);
      if (ready < 0) { std::cerr << "select failed\n"; continue; }

      // 3. New client waiting on the listener?
      if (FD_ISSET(listener.get(), &readset)) {
        sockaddr_storage peer{};
        sock_len peer_len = sizeof peer;
        net::Socket c(accept(listener.get(),
                             reinterpret_cast<sockaddr*>(&peer), &peer_len));
        if (c.valid()) {
          if (clients.size() >= 60) {
            std::cout << "Too many clients, rejected\n";
          } else {
            std::cout << "Client "
                      << net::peer_name(reinterpret_cast<sockaddr*>(&peer), peer_len)
                      << " connected. Active clients: " << clients.size() + 1 << std::endl;
            clients.push_back(std::move(c));
          }
        }
      }

      // 4. Serve every client that has data.
      for (size_t i = 0; i < clients.size();) {
        if (FD_ISSET(clients[i].get(), &readset)) {
          char buf[1024];
          long long n = net::recv_some(clients[i].get(), buf, sizeof buf);
          if (n <= 0 || !net::send_all(clients[i].get(), buf, static_cast<size_t>(n))) {
            clients.erase(clients.begin() + static_cast<long>(i));
            std::cout << "Client disconnected. Active clients: " << clients.size() << std::endl;
            continue;
          }
        }
        ++i;
      }
    }
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
  }
}