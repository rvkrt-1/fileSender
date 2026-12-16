#include <iostream>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstring>
using namespace std;

bool initializeWinSock() {
	WSADATA WsaData;
	if (WSAStartup(MAKEWORD(2, 2), &WsaData)==0) {
		cout << "WinSock initialized successfully" << endl;
		return true;
	}
	else { 
		cout << "Failed to initialize WinSock" << endl;
		return false; 
	}
}


SOCKET serverSocket = INVALID_SOCKET;
bool createServerSocket() {
	SOCKET skt;
	skt = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (skt == INVALID_SOCKET)return false;

	sockaddr_in servaddr{};
	servaddr.sin_family = AF_INET;
	servaddr.sin_port = htons(5000);
	servaddr.sin_addr.s_addr = INADDR_ANY;

	if (bind(skt, (sockaddr*)&servaddr, sizeof(servaddr)) == SOCKET_ERROR) {
		closesocket(skt);
		cout << "createServerSocket() " << WSAGetLastError() << endl;
		return false;
	}
	cout << "Server socket created successfully" << endl;
	serverSocket = skt; 
	return true;
}

bool startServerListening() {
	if (serverSocket == INVALID_SOCKET) {
		cout << "startServerListening() " << "serverSocket == INVALID_SOCKET" << endl;
		return false;
	}
	if (listen(serverSocket, SOMAXCONN) == SOCKET_ERROR) {
		cout << "startServerListening() " << WSAGetLastError() << endl;
		return false;
	}
	return true;
}


SOCKET clientSocket = INVALID_SOCKET;
bool acceptClient() {
	clientSocket = accept(serverSocket, nullptr, nullptr);

	if (clientSocket == INVALID_SOCKET) {
		cout << "acceptClient() " << WSAGetLastError() << endl;
		return false;
	}
	cout << "Client connected successfully" << endl;
	return true;
}


bool connectToServer() {
	clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

	if (clientSocket == INVALID_SOCKET) {
		cout << "connectToServer() " << WSAGetLastError() << endl;
		return false;
	}

	sockaddr_in serverAddress{};
	serverAddress.sin_family = AF_INET;
	serverAddress.sin_port = htons(5000);
	if(inet_pton(AF_INET, "127.0.0.1", &serverAddress.sin_addr) != 1) {
		cout << "connectToServer() " << "Failed to convert IP address" << endl;
		closesocket(clientSocket);
		clientSocket = INVALID_SOCKET;
		return false;
	}

	if (connect(clientSocket, (sockaddr*)&serverAddress, sizeof(serverAddress)) == SOCKET_ERROR) {
		cout << "connectToServer() " << WSAGetLastError() << endl;
		closesocket(clientSocket);
		clientSocket = INVALID_SOCKET;
		return false;
	}
	cout << "Connected to server successfully" << endl;
	return true;
}

bool sendMessage(const char* message) {
	if (clientSocket == INVALID_SOCKET) {
		cout << "sendMessage() " << "clientSocket == INVALID_SOCKET" << endl;
		return false;
	}

	int result = send(clientSocket, message, strlen(message), 0);

	if(result == SOCKET_ERROR) {
		cout << "sendMessage() " << WSAGetLastError() << endl;
		return false;
	}
	return true;
}

bool receiveMessage() {
	char buffer[1024]{};
	if (clientSocket == INVALID_SOCKET) {
		cout << "receiveMessage() " << "clientSocket == INVALID_SOCKET" << endl;
		return false;
	}
	int result = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
	if (result == SOCKET_ERROR) {
		cout << "receiveMessage() " << WSAGetLastError() << endl;
		return false;
	}

	if (result == 0) {
		cout << "Connection closed by the peer" << endl;
		return false;
	}

	buffer[result] = '\0';
	cout << "Received message: " << buffer << endl;
	return true;
}

//int WSAStartup(WORD wVersionRequested, LPWSADATA lpWSAData);	Инициализирует Winsock
// - MAKEWORD(2, 2) — запрос версии Winsock 2.2.,    WSADATA — структура, в которую записывается информация о Winsock.

//socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);	Создаёт сокет
//AF_INET — используем IPv4. SOCK_STREAM — потоковый сокет. IPPROTO_TCP — используем TCP.

//bind()	Закрепляет адрес и порт за серверным сокетом
//listen()	Начинает ожидать подключения
//accept()	Принимает подключение клиента
//connect()	Подключается к серверу
//send()	Отправляет байты
//recv()	Получает байты
//closesocket()	Закрывает сокет
//WSACleanup()	Завершает работу Winsock

//EVP_EncryptInit_ex()	Начало шифрования
//EVP_EncryptUpdate()	Шифрование данных
//EVP_EncryptFinal_ex()	Завершение шифрования
//EVP_DecryptInit_ex()	Начало расшифровки
//EVP_DecryptUpdate()	Расшифровка данных
//EVP_DecryptFinal_ex()	Проверка и завершение расшифровки
//RAND_bytes()	Генерация случайных данных
//EVP_KDF / HKDF	Получение ключей из общего секретного материала
