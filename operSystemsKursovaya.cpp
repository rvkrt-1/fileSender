#include <iostream>
#include <openssl/opensslv.h>
#include <openssl/evp.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <openssl/rand.h>
#include <fstream>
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

extern SOCKET clientSocket;
extern SOCKET serverSocket;
int main()
{
	cout << "OpenSSL version: " << OPENSSL_VERSION_TEXT << endl;
	if (!initializeWinSock()) return 1;
	cout << "1-Server\n2-Client\nChoose mode: ";

	int mode;
	cin >> mode;

	switch (mode) {
	case 1: {
		if (!createServerSocket()) return 1;
		if (!startServerListening()) return 1;
		cout << "Waiting for client...\n";
		if (!acceptClient()) return 1;
		if (!receiveAllEncrypted()) return 1;
		break;
	}
	case 2:
	{
		if (!connectToServer()) return 1;
		if(!sendAllEncrypted("test.txt")) return 1;
		break;
	}
	}
	closesocket(clientSocket);
	closesocket(serverSocket);
	WSACleanup();
    return 0;
}