#include "HubCom.h"

#include <ws2tcpip.h>
#include <iostream>
#include <stdexcept>
#include <system_error>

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
	WSADATA wsaData;
	int startupError = WSAStartup(MAKEWORD(2, 2), &wsaData);

	if (startupError != 0) {
		throw std::system_error(startupError, std::system_category(), "Could not start Windows sockets");
	}

	sockaddr_in localEndpoint = createEndpoint("127.0.0.1", port);
	serverEndpoint = createEndpoint(serverAddress, serverPort);

	socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

	if (
		socket == INVALID_SOCKET ||
		bind(socket, reinterpret_cast<sockaddr*>(&localEndpoint), sizeof(localEndpoint)) == SOCKET_ERROR
	) {
		throw std::system_error(WSAGetLastError(), std::system_category(), "Could not open UDP port " + std::to_string(port));
	}
}

HubCom::~HubCom() {
	isClosing = true;

	// Also makes the receiver thread stop waiting for a message
	closesocket(socket);

	if (receiverThread.joinable()) {
		receiverThread.join();
	}

	WSACleanup();
}

void HubCom::run() {
	receiverThread = std::thread(&HubCom::receive, this);
}

void HubCom::receive() {
	char data[maxMessageLength];

	while (!isClosing) {
		int length = recvfrom(socket, data, maxMessageLength, 0, nullptr, nullptr);

		// Errors are ignored, because Windows also reports one here when the hub is not running.
		// Messages that are too long end up here as well.
		if (length > 0) {
			std::lock_guard<std::mutex> guard(messagesMutex);

			messages.emplace(data, length);
		}
	}
}

void HubCom::send(const char* data, std::size_t length) {
	int sentLength = sendto(
		socket, data, static_cast<int>(length), 0,
		reinterpret_cast<sockaddr*>(&serverEndpoint), sizeof(serverEndpoint)
	);

	if (sentLength == SOCKET_ERROR) {
		std::cout << "! Sending to hub failed, error " << WSAGetLastError() << std::endl;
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
