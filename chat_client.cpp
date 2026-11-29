// chat_client.cpp - chat client with two threads (R10).
// Main thread: keyboard -> server.   Receiver thread: server -> screen.
// Usage: chat_client [HOST] [PORT]   (defaults 127.0.0.1 6000)
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include "net.hpp"

static void receiver(socket_t s) {
    char buf[1024];
    for (;;) {
        long long n = net::recv_some(s, buf, sizeof buf);
        if (n <= 0) break;
        std::cout.write(buf, static_cast<std::streamsize>(n));
        std::cout.flush();
    }
    std::cout << "[Disconnected from server]" << std::endl;
    std::_Exit(0);  // the main thread may be blocked on the keyboard: end the program
}

int main(int argc, char** argv) {
    const char* host = (argc > 1) ? argv[1] : "127.0.0.1";
    const char* port = (argc > 2) ? argv[2] : "6000";
    try {
        net::Runtime runtime;
        net::Socket s = net::tcp_connect(host, port);
        std::thread rx(receiver, s.get());

        std::string line;
        while (std::getline(std::cin, line)) {
            if (line.size() > 1024) line.resize(1024);
            line += "\n";
            if (!net::send_all(s.get(), line.data(), line.size())) break;
            if (line == "/quit\n") break;
        }
        net::shutdown_send(s.get());   // tell the server we are done
        rx.join();                     // receiver exits the program when the server closes
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
