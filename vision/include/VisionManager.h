#ifndef XIMEA_TEST_VISION_MANAGER_H
#define XIMEA_TEST_VISION_MANAGER_H

#include "Vision.h"
#include "FpsCounter.h"
#include "HubCom.h"
#include <string>
#include <json.hpp>
#include <atomic>
#include <memory>

class XimeaCamera;
class Blobber;
class Gui;

class VisionManager {

public:
	VisionManager();
	~VisionManager();

	void setup();
	void run();

	void setupCameras();
	void setupSignalHandler();
	void setupGui();
	void setupVision();
	void setupFpsCounter();
	void setupHubCom();

	bool debugVision;
	bool showGui;

private:
	void loadConf();
	void runMainLoop();
	void setupXimeaCamera(std::string name, XimeaCamera* camera);

	XimeaCamera* frontCamera;
	Gui* gui;
	Blobber* blobber;
	Vision* vision;
	std::unique_ptr<Vision::Result> visionResult;
	FpsCounter* fpsCounter;
	HubCom* hubCom;

	nlohmann::json conf;

	std::atomic<bool> running;
	float dt;
	double lastStepTime;
	float totalTime;
	Dir debugCameraDir;

	void sendState();
	void handleCommunicationMessages();
	void handleCommunicationMessage(std::string message);
	bool isBlobBall(Blobber::Blob blob);
};

#endif