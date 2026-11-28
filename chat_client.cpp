
#include "net.hpp"

#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include <cstddef>

std::atomic<bool> connected(false);

// Send the complete message to the server
bool send_all(socket_t sock, const std::string& message)
{
    std::size_t total_sent = 0;

    while (total_sent < message.length())
    {
        int sent = socket_send(
            sock,
            message.c_str() + total_sent,
            static_cast<int>(message.length() - total_sent)
        );

        if (sent <= 0)
        {
            return false;
        }

        total_sent += static_cast<std::size_t>(sent);
    }

    return true;
}

// Receive messages from the server
void receive_messages(socket_t client_socket)
{
    char buffer[1024];

    while (connected.load())
    {
        int received = socket_recv(
            client_socket,
            buffer,
            static_cast<int>(sizeof(buffer) - 1)
        );

        if (received <= 0)
        {
            connected.store(false);
            break;
        }

        buffer[received] = '\0';

        std::cout << "\n" << buffer << std::flush;
    }
}

int main()
{
    connected.store(false);

    // Initialize networking
    if (!net_init())
    {
        std::cout << "Networking initialization failed!\n";
        return 1;
    }

    // Create client socket
    socket_t client_socket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (client_socket == INVALID_SOCKET_VALUE)
    {
        std::cout << "Socket creation failed!\n";
        net_cleanup();
        return 1;
    }

    // Server address
    sockaddr_in server_address{};

    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(6000);
    server_address.sin_addr.s_addr = inet_addr("127.0.0.1");

    // Connect to server
    if (connect(
        client_socket,
        reinterpret_cast<sockaddr*>(&server_address),
        sizeof(server_address)
    ) < 0)
    {
        std::cout << "Connection failed!\n";

        close_socket(client_socket);
        net_cleanup();

        return 1;
    }

    std::cout << "Connected to server!\n";

    connected.store(true);

    // Start receiving thread
    std::thread receiver(
        receive_messages,
        client_socket
    );

    std::string message;

    // Main thread sends messages
    while (connected.load())
    {
        std::cout << "Enter message (/quit to exit): "
                  << std::flush;

        if (!std::getline(std::cin, message))
        {
            break;
        }

        if (message == "/quit")
        {
            break;
        }

        message += "\n";

        if (!send_all(client_socket, message))
        {
            std::cout << "Message sending failed!\n";
            break;
        }
    }

    // Stop communication
    connected.store(false);

    shutdown_socket(client_socket);

    // Wait for receiving thread
    if (receiver.joinable())
    {
        receiver.join();
    }

    // Close socket and clean up
    close_socket(client_socket);

    net_cleanup();

    std::cout << "\nDisconnected from server.\n";

    return 0;
}
