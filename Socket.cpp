#include <iostream>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstring>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <fstream>
#include <iphlpapi.h>
#include <atomic>
#pragma comment(lib, "iphlpapi.lib")
using namespace std;

// Прототипы функций UDP-обнаружения (определены ниже)
in_addr getBroadcastAddress(DWORD ip, DWORD mask);
bool discoverServer(const char* broadcastPort, sockaddr_in& outServerAddr);
void udpDiscoveryListener();

// Флаг работы программы (определён в operSystemsKursovaya.cpp)
extern atomic<bool> running;

SOCKET dataExchange = INVALID_SOCKET;

// ================= КЛЮЧ ШИФРОВАНИЯ =================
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

// ================= ИНИЦИАЛИЗАЦИЯ WINSOCK =================
// ДЕЛАЕМ ЭТО: запускаем библиотеку Winsock версии 2.2.
// ВЫПОЛНЯЕТСЯ: WSAStartup() загружает ws2_32.dll и подготавливает сокеты к работе.
// Без этого вызова ни один сокет создать нельзя.
bool initializeWinSock() {
	WSADATA WsaData;
	if (WSAStartup(MAKEWORD(2, 2), &WsaData) == 0) {
		cout << "WinSock initialized successfully" << endl;
		return true;
	}
	else {
		cout << "Failed to initialize WinSock" << endl;
		return false;
	}
}


SOCKET serverSocket = INVALID_SOCKET;

// ================= СОЗДАНИЕ СЕРВЕРНОГО СОКЕТА =================
// ДЕЛАЕМ ЭТО: создаём TCP-сокет и привязываем его к порту 5000.
// ВЫПОЛНЯЕТСЯ:
//   1) socket(AF_INET, SOCK_STREAM, IPPROTO_TCP) — создаём потоковый TCP-сокет IPv4.
//   2) bind() — закрепляем за сокетом адрес INADDR_ANY (все интерфейсы) и порт 5000.
// После bind() сервер готов слушать этот порт.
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

// ================= ЗАПУСК ПРОСЛУШИВАНИЯ =================
// ДЕЛАЕМ ЭТО: переводим сокет в режим ожидания входящих подключений.
// ВЫПОЛНЯЕТСЯ: listen() с очередью SOMAXCONN (максимально возможная очередь).
// После этого клиенты могут подключаться через connect().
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

// ================= ПРИНЯТИЕ КЛИЕНТА =================
// ДЕЛАЕМ ЭТО: ждём, пока клиент подключится, и принимаем соединение.
// ВЫПОЛНЯЕТСЯ: accept() блокируется, пока не придёт запрос на подключение.
// Возвращает новый сокет clientSocket, через который идёт обмен данными с клиентом.
bool acceptClient() {
	clientSocket = accept(serverSocket, nullptr, nullptr);

	if (clientSocket == INVALID_SOCKET) {
		cout << "acceptClient() " << WSAGetLastError() << endl;
		return false;
	}
	cout << "Client connected successfully" << endl;
	return true;
}


// ================= ПОДКЛЮЧЕНИЕ К СЕРВЕРУ (КЛИЕНТ) =================
// ДЕЛАЕМ ЭТО: клиент ищет сервер в локальной сети и подключается к нему.
// ВЫПОЛНЯЕТСЯ:
//   1) socket() — создаём TCP-сокет.
//   2) discoverServer("5001", ...) — UDP-широковещанием ищем сервер в сети,
//      получаем его IP-адрес.
//   3) connect() — устанавливаем TCP-соединение с найденным сервером на порт 5000.
bool connectToServer() {
	clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

	if (clientSocket == INVALID_SOCKET) {
		cout << "connectToServer() " << WSAGetLastError() << endl;
		return false;
	}

	sockaddr_in serverAddress{};
	// Ищем сервер через UDP-широковещание (порт 5001)
	if (!discoverServer("5001", serverAddress)) {
		cout << "connectToServer() server not found" << endl;
		closesocket(clientSocket);
		clientSocket = INVALID_SOCKET;
		return false;
	}

	serverAddress.sin_family = AF_INET;
	serverAddress.sin_port = htons(5000); // TCP-порт для передачи файлов

	if (connect(clientSocket, (sockaddr*)&serverAddress, sizeof(serverAddress)) == SOCKET_ERROR) {
		cout << "connectToServer() " << WSAGetLastError() << endl;
		closesocket(clientSocket);
		clientSocket = INVALID_SOCKET;
		return false;
	}
	cout << "Connected to server successfully" << endl;
	return true;
}


// ================= ОТПРАВКА ВСЕХ БАЙТОВ =================
// ДЕЛАЕМ ЭТО: гарантированно отправляем length байт через TCP.
// ВЫПОЛНЯЕТСЯ: send() может отправить меньше, чем просили, поэтому крутим цикл,
// пока не отправим всё. Так надёжнее, чем один вызов send().
bool sendAll(const char* data, int length) {
	int totalsent = 0;
	while (totalsent < length) {
		int result = send(clientSocket, data + totalsent, length - totalsent, 0);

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

// ================= ПРИЁМ ВСЕХ БАЙТОВ =================
// ДЕЛАЕМ ЭТО: гарантированно принимаем length байт через TCP.
// ВЫПОЛНЯЕТСЯ: recv() может вернуть меньше, чем нужно, поэтому крутим цикл,
// пока не наберём ровно length байт. Если recv() вернул 0 — соединение закрыто.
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

// ================= ОТПРАВКА ЗАШИФРОВАННОГО ФАЙЛА =================
// ДЕЛАЕМ ЭТО: читаем файл из папки input/, шифруем его AES-256-GCM и отправляем по сети.
// ВЫПОЛНЯЕТСЯ по шагам:
//   1) Открываем файл input/<filename> в бинарном режиме.
//   2) Отправляем длину имени файла (int) и само имя.
//   3) Отправляем размер файла (uint64) — нужен получателю, чтобы знать, сколько читать.
//   4) Генерируем случайный nonce (12 байт) через RAND_bytes() и отправляем его.
//   5) EVP_EncryptInit_ex() — инициализируем шифр AES-256-GCM с ключом и nonce.
//   6) В цикле читаем файл кусками по 65536 байт, шифруем EVP_EncryptUpdate()
//      и отправляем шифротекст.
//   7) EVP_EncryptFinal_ex() — завершаем шифрование.
//   8) EVP_CTRL_GCM_GET_TAG — получаем тег аутентификации (16 байт) и отправляем его.
// Получатель по тегу проверит, что файл не подменён и не повреждён.
bool sendAllEncrypted(const string& filename) {
	string fullPath = "input/" + filename;
	ifstream file(fullPath, ios::binary);
	if (!file) {
		cout << "Cannot open file: " << fullPath << endl;
		return false;
	}

	EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
	if (!ctx) return false;

	// Отправляем имя файла
	// Сначала длина имени (4 байта), потом само имя
	int filenameLength = static_cast<int>(filename.size());
	if (!sendAll(reinterpret_cast<const char*>(&filenameLength), sizeof(filenameLength))) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	if (!sendAll(filename.c_str(), filenameLength)) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	// Отправка размера файла
	// Узнаём размер через seekg(0, ios::end), затем возвращаемся в начало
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

	// Генерация nonce (12 байт) — случайное число, уникальное для каждого файла.
	// Один и тот же ключ + разный nonce = разный шифротекст.
	unsigned char nonce[12];

	if (RAND_bytes(nonce, sizeof(nonce)) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	// Инициализируем шифр AES-256-GCM
	if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(),
		nullptr, key, nonce) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	// Отправляем nonce получателю — без него он не расшифрует
	if (!sendAll(reinterpret_cast<const char*>(nonce), sizeof(nonce))) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}
	unsigned char plaintext[65536];   // входной буфер (читаем из файла) — оставляем 65536
	unsigned char ciphertext[65568];  // выходной буфер: 65536 + 32 (с запасом на блок AES = 16)
	int ciphertextLen = 0;
	int totalSent = 0;

	// Начинаем шифровать и отправлять данные из файла
	// Читаем кусками по 64 КБ, шифруем и отправляем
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

	// Завершаем шифрование (для GCM обычно 0 байт, но вызывать обязательно)
	if (EVP_EncryptFinal_ex(ctx, ciphertext, &finalLen) != 1) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	if (finalLen > 0 &&
		!sendAll(reinterpret_cast<const char*>(ciphertext), finalLen)) {
		EVP_CIPHER_CTX_free(ctx);
		return false;
	}

	// В конце отправляем тег аутентификации (16 байт)
	// Получатель проверит его при расшифровке — защита от подмены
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

// ================= ПРИЁМ И РАСШИФРОВКА ФАЙЛА =================
// ДЕЛАЕМ ЭТО: принимаем зашифрованный файл, расшифровываем AES-256-GCM и сохраняем в out/.
// ВЫПОЛНЯЕТСЯ по шагам:
//   1) Принимаем длину имени и имя файла, открываем файл в папке out/.
//   2) Принимаем размер файла (uint64) и nonce (12 байт).
//   3) EVP_DecryptInit_ex() — инициализируем расшифровку с тем же ключом и nonce.
//   4) В цикле принимаем шифротекст порциями и расшифровываем EVP_DecryptUpdate(),
//      записывая расшифрованные данные в файл.
//   5) Принимаем тег (16 байт) и устанавливаем его через EVP_CTRL_GCM_SET_TAG.
//   6) EVP_DecryptFinal_ex() — проверяет тег. Если не совпал — файл повреждён/подменён.
bool receiveAllEncrypted() {
	// Создание файла
	EVP_CIPHER_CTX* decrypt = EVP_CIPHER_CTX_new();
	if (!decrypt) return false;
	unsigned char nonce[12];

	// Получение имени файла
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

	// Получение размера файла
	uint64_t fileSize = 0;
	if (!receiveAll(reinterpret_cast<char*>(&fileSize), sizeof(fileSize))) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}

	// Получение nonce
	if (!receiveAll(reinterpret_cast<char*>(nonce), sizeof(nonce))) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}

	// Инициализируем расшифровку тем же ключом и nonce
	if (EVP_DecryptInit_ex(decrypt, EVP_aes_256_gcm(), nullptr, key, nonce) != 1) {
		EVP_CIPHER_CTX_free(decrypt);
		return false;
	}
	unsigned char plaintext[65568];   // выходной буфер: 65552 + 16 (макс. вход + блок AES)
	unsigned char ciphertext[65552];  // входной буфер (принимаем из сети) — оставляем 65552
	int plainTextLen = 0;
	int totalReceived = 0;

	unsigned char tag[16];

	// Начинаем получать и расшифровывать данные из файла
	// Пока не примем все fileSize байт шифротекста
	while (fileSize > 0) {
		int bytesToReceive = static_cast<int>(
			min(static_cast<uint64_t>(sizeof(ciphertext)), fileSize)
			);
		if (!receiveAll(reinterpret_cast<char*>(ciphertext), bytesToReceive)) {
			EVP_CIPHER_CTX_free(decrypt);
			return false;
		};
		if (EVP_DecryptUpdate(decrypt, plaintext, &plainTextLen, ciphertext, bytesToReceive) != 1) {
			EVP_CIPHER_CTX_free(decrypt);
			return false;
		}
		// Запись расшифрованных данных в файл
		if (!file.write(reinterpret_cast<char*>(plaintext), plainTextLen)) {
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

// ================= UDP-ОБНАРУЖЕНИЕ СЕРВЕРА =================
// ДЕЛАЕМ ЭТО: вычисляем широковещательный адрес для IP и маски.
// ВЫПОЛНЯЕТСЯ: формула (ip & mask) | ~mask даёт адрес broadcast подсети.
// Например, IP 192.168.1.10, маска 255.255.255.0 -> broadcast 192.168.1.255.
in_addr getBroadcastAddress(DWORD ip, DWORD mask) {
	in_addr broadcast;
	broadcast.s_addr = (ip & mask) | ~mask;
	return broadcast;
}

// ================= ПОИСК СЕРВЕРА В СЕТИ =================
// ДЕЛАЕМ ЭТО: клиент рассылает UDP-широковещательный запрос и ждёт ответа сервера.
// ВЫПОЛНЯЕТСЯ:
//   1) Создаём UDP-сокет, разрешаем широковещание (SO_BROADCAST), ставим таймаут 2 сек.
//   2) GetIpAddrTable() — получаем список всех сетевых интерфейсов (IP + маска).
//   3) Для каждого интерфейса вычисляем broadcast-адрес и шлём туда "DISCOVER_SERVER".
//   4) recvfrom() — ждём ответ. Сервер отвечает своим IP.
//   5) Если ответ пришёл — возвращаем адрес сервера в outServerAddr.
bool discoverServer(const char* broadcastPort, sockaddr_in& outServerAddr) {
	SOCKET udpSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (udpSock == INVALID_SOCKET) {
		cout << "discoverServer() socket() " << WSAGetLastError() << endl;
		return false;
	}

	// Разрешить широковещание
	BOOL enable = TRUE;
	setsockopt(udpSock, SOL_SOCKET, SO_BROADCAST, (char*)&enable, sizeof(enable));

	// Таймаут приёма 2 секунды
	DWORD timeout = 2000;
	setsockopt(udpSock, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout));

	// Получить таблицу IP-адресов всех сетевых интерфейсов
	PMIB_IPADDRTABLE pTable = nullptr;
	DWORD tableSize = 0;
	GetIpAddrTable(nullptr, &tableSize, 0);
	pTable = (PMIB_IPADDRTABLE)malloc(tableSize);
	if (!pTable || GetIpAddrTable(pTable, &tableSize, 0) != NO_ERROR) {
		cout << "discoverServer() GetIpAddrTable failed" << endl;
		free(pTable);
		closesocket(udpSock);
		return false;
	}

	const char* probe = "DISCOVER_SERVER";
	sockaddr_in target{};
	target.sin_family = AF_INET;
	target.sin_port = htons((u_short)atoi(broadcastPort));

	// Отправить широковещательный пакет по каждому интерфейсу
	int sentCount = 0;
	for (DWORD i = 0; i < pTable->dwNumEntries; i++) {
		DWORD ip = pTable->table[i].dwAddr;
		DWORD mask = pTable->table[i].dwMask;
		if (ip == 0 || ip == htonl(INADDR_LOOPBACK)) continue;

		in_addr bcast = getBroadcastAddress(ip, mask);
		target.sin_addr = bcast;
		if (sendto(udpSock, probe, (int)strlen(probe), 0,
			(sockaddr*)&target, sizeof(target)) != SOCKET_ERROR) {
			sentCount++;
		}
	}
	free(pTable);

	if (sentCount == 0) {
		cout << "discoverServer() no broadcast sent" << endl;
		closesocket(udpSock);
		return false;
	}

	// Ждать ответ сервера
	char buf[256];
	sockaddr_in from{};
	int fromLen = sizeof(from);
	int n = recvfrom(udpSock, buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);
	closesocket(udpSock);

	if (n > 0) {
		outServerAddr = from;
		char ipStr[INET_ADDRSTRLEN];
		inet_ntop(AF_INET, &from.sin_addr, ipStr, sizeof(ipStr));
		cout << "Server discovered at " << ipStr
			<< ":" << ntohs(from.sin_port) << endl;
		return true;
	}

	cout << "discoverServer() no response (timeout)" << endl;
	return false;
}

// ================= UDP-СЛУШАТЕЛЬ НА СЕРВЕРЕ =================
// ДЕЛАЕМ ЭТО: сервер слушает UDP-порт 5001 и отвечает на запросы обнаружения.
// ВЫПОЛНЯЕТСЯ:
//   1) Создаём UDP-сокет и привязываем к порту 5001 (INADDR_ANY).
//   2) В цикле, пока running == true, recvfrom() ждём широковещательный запрос.
//   3) Получив запрос, отвечаем отправителю своим IP-адресом.
// Клиент по этому ответу узнаёт, куда подключаться по TCP.
void udpDiscoveryListener() {
	SOCKET udpSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (udpSock == INVALID_SOCKET) {
		cout << "udpDiscoveryListener() socket() " << WSAGetLastError() << endl;
		return;
	}

	sockaddr_in addr{};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(5001);
	addr.sin_addr.s_addr = INADDR_ANY;

	if (bind(udpSock, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
		cout << "udpDiscoveryListener() bind() " << WSAGetLastError() << endl;
		closesocket(udpSock);
		return;
	}

	cout << "UDP discovery listener started on port 5001" << endl;

	char buf[256];
	sockaddr_in from{};
	int fromLen = sizeof(from);

	while (running) {
		fromLen = sizeof(from);
		int n = recvfrom(udpSock, buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);
		if (n == SOCKET_ERROR) {
			cout << "udpDiscoveryListener() recvfrom() " << WSAGetLastError() << endl;
			break;
		}
		if (n > 0) {
			// Ответить своим IP (адресом, на который пришёл запрос)
			sockaddr_in myAddr{};
			int len = sizeof(myAddr);
			getsockname(udpSock, (sockaddr*)&myAddr, &len);

			// Отправляем IP сервера обратно клиенту
			sendto(udpSock, (char*)&myAddr.sin_addr, sizeof(myAddr.sin_addr), 0,
				(sockaddr*)&from, fromLen);
		}
	}

	closesocket(udpSock);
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