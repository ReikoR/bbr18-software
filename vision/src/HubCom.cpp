#include "HubCom.h"

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#endif

#include <iostream>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
static int getSocketError() {
	return WSAGetLastError();
}
#else
static const int INVALID_SOCKET = -1;
static const int SOCKET_ERROR = -1;

static int getSocketError() {
	return errno;
}

static void closesocket(SOCKET socket) {
	close(socket);
}
#endif

static const int maxMessageLength = 1024;

static sockaddr_in createEndpoint(const std::string& address, unsigned short port) {
	sockaddr_in endpoint = {};

	endpoint.sin_family = AF_INET;
	endpoint.sin_port = htons(port);

	if (inet_pton(AF_INET, address.c_str(), &endpoint.sin_addr) != 1) {
		throw std::invalid_argument("Not a valid IP address: " + address);
	}

	return endpoint;
}

HubCom::HubCom(unsigned short port, const std::string& serverAddress, unsigned short serverPort) :
		socket(INVALID_SOCKET),
		isClosing(false)
{
#ifdef _WIN32
	WSADATA wsaData;
	int startupError = WSAStartup(MAKEWORD(2, 2), &wsaData);

	if (startupError != 0) {
		throw std::system_error(startupError, std::system_category(), "Could not start Windows sockets");
	}
#endif

	sockaddr_in localEndpoint = createEndpoint("127.0.0.1", port);
	serverEndpoint = createEndpoint(serverAddress, serverPort);

	socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

	if (
		socket == INVALID_SOCKET ||
		bind(socket, reinterpret_cast<sockaddr*>(&localEndpoint), sizeof(localEndpoint)) == SOCKET_ERROR
	) {
		throw std::system_error(getSocketError(), std::system_category(), "Could not open UDP port " + std::to_string(port));
	}
}

HubCom::~HubCom() {
	isClosing = true;

	if (receiverThread.joinable()) {
		receiverThread.join();
	}

	closesocket(socket);

#ifdef _WIN32
	WSACleanup();
#endif
}

void HubCom::run() {
	receiverThread = std::thread(&HubCom::receive, this);
}

void HubCom::receive() {
	// One byte more than allowed to recognize messages that are too long
	char data[maxMessageLength + 1];

	while (!isClosing) {
		fd_set sockets;
		FD_ZERO(&sockets);
		FD_SET(socket, &sockets);

		// Waits in short steps to notice when vision is closing
		timeval timeout = {0, 100 * 1000};

		if (select((int)socket + 1, &sockets, nullptr, nullptr, &timeout) <= 0) {
			continue;
		}

		int length = (int)recvfrom(socket, data, sizeof(data), 0, nullptr, nullptr);

		// Errors are ignored, because Windows also reports one here when the hub is not running
		if (length > 0 && length <= maxMessageLength) {
			std::lock_guard<std::mutex> guard(messagesMutex);

			messages.emplace(data, length);
		}
	}
}

void HubCom::send(const char* data, std::size_t length) {
	int sentLength = (int)sendto(
		socket, data, static_cast<int>(length), 0,
		reinterpret_cast<sockaddr*>(&serverEndpoint), sizeof(serverEndpoint)
	);

	if (sentLength == SOCKET_ERROR) {
		std::cout << "! Sending to hub failed, error " << getSocketError() << std::endl;
	}
}

bool HubCom::gotMessages() {
	std::lock_guard<std::mutex> guard(messagesMutex);

	return !messages.empty();
}

std::string HubCom::dequeueMessage() {
	std::lock_guard<std::mutex> guard(messagesMutex);

	if (messages.empty()) {
		return "";
	}

	std::string message = messages.front();

	messages.pop();

	return message;
}
