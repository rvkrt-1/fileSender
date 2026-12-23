#include <iostream>
#include <openssl/opensslv.h>
#include <openssl/evp.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <openssl/rand.h>
#include <fstream>
#include <thread>
#include <atomic>
using namespace std;


bool initializeWinSock();
bool createServerSocket();
bool acceptClient();
bool startServerListening();
bool connectToServer();
bool sendMessage(const char* message);
bool receiveMessage();
bool sendAll(const char* data, int length);
bool receiveAll(char* buffer, int length);
bool sendAllEncrypted(const string& filename);
bool receiveAllEncrypted();
bool discoverServer(const char* broadcastPort, sockaddr_in& outServerAddr);
void udpDiscoveryListener();

extern SOCKET clientSocket;
extern SOCKET serverSocket;
extern SOCKET dataExchange;

atomic<bool> running = true;

void receiveLoop() {
    while (running) {
        if (!receiveAllEncrypted()) {
            cout << "Receiving failed or connection closed" << endl;
            running = false;
            break;
        }
    }
}

int main()
{
    cout << "OpenSSL version: " << OPENSSL_VERSION_TEXT << endl;

    if (!initializeWinSock()) return 1;

    cout << "1-Server\n2-Client\nChoose mode: ";

    int mode;
    cin >> mode;

    thread discoveryThread;

    switch (mode) {
    case 1:
        if (!createServerSocket()) return 1;
        if (!startServerListening()) return 1;

        // Запускаем UDP-обнаружение в отдельном потоке
        discoveryThread = thread(udpDiscoveryListener);

        cout << "Waiting for client...\n";

        if (!acceptClient()) return 1;

        dataExchange = clientSocket;
        break;

    case 2:
        if (!connectToServer()) return 1;

        dataExchange = clientSocket;
        break;

    default:
        cout << "Unknown mode" << endl;
        WSACleanup();
        return 1;
    }

    thread receiver(receiveLoop);    // Запускаем отдельный поток приёма

    cout << " TYPE 'send FILENAME.EXTENSHION' to send file\n";
    cout << "exit - close program\n";

    while (running) {
        string input;
        cin >> input;

        if (input == "send") {
            string filename;
            cin >> filename;
            if (!sendAllEncrypted(filename)) {
                cout << "Sending failed" << endl;
            }
        }
        else if (input == "exit") {
            break;
        }
        else {
            cout << "Unknown command" << endl;
        }
    }
    running = false;
    // Прерываем блокирующий recv()
    shutdown(dataExchange, SD_BOTH);
    receiver.join();
    if (discoveryThread.joinable()) {
        discoveryThread.join();
    }
    closesocket(clientSocket);
    closesocket(serverSocket);
    WSACleanup();

    return 0;
}