#ifndef GUI_H
#define GUI_H

#include "Blobber.h"
#include "Clusterer.h"
#include "Vision.h"
#include <imgui.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Window;

/**
 * Window for viewing the camera picture and for editing the colors.
 *
 * The window is drawn on the main thread while vision runs on its own thread, so that drawing doesn't slow vision down.
 * Only the vision thread uses the blobber: it hands over pictures and carries out the edits between two frames.
 */
class Gui {
public:
	Gui(Blobber* blobber, int width, int height);
	~Gui();

	/** Main thread: shows the window until the user closes it (returns true) or isRunning becomes false (returns false) */
	bool run(const std::atomic<bool>& isRunning);

	/**
	 * Vision thread: prepares the next picture for the window.
	 * Returns its image for drawing debug markers, or nullptr if the window is still busy with the previous picture.
	 */
	unsigned char* beginPicture();

	/** Vision thread: hands the picture from beginPicture() over to the window */
	void endPicture(const Vision::Result& result, int fps);

	/** Vision thread: carries out the edits made in the window */
	void applyEdits();

private:
	enum class Layout { camera, classified, both };
	enum class Tool { move, paint, erase };
	enum class SaveState { idle, saving, saved, failed };

	struct Marker {
		int x, y, width, height;
		ImU32 color;
	};

	struct Picture {
		std::vector<unsigned char> image; // BGR
		std::vector<unsigned char> classes; // color index of each pixel
		std::vector<Marker> markers;
		int ballCount = 0;
		int basketCount = 0;
		int fps = 0;
	};

	struct Stroke {
		bool isActive = false; // mouse button is down
		bool isNew = false; // makes sure that also a quick click paints once
		unsigned char color = 0;
		int x = 0, y = 0;
		int radius = 0;
		float spread = 0.0f;
	};

	struct View {
		const char* name;
		SDL_Texture* texture;
		ImVec2 position;
	};

	Blobber* blobber;
	int width;
	int height;

	// Owned by the vision thread while isPictureReady is false and by the window while it is true
	std::unique_ptr<Picture> nextPicture;
	std::atomic<bool> isPictureReady;

	// Shared between the threads
	std::mutex editsMutex;
	Stroke stroke;
	std::vector<std::function<void()>> edits;
	std::atomic<SaveState> saveState;
	std::atomic<bool> hasUnsavedColors;

	// Vision thread
	Clusterer clusterer;
	bool isClustering;
	bool isBackupMade;

	void paint(const Stroke& stroke);
	void saveColors();

	// Window
	SDL_Window* window;
	SDL_Renderer* renderer;
	SDL_Texture* cameraTexture;
	SDL_Texture* classifiedTexture;
	ImU32 palette[COLOR_COUNT];
	std::unique_ptr<Picture> picture;
	bool hasPicture;

	Layout layout;
	float zoom; // window pixels per camera pixel
	float fittedZoom; // zoom at which the whole picture fits
	bool isFitted;
	ImVec2 center; // point of the picture that is in the middle of the view

	Tool tool;
	int selectedColor; // 0 when none is selected
	int brushRadius;
	float colorSpread;
	bool isClusteringSelected;
	int clusterCount;
	bool isPainting;
	bool isMouseOverPicture;
	ImVec2 mouse; // position in the picture

	bool isQuitRequested;
	bool isQuitConfirmed;
	bool isQuittingAfterSave;

	bool update();
	void createTextures();
	void uploadPicture();
	void drawToolbar();
	void drawViews();
	void drawStatus();
	void drawControls();
	void drawQuitDialog();
	void handleViewInput(const View& view, const ImVec2& size);
	void drawView(const View& view, const ImVec2& size);
	void setZoom(float newZoom, const ImVec2& fixedPoint);
	void selectColor(int color);
	void save();
	void edit(std::function<void()> action);
	void endStroke();
	const char* getColorName(int color);
};

#endif // GUI_H
