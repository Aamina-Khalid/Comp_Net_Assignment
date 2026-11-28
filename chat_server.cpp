
#include "net.hpp"
#include <iostream>
#include <string>
#include <cctype>

using namespace std;

const int MAX_CLIENTS = 60;
const int MAX_LINE_LENGTH = 1024;

// Send the complete message.
bool send_all(socket_t client_socket, const string& message)
{
    int total_sent = 0;

    while (total_sent < (int)message.length())
    {
        int sent = socket_send(
            client_socket,
            message.c_str() + total_sent,
            (int)message.length() - total_sent
        );

        if (sent <= 0)
            return false;

        total_sent += sent;
    }

    return true;
}

// Broadcast to all clients except the sender.
void broadcast_message(
    socket_t clients[],
    socket_t sender,
    const string& message)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        if (clients[i] != INVALID_SOCKET_VALUE &&
            clients[i] != sender)
        {
            if (!send_all(clients[i], message))
            {
                cout << "Message sending failed for "
                     << "Client " << i + 1 << endl;
            }
        }
    }
}

// Check whether a username is valid.
bool valid_username(const string& name)
{
    if (name.empty() || name.length() > 16)
        return false;

    for (unsigned char ch : name)
    {
        if (!isalnum(ch) && ch != '_')
            return false;
    }

    return true;
}

// Check whether a username is already in use.
bool username_exists(
    string usernames[],
    socket_t clients[],
    const string& name,
    int current_client)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        if (i != current_client &&
            clients[i] != INVALID_SOCKET_VALUE &&
            usernames[i] == name)
        {
            return true;
        }
    }

    return false;
}

// Disconnect a client and notify everyone else.
void disconnect_client(
    int index,
    socket_t clients[],
    string usernames[],
    string input_buffers[])
{
    if (clients[index] == INVALID_SOCKET_VALUE)
        return;

    string name = usernames[index];

    cout << name << " disconnected." << endl;

    close_socket(clients[index]);

    clients[index] = INVALID_SOCKET_VALUE;
    usernames[index].clear();
    input_buffers[index].clear();

    broadcast_message(
        clients,
        INVALID_SOCKET_VALUE,
        name + " left\n"
    );
}

// Process one complete line from a client.
bool handle_line(
    int index,
    const string& line,
    socket_t clients[],
    string usernames[],
    string input_buffers[])
{
    // Quit command.
    if (line == "/quit")
    {
        disconnect_client(
            index, clients, usernames, input_buffers
        );

        return false;
    }

    // List connected users.
    if (line == "/who")
    {
        string response = "Users:";

        for (int i = 0; i < MAX_CLIENTS; i++)
        {
            if (clients[i] != INVALID_SOCKET_VALUE)
            {
                response += " " + usernames[i];
            }
        }

        response += "\n";

        if (!send_all(clients[index], response))
        {
            disconnect_client(
                index, clients, usernames, input_buffers
            );

            return false;
        }

        return true;
    }

    // Change username.
    if (line.compare(0, 6, "/nick ") == 0)
    {
        string new_name = line.substr(6);

        if (!valid_username(new_name))
        {
            send_all(
                clients[index],
                "Error: name must contain 1-16 letters, "
                "digits, or underscores\n"
            );

            return true;
        }

        if (username_exists(
            usernames, clients, new_name, index))
        {
            send_all(
                clients[index],
                "Error: that name is in use\n"
            );

            return true;
        }

        string old_name = usernames[index];

        usernames[index] = new_name;

        string notification =
            old_name + " is now " + new_name + "\n";

        broadcast_message(
            clients,
            INVALID_SOCKET_VALUE,
            notification
        );

        cout << notification;

        return true;
    }

    // Reject unknown commands.
    if (!line.empty() && line[0] == '/')
    {
        send_all(
            clients[index],
            "Error: unknown command\n"
        );

        return true;
    }

    // Broadcast normal chat message.
    if (!line.empty())
    {
        string message = usernames[index] + ": " + line + "\n";

        cout << message;

        broadcast_message(
            clients,
            clients[index],
            message
        );
    }

    return true;
}

int main()
{
    if (!net_init())
    {
        cout << "Networking initialization failed!" << endl;
        return 1;
    }

    socket_t server_socket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (server_socket == INVALID_SOCKET_VALUE)
    {
        cout << "Socket creation failed!" << endl;
        net_cleanup();
        return 1;
    }

    sockaddr_in server_address{};

    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(6000);
    server_address.sin_addr.s_addr = INADDR_ANY;

    if (bind(
        server_socket,
        (sockaddr*)&server_address,
        sizeof(server_address)) < 0)
    {
        cout << "Bind failed!" << endl;

        close_socket(server_socket);
        net_cleanup();

        return 1;
    }

    cout << "Server bound to port 6000." << endl;

    if (listen(server_socket, MAX_CLIENTS) < 0)
    {
        cout << "Listen failed!" << endl;

        close_socket(server_socket);
        net_cleanup();

        return 1;
    }

    cout << "Server is listening for multiple clients..."
         << endl;

    socket_t clients[MAX_CLIENTS];

    string usernames[MAX_CLIENTS];
    string input_buffers[MAX_CLIENTS];

    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        clients[i] = INVALID_SOCKET_VALUE;
    }

    int next_user_id = 1;
    bool running = true;

    while (running)
    {
        fd_set readfds;

        FD_ZERO(&readfds);
        FD_SET(server_socket, &readfds);

        socket_t max_socket = server_socket;

        for (int i = 0; i < MAX_CLIENTS; i++)
        {
            if (clients[i] != INVALID_SOCKET_VALUE)
            {
                FD_SET(clients[i], &readfds);

                if (clients[i] > max_socket)
                    max_socket = clients[i];
            }
        }

        int activity = socket_select_read(
            &readfds,
            max_socket,
            nullptr
        );

        if (activity < 0)
        {
            cout << "Select failed!" << endl;
            break;
        }

        // Accept a new client.
        if (FD_ISSET(server_socket, &readfds))
        {
            socket_t new_client = accept(
                server_socket, nullptr, nullptr
            );

            if (new_client != INVALID_SOCKET_VALUE)
            {
                int slot = -1;

                for (int i = 0; i < MAX_CLIENTS; i++)
                {
                    if (clients[i] == INVALID_SOCKET_VALUE)
                    {
                        slot = i;
                        break;
                    }
                }

                if (slot == -1)
                {
                    cout << "Maximum clients reached!" << endl;
                    close_socket(new_client);
                }
                else
                {
                    clients[slot] = new_client;

                    usernames[slot] =
                        "user" + to_string(next_user_id++);

                    input_buffers[slot].clear();

                    string welcome =
                        "Welcome to the chat server!\n"
                        "Your username is " +
                        usernames[slot] + "\n";

                    if (!send_all(new_client, welcome))
                    {
                        close_socket(new_client);

                        clients[slot] = INVALID_SOCKET_VALUE;
                        usernames[slot].clear();
                    }
                    else
                    {
                        cout << usernames[slot]
                             << " connected!" << endl;

                        broadcast_message(
                            clients,
                            new_client,
                            usernames[slot] + " joined\n"
                        );
                    }
                }
            }
        }

        // Receive data from connected clients.
        for (int i = 0; i < MAX_CLIENTS; i++)
        {
            if (clients[i] != INVALID_SOCKET_VALUE &&
                FD_ISSET(clients[i], &readfds))
            {
                char buffer[1024];

                int bytes_received = socket_recv(
                    clients[i],
                    buffer,
                    sizeof(buffer)
                );

                if (bytes_received <= 0)
                {
                    disconnect_client(
                        i, clients, usernames, input_buffers
                    );

                    continue;
                }

                input_buffers[i].append(
                    buffer,
                    bytes_received
                );

                // Process all complete lines.
                size_t newline_position;

                while ((newline_position =
                    input_buffers[i].find('\n')) != string::npos)
                {
                    string line =
                        input_buffers[i].substr(
                            0, newline_position
                        );

                    input_buffers[i].erase(
                        0, newline_position + 1
                    );

                    // Support CRLF.
                    if (!line.empty() && line.back() == '\r')
                        line.pop_back();

                    if (line.length() > MAX_LINE_LENGTH)
                    {
                        send_all(
                            clients[i],
                            "Error: message is too long\n"
                        );

                        disconnect_client(
                            i, clients, usernames, input_buffers
                        );

                        break;
                    }

                    if (!handle_line(
                        i, line, clients,
                        usernames, input_buffers))
                    {
                        break;
                    }
                }

                // Protect against an unfinished oversized line.
                if (clients[i] != INVALID_SOCKET_VALUE &&
                    input_buffers[i].length() > MAX_LINE_LENGTH)
                {
                    send_all(
                        clients[i],
                        "Error: message is too long\n"
                    );

                    disconnect_client(
                        i, clients, usernames, input_buffers
                    );
                }
            }
        }
    }

    // Close all remaining clients.
    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        if (clients[i] != INVALID_SOCKET_VALUE)
        {
            close_socket(clients[i]);
        }
    }

    close_socket(server_socket);
    net_cleanup();

    cout << "Server stopped." << endl;

    return 0;
}