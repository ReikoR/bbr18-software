#ifndef XIMEA_TEST_COMM_H
#define XIMEA_TEST_COMM_H

#include <winsock2.h>
#include <atomic>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

class HubCom {
public:
	HubCom(unsigned short port, const std::string& serverAddress, unsigned short serverPort);
	~HubCom();

	void run();

	void send(const char* data, std::size_t length);

	bool gotMessages();

	std::string dequeueMessage();

private:
	SOCKET socket;
	sockaddr_in serverEndpoint;

	std::queue<std::string> messages;
	std::mutex messagesMutex;

	std::thread receiverThread;
	std::atomic<bool> isClosing;

	void receive();
};

#endif //XIMEA_TEST_COMM_H
