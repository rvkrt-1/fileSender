#include <iostream>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstring>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <fstream>
using namespace std;

SOCKET dataExchange = INVALID_SOCKET;

unsigned char key[32] = {
	0x10, 0x21, 0x32, 0x43,
	0x54, 0x65, 0x76, 0x87,
	0x98, 0xA9, 0xBA, 0xCB,
	0xDC, 0xED, 0xFE, 0x0F,
	0x11, 0x22, 0x33, 0x44,
	0x55, 0x66, 0x77, 0x88,
	0x99, 0xAA, 0xBB, 0xCC,
	0xDD, 0xEE, 0xF0, 0x01
};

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


bool sendAll(const char* data, int length) {
	int totalsent = 0;
	while (totalsent < length) {
		int result = send(clientSocket, data+totalsent, length-totalsent, 0);
		
		if (result == 0) {
			cout << "send() returned 0" << endl;
			return false;
		}
		if (result == SOCKET_ERROR) {
			cout << "sendAll() " << WSAGetLastError() << endl;
			return false;
		}

		totalsent += result;
	}
	cout << "Sent " << totalsent << " bytes successfully" << endl;
	return true;
}

bool receiveAll(char* buffer, int length) {
	int totalReceived = 0;
	while (totalReceived < length) {
		int result = recv(clientSocket, buffer + totalReceived, length - totalReceived, 0);

		if (result == 0) {
			cout << "receiveAll returned 0" << endl;
			return false;
		}
		if (result == SOCKET_ERROR) {
			cout << "Connection closed by the peer" << endl;			return false;
		}
		totalReceived += result;
	}
	cout << "Received " << totalReceived << " bytes successfully" << endl;
	return true;
}

bool sendAllEncrypted(const string& filename) {
	ifstream file(filename, ios::binary);
	if (!file) {
		cout << "Cannot open file" << endl;
		return false;
	}

	EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
	if (!ctx) return false;

	// Отправляем имя файла
	int filenameLength = static_cast<int>(filename.size());
	if (!sendAll(reinterpret_cast<const char*>(&filenameLength), sizeof(filenameLength))) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	if (!sendAll(filename.c_str(), filenameLength)) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	//отправка размера файла
	uint64_t fileSize = 0;
	file.seekg(0, ios::end);

	if (file.fail()) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	fileSize = file.tellg();
	if (fileSize == static_cast<uint64_t>(-1)) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	file.seekg(0, ios::beg);
	if (file.fail()) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	if (!sendAll(reinterpret_cast<const char*>(&fileSize), sizeof(fileSize))) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	// Генерация nonce
	unsigned char nonce[12];

	if (RAND_bytes(nonce, sizeof(nonce)) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(),
		nullptr, key, nonce) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	if (!sendAll(reinterpret_cast<const char*>(nonce), sizeof(nonce))) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	unsigned char plaintext[65536];
	unsigned char ciphertext[65552];
	int ciphertextLen = 0;
	int totalSent = 0;

	//начинаем шифровать и отправлять данные из файла
	while (file.read(reinterpret_cast<char*>(plaintext), sizeof(plaintext))
		|| file.gcount() > 0) {

		int bytesRead = static_cast<int>(file.gcount());

		if (EVP_EncryptUpdate(ctx, ciphertext, &ciphertextLen,
			plaintext, bytesRead) != 1) {
			EVP_CIPHER_CTX_free(ctx);
			return false;
		}

		if (!sendAll(reinterpret_cast<const char*>(ciphertext),
			ciphertextLen)) {
			EVP_CIPHER_CTX_free(ctx);
			return false;
		}

		totalSent += ciphertextLen;
	}

	int finalLen = 0;

	if (EVP_EncryptFinal_ex(ctx, ciphertext, &finalLen) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	if (finalLen > 0 &&
		!sendAll(reinterpret_cast<const char*>(ciphertext), finalLen)) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	// В конце отправляем тег
	unsigned char tag[16]{};
	if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG,
		sizeof(tag), tag) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	if (!sendAll(reinterpret_cast<const char*>(tag), sizeof(tag))) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	EVP_CIPHER_CTX_free(ctx);

	cout << "Encrypted and sent " << totalSent << " bytes" << endl;
	return true;
}

bool receiveAllEncrypted() {
	//создание файла

	EVP_CIPHER_CTX* decrypt = EVP_CIPHER_CTX_new();
	if (!decrypt) return false;
	unsigned char nonce[12];

	//получение имени файла
	int filenameLength = 0;
	if (!receiveAll(reinterpret_cast<char*>(&filenameLength), sizeof(filenameLength))) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}
	char* filenameBuffer = new char[filenameLength + 1] {};
	if (!receiveAll(filenameBuffer, filenameLength)) {
		EVP_CIPHER_CTX_free(decrypt);
		delete[] filenameBuffer;
		return false;
	}
	string filename(filenameBuffer, filenameLength);
	ofstream file("out/" + filename, ios::binary);
	delete[] filenameBuffer;

	//получение размера файла
	uint64_t fileSize = 0;
	if (!receiveAll(reinterpret_cast<char*>(&fileSize), sizeof(fileSize))) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}

	if(!receiveAll(reinterpret_cast<char*>(nonce), sizeof(nonce))) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}

	if(EVP_DecryptInit_ex(decrypt, EVP_aes_256_gcm(), nullptr, key, nonce) != 1) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}
	unsigned char plaintext[65536];
	unsigned char ciphertext[65552];
	int plainTextLen = 0;
	int totalReceived = 0;

	unsigned char tag[16];

	//начинаем получать и расшифровывать данные из файла
	while (fileSize>0) {
		int bytesToReceive = min(static_cast<uint64_t>(sizeof(ciphertext)), fileSize);
		if (!receiveAll(reinterpret_cast<char*>(ciphertext), bytesToReceive)) {
			EVP_CIPHER_CTX_free(decrypt);
			return false;
		};
		if(EVP_DecryptUpdate(decrypt, plaintext, &plainTextLen, ciphertext, bytesToReceive) != 1) {
			EVP_CIPHER_CTX_free(decrypt);
			return false;
		}
		//запись расшифрованных данных в файл
		if(!file.write(reinterpret_cast<char*>(plaintext), plainTextLen)) {
			EVP_CIPHER_CTX_free(decrypt);
			return false;
		}
		totalReceived += plainTextLen;
		fileSize -= bytesToReceive;
	}
	// Получаем тег
	if (!receiveAll(reinterpret_cast<char*>(tag), sizeof(tag))) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}
	// Устанавливаем полученный тег
	if (EVP_CIPHER_CTX_ctrl(decrypt, EVP_CTRL_GCM_SET_TAG,
		sizeof(tag), tag) != 1) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}

	// Проверяем тег и завершаем расшифровку
	int finalLen = 0;

	if (EVP_DecryptFinal_ex(decrypt, plaintext, &finalLen) != 1) {
		cout << "Authentication failed! File may be corrupted." << endl;
		EVP_CIPHER_CTX_free(decrypt);
		file.close();
		return false;
	}

	// Если Final выдал дополнительные байты — записываем их
	if (finalLen > 0) {
		file.write(reinterpret_cast<char*>(plaintext), finalLen);
	}

	EVP_CIPHER_CTX_free(decrypt);

	cout << "Authentication successful! File received." << endl;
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
