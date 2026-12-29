#define IMGUI_DEFINE_MATH_OPERATORS

#include "Gui.h"
#include "GuiFont.h"
#include "ImageProcessor.h"

#include <SDL3/SDL.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <stdexcept>

static const char* const colorsFilename = "colors.dat";
static const char* const colorsBackupFilename = "colors_backup.dat";

static const int minBrushRadius = 2;
static const int maxBrushRadius = 200;
static const Uint64 minUpdateTime = 8; // milliseconds
static const float maxZoom = 40.0f;
static const float zoomStep = 1.25f;
static const float pixelatedZoom = 2.0f; // from here on camera pixels are shown as sharp squares

static const ImU32 accentColor = IM_COL32(47, 111, 214, 255);
static const ImU32 accentHoverColor = IM_COL32(66, 130, 232, 255);
static const ImU32 outlineColor = IM_COL32(0, 0, 0, 170);
static const ImU32 mutedTextColor = IM_COL32(165, 172, 184, 255);

static void applyStyle(float scale) {
	ImGuiStyle& style = ImGui::GetStyle();

	style = ImGuiStyle();
	ImGui::StyleColorsDark(&style);

	style.FontSizeBase = 16.0f;
	style.WindowPadding = ImVec2(12, 12);
	style.FramePadding = ImVec2(12, 7);
	style.ItemSpacing = ImVec2(8, 8);
	style.WindowBorderSize = 0;
	style.FrameRounding = 6;
	style.GrabRounding = 6;
	style.GrabMinSize = 20;

	style.Colors[ImGuiCol_Text] = ImColor(236, 239, 244);
	style.Colors[ImGuiCol_WindowBg] = ImColor(27, 29, 34);
	style.Colors[ImGuiCol_Button] = ImColor(58, 64, 75);
	style.Colors[ImGuiCol_ButtonHovered] = ImColor(78, 86, 100);
	style.Colors[ImGuiCol_ButtonActive] = ImColor(accentColor);
	style.Colors[ImGuiCol_FrameBg] = ImColor(45, 50, 59);
	style.Colors[ImGuiCol_FrameBgHovered] = ImColor(58, 64, 75);
	style.Colors[ImGuiCol_FrameBgActive] = ImColor(58, 64, 75);
	style.Colors[ImGuiCol_SliderGrab] = ImColor(accentColor);
	style.Colors[ImGuiCol_SliderGrabActive] = ImColor(accentHoverColor);
	style.Colors[ImGuiCol_CheckMark] = ImColor(236, 239, 244);
	style.Colors[ImGuiCol_PopupBg] = ImColor(36, 39, 46);
	style.Colors[ImGuiCol_TitleBgActive] = ImColor(45, 50, 59);
	style.Colors[ImGuiCol_ModalWindowDimBg] = ImColor(0, 0, 0, 140);

	style.ScaleAllSizes(scale);
	style.FontScaleDpi = scale;
}

/** Size of the controls in window coordinates, which are pixels on Windows and X11, but already enlarged on Wayland */
static float getUiScale(SDL_Window* window) {
	return SDL_GetWindowDisplayScale(window) / SDL_GetWindowPixelDensity(window);
}

/** Button that stays highlighted while its option is chosen */
static bool choiceButton(const char* label, bool isChosen, const ImVec2& size = ImVec2(0, 0)) {
	if (isChosen) {
		ImGui::PushStyleColor(ImGuiCol_Button, accentColor);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentHoverColor);
	}

	bool isClicked = ImGui::Button(label, size);

	if (isChosen) {
		ImGui::PopStyleColor(2);
	}

	return isClicked;
}

/** Width of one of several buttons that together fill the line */
static float getSharedWidth(int count) {
	return (ImGui::GetContentRegionAvail().x - (float)(count - 1) * ImGui::GetStyle().ItemSpacing.x) / (float)count;
}

static float getFittedZoom(const ImVec2& size, int width, int height) {
	return std::min(size.x / (float)width, size.y / (float)height);
}

Gui::Gui(Blobber* blobber, int width, int height) :
	blobber(blobber), width(width), height(height),
	nextPicture(new Picture()), isPictureReady(false),
	saveState(SaveState::idle), hasUnsavedColors(false),
	isClustering(false), isBackupMade(false),
	picture(new Picture()), hasPicture(false),
	layout(Layout::both),
	zoom(1.0f), fittedZoom(1.0f), isFitted(true), center((float)width / 2, (float)height / 2),
	tool(Tool::move), selectedColor(0), brushRadius(50), colorSpread(2.0f),
	isClusteringSelected(false), clusterCount(clusterer.centroidCount),
	isPainting(false), isMouseOverPicture(false),
	isQuitRequested(false), isQuitConfirmed(false), isQuittingAfterSave(false)
{
	for (Picture* buffer : {nextPicture.get(), picture.get()}) {
		buffer->image.resize(width * height * 3);
		buffer->classes.resize(width * height);
	}

	for (int i = 0; i < COLOR_COUNT; i++) {
		Blobber::ColorClassState* color = blobber->getColor(Blobber::BlobColor(i));

		palette[i] = 0xFF000000u | color->r << 16 | color->g << 8 | color->b;
	}

	if (!SDL_Init(SDL_INIT_VIDEO)) {
		throw std::runtime_error(std::string("Could not start the GUI: ") + SDL_GetError());
	}

	float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
	SDL_Rect screen = {0, 0, 1280, 800};
	SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &screen);

	window = SDL_CreateWindow(
		"Vision",
		std::min((int)(1500 * scale), screen.w * 9 / 10), std::min((int)(860 * scale), screen.h * 9 / 10),
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY
	);
	renderer = window != nullptr ? SDL_CreateRenderer(window, nullptr) : nullptr;

	if (renderer == nullptr) {
		throw std::runtime_error(std::string("Could not open the GUI window: ") + SDL_GetError());
	}

	SDL_SetRenderVSync(renderer, 1);
	SDL_SetWindowMinimumSize(window, (int)(900 * scale), (int)(500 * scale));

	createTextures();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();

	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;

	ImFontConfig fontConfig;
	fontConfig.FontDataOwnedByAtlas = false;
	io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(guiFont), sizeof(guiFont), 0.0f, &fontConfig);

	applyStyle(getUiScale(window));

	ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
	ImGui_ImplSDLRenderer3_Init(renderer);

	SDL_ShowWindow(window);
}

Gui::~Gui() {
	ImGui_ImplSDLRenderer3_Shutdown();
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();

	SDL_DestroyTexture(cameraTexture);
	SDL_DestroyTexture(classifiedTexture);
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
}

// ---------------------------------------------------------------- vision thread

unsigned char* Gui::beginPicture() {
	if (isPictureReady) {
		return nullptr;
	}

	if (isClustering) {
		clusterer.processFrame(blobber->bgr);
		clusterer.getSegmentedRgb(nextPicture->image.data());
	} else {
		memcpy(nextPicture->image.data(), blobber->bgr, nextPicture->image.size());
	}

	memcpy(nextPicture->classes.data(), blobber->segmented, nextPicture->classes.size());

	return nextPicture->image.data();
}

void Gui::endPicture(const Vision::Result& result, int fps) {
	auto addMarkers = [this](const ObjectList& objects) {
		for (const Object* object : objects) {
			Blobber::BlobColor colorIndex = Blobber::BlobColor::green;

			if (object->type == Side::BLUE) {
				colorIndex = Blobber::BlobColor::blue;
			} else if (object->type == Side::MAGENTA) {
				colorIndex = Blobber::BlobColor::magenta;
			}

			// Lighter than the color itself to stand out from the object
			Blobber::ColorClassState* color = blobber->getColor(colorIndex);
			ImU32 markerColor = IM_COL32((color->r + 255) / 2, (color->g + 255) / 2, (color->b + 255) / 2, 255);

			nextPicture->markers.push_back({object->x, object->y, object->width, object->height, markerColor});
		}
	};

	nextPicture->markers.clear();
	addMarkers(result.balls);
	addMarkers(result.baskets);

	nextPicture->ballCount = (int)result.balls.size();
	nextPicture->basketCount = (int)result.baskets.size();
	nextPicture->fps = fps;

	isPictureReady = true;
}

void Gui::applyEdits() {
	Stroke currentStroke;
	std::vector<std::function<void()>> currentEdits;

	{
		std::lock_guard<std::mutex> guard(editsMutex);

		currentStroke = stroke;
		stroke.isNew = false;
		currentEdits.swap(edits);
	}

	if (currentStroke.isActive || currentStroke.isNew) {
		paint(currentStroke);
	}

	for (auto& action : currentEdits) {
		action();
	}

	if (!currentEdits.empty()) {
		hasUnsavedColors = blobber->hasUnsavedColors();
	}
}

void Gui::saveColors() {
	// The backup has the colors from before this session, also when saving several times
	if (!isBackupMade) {
		std::error_code error;

		std::filesystem::copy_file(colorsFilename, colorsBackupFilename, std::filesystem::copy_options::overwrite_existing, error);
		isBackupMade = true;
	}

	saveState = blobber->saveColors(colorsFilename) ? SaveState::saved : SaveState::failed;
}

void Gui::paint(const Stroke& stroke) {
	if (isClustering) {
		clusterer.processFrame(blobber->bgr);
		blobber->setPixelClusterRange(
			clusterer.centroids,
			clusterer.getCentroidIndexAt(stroke.x, stroke.y),
			clusterer.centroidCount,
			stroke.color
		);

		return;
	}

	ImageProcessor::RGBInfo rgbInfo = ImageProcessor::extractColors(
		blobber->bgr, width, height, stroke.x, stroke.y, stroke.radius, stroke.spread
	);

	blobber->setPixelColors(rgbInfo, stroke.color);
}

// ---------------------------------------------------------------- window

bool Gui::run(const std::atomic<bool>& isRunning) {
	bool isClosed = false;

	while (isRunning && !isClosed) {
		isClosed = !update();
	}

	endStroke();

	return isClosed;
}

/** Draws the window once. Returns false when it was closed. */
bool Gui::update() {
	Uint64 startTime = SDL_GetTicks();
	SDL_Event event;

	while (SDL_PollEvent(&event)) {
		ImGui_ImplSDL3_ProcessEvent(&event);

		if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
			if (!hasUnsavedColors) {
				return false;
			}

			// Let the user decide, the window may be minimized
			isQuitRequested = true;
			SDL_RestoreWindow(window);
			SDL_RaiseWindow(window);
		}

		if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
			applyStyle(getUiScale(window));
		}

		// Happens for example when reconnecting with Remote Desktop
		if (event.type == SDL_EVENT_RENDER_DEVICE_RESET) {
			SDL_DestroyTexture(cameraTexture);
			SDL_DestroyTexture(classifiedTexture);
			createTextures();

			ImGui_ImplSDLRenderer3_DestroyDeviceObjects();
			ImGui_ImplSDLRenderer3_CreateDeviceObjects();

			hasPicture = false;
		}
	}

	if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
		SDL_Delay(10);

		return true;
	}

	if (isPictureReady) {
		std::swap(picture, nextPicture);
		isPictureReady = false;
		hasPicture = true;

		uploadPicture();
	}

	ImGui_ImplSDLRenderer3_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::Begin("Vision", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse);

	float controlsWidth = ImGui::GetFontSize() * 15;

	ImGui::BeginChild("pictures", ImVec2(-controlsWidth - ImGui::GetStyle().WindowPadding.x, 0), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	drawToolbar();
	drawViews();
	drawStatus();
	ImGui::EndChild();

	ImGui::SameLine(0, ImGui::GetStyle().WindowPadding.x);

	ImGui::BeginChild("controls");
	drawControls();
	ImGui::EndChild();

	drawQuitDialog();
	ImGui::End();
	ImGui::Render();

	ImGuiIO& io = ImGui::GetIO();
	SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
	SDL_RenderPresent(renderer);

	// Usually SDL_RenderPresent() waits for the screen, but not while the window is hidden
	Uint64 duration = SDL_GetTicks() - startTime;

	if (duration < minUpdateTime) {
		SDL_Delay((Uint32)(minUpdateTime - duration));
	}

	return !isQuitConfirmed && !(isQuittingAfterSave && saveState == SaveState::saved);
}

void Gui::createTextures() {
	cameraTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
	classifiedTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
}

void Gui::uploadPicture() {
	void* pixels;
	int rowSize;

	if (SDL_LockTexture(cameraTexture, nullptr, &pixels, &rowSize)) {
		const unsigned char* in = picture->image.data();

		for (int y = 0; y < height; y++) {
			auto* out = reinterpret_cast<ImU32*>(static_cast<unsigned char*>(pixels) + y * rowSize);

			for (int x = 0; x < width; x++, in += 3) {
				out[x] = 0xFF000000u | in[2] << 16 | in[1] << 8 | in[0];
			}
		}

		SDL_UnlockTexture(cameraTexture);
	}

	if (SDL_LockTexture(classifiedTexture, nullptr, &pixels, &rowSize)) {
		const unsigned char* in = picture->classes.data();

		for (int y = 0; y < height; y++, in += width) {
			auto* out = reinterpret_cast<ImU32*>(static_cast<unsigned char*>(pixels) + y * rowSize);

			for (int x = 0; x < width; x++) {
				out[x] = in[x] < COLOR_COUNT ? palette[in[x]] : palette[0];
			}
		}

		SDL_UnlockTexture(classifiedTexture);
	}
}

void Gui::drawToolbar() {
	if (choiceButton("Camera", layout == Layout::camera)) {
		layout = Layout::camera;
	}

	ImGui::SameLine();

	if (choiceButton("Classified", layout == Layout::classified)) {
		layout = Layout::classified;
	}

	ImGui::SameLine();

	if (choiceButton("Both", layout == Layout::both)) {
		layout = Layout::both;
	}

	ImGui::SameLine(0, ImGui::GetFontSize() * 2);

	if (ImGui::Button("-", ImVec2(ImGui::GetFrameHeight(), 0))) {
		setZoom(zoom / zoomStep, center);
	}

	ImGui::SameLine();

	// Centered in a fixed width so that the buttons stay in place
	std::string zoomText = std::to_string(std::lround(zoom * 100)) + "%";
	float zoomTextWidth = ImGui::CalcTextSize("0000%").x;
	float zoomTextStart = ImGui::GetCursorPosX();

	ImGui::SetCursorPosX(zoomTextStart + (zoomTextWidth - ImGui::CalcTextSize(zoomText.c_str()).x) / 2);
	ImGui::TextUnformatted(zoomText.c_str());
	ImGui::SameLine(zoomTextStart + zoomTextWidth + ImGui::GetStyle().ItemSpacing.x);

	if (ImGui::Button("+", ImVec2(ImGui::GetFrameHeight(), 0))) {
		setZoom(zoom * zoomStep, center);
	}

	ImGui::SameLine();

	if (choiceButton("Fit", isFitted)) {
		isFitted = true;
	}

	if (hasPicture) {
		char text[64];
		snprintf(
			text, sizeof(text), "%d fps   %d %s   %d %s", picture->fps,
			picture->ballCount, picture->ballCount == 1 ? "ball" : "balls",
			picture->basketCount, picture->basketCount == 1 ? "basket" : "baskets"
		);

		ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(text).x);
		ImGui::TextUnformatted(text);
	}
}

void Gui::drawViews() {
	ImVec2 position = ImGui::GetCursorScreenPos();
	ImVec2 size = ImGui::GetContentRegionAvail();
	float gap = ImGui::GetStyle().ItemSpacing.x;

	size.x = std::max(size.x, 1.0f);
	size.y = std::max(size.y - ImGui::GetTextLineHeight() - ImGui::GetStyle().ItemSpacing.y, 1.0f);

	std::vector<View> views;
	ImVec2 viewSize = size;

	if (layout == Layout::both) {
		ImVec2 besideSize((size.x - gap) / 2, size.y);
		ImVec2 belowSize(size.x, (size.y - gap) / 2);
		bool isBeside = getFittedZoom(besideSize, width, height) >= getFittedZoom(belowSize, width, height);

		viewSize = isBeside ? besideSize : belowSize;
		views.push_back({"Camera", cameraTexture, position});
		views.push_back({"Classified", classifiedTexture, position + (isBeside ? ImVec2(viewSize.x + gap, 0) : ImVec2(0, viewSize.y + gap))});
	} else if (layout == Layout::camera) {
		views.push_back({"Camera", cameraTexture, position});
	} else {
		views.push_back({"Classified", classifiedTexture, position});
	}

	fittedZoom = getFittedZoom(viewSize, width, height);
	isMouseOverPicture = false;

	ImGui::PushID("views");

	for (const View& view : views) {
		handleViewInput(view, viewSize);
	}

	ImGui::PopID();

	if (isFitted || zoom < fittedZoom) {
		isFitted = true;
		zoom = fittedZoom;
		center = ImVec2((float)width / 2, (float)height / 2);
	}

	// The picture can be moved around freely, but not out of sight
	center.x = std::clamp(center.x, 0.0f, (float)width);
	center.y = std::clamp(center.y, 0.0f, (float)height);

	for (const View& view : views) {
		drawView(view, viewSize);
	}

	ImGui::SetCursorScreenPos(position + ImVec2(0, size.y + ImGui::GetStyle().ItemSpacing.y));
}

void Gui::handleViewInput(const View& view, const ImVec2& size) {
	const ImGuiIO& io = ImGui::GetIO();

	ImGui::SetCursorScreenPos(view.position);
	ImGui::InvisibleButton(view.name, size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);

	bool isHovered = ImGui::IsItemHovered();
	bool isActive = ImGui::IsItemActive();

	if (ImGui::IsItemDeactivated()) {
		endStroke();
	}

	if (!hasPicture || (!isHovered && !isActive)) {
		return;
	}

	ImVec2 position = center + (io.MousePos - view.position - size / 2) / zoom;

	if (isHovered && io.MouseWheel != 0) {
		if (io.KeyCtrl) {
			brushRadius = std::clamp(brushRadius + (int)std::lround(io.MouseWheel * 5), minBrushRadius, maxBrushRadius);
		} else {
			setZoom(zoom * std::pow(zoomStep, io.MouseWheel), position);
		}
	}

	isMouseOverPicture = position.x >= 0 && position.y >= 0 && position.x < (float)width && position.y < (float)height;
	mouse = position;

	if (!isActive) {
		return;
	}

	bool isLeftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
	bool isRightDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);

	if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (tool == Tool::move && isLeftDown)) {
		center -= io.MouseDelta / zoom;
	} else if (tool != Tool::move && (isLeftDown || isRightDown)) {
		std::lock_guard<std::mutex> guard(editsMutex);

		stroke.isActive = true;
		stroke.isNew = stroke.isNew || !isPainting;
		stroke.color = tool == Tool::paint && !isRightDown ? selectedColor : 0;
		stroke.x = std::clamp((int)position.x, 0, width - 1);
		stroke.y = std::clamp((int)position.y, 0, height - 1);
		stroke.radius = brushRadius;
		stroke.spread = colorSpread;

		isPainting = true;
	}
}

void Gui::drawView(const View& view, const ImVec2& size) {
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	ImVec2 middle = view.position + size / 2;
	float lineWidth = std::max(ImGui::GetFontSize() / 8, 1.0f);

	auto toScreen = [&](float x, float y) { return middle + (ImVec2(x, y) - center) * zoom; };

	drawList->PushClipRect(view.position, view.position + size, true);
	drawList->AddRectFilled(view.position, view.position + size, IM_COL32(14, 15, 18, 255));

	if (hasPicture) {
		bool isPixelated = zoom >= pixelatedZoom;

		// Only the visible part, because renderers can't handle the size of the whole picture when it is zoomed in
		ImVec2 pictureSize((float)width, (float)height);
		ImVec2 visibleStart = center - size / zoom / 2;
		ImVec2 visibleEnd = center + size / zoom / 2;

		visibleStart = ImVec2(std::max(visibleStart.x, 0.0f), std::max(visibleStart.y, 0.0f));
		visibleEnd = ImVec2(std::min(visibleEnd.x, pictureSize.x), std::min(visibleEnd.y, pictureSize.y));

		if (isPixelated) {
			drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest, nullptr);
		}

		drawList->AddImage(
			(ImTextureID)(intptr_t)view.texture,
			toScreen(visibleStart.x, visibleStart.y), toScreen(visibleEnd.x, visibleEnd.y),
			visibleStart / pictureSize, visibleEnd / pictureSize
		);

		if (isPixelated) {
			drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear, nullptr);
		}

		drawList->AddLine(toScreen((float)width / 2, 0), toScreen((float)width / 2, (float)height), IM_COL32(255, 60, 60, 150), lineWidth / 2);

		for (const Marker& marker : picture->markers) {
			ImVec2 topLeft = toScreen((float)marker.x - (float)marker.width / 2, (float)marker.y - (float)marker.height / 2);
			ImVec2 bottomRight = toScreen((float)marker.x + (float)marker.width / 2, (float)marker.y + (float)marker.height / 2);

			drawList->AddRect(topLeft, bottomRight, outlineColor, 0, 0, lineWidth * 1.5f);
			drawList->AddRect(topLeft, bottomRight, marker.color, 0, 0, lineWidth);
		}

		if (isMouseOverPicture && tool != Tool::move) {
			ImVec2 position = toScreen(mouse.x, mouse.y);

			if (isClusteringSelected) {
				float length = ImGui::GetFontSize() / 2;

				for (float thickness : {lineWidth * 2, lineWidth}) {
					ImU32 color = thickness > lineWidth ? outlineColor : IM_COL32_WHITE;

					drawList->AddLine(position - ImVec2(length, 0), position + ImVec2(length, 0), color, thickness);
					drawList->AddLine(position - ImVec2(0, length), position + ImVec2(0, length), color, thickness);
				}
			} else {
				float radius = (float)brushRadius * zoom;

				drawList->AddCircle(position, radius, outlineColor, 0, lineWidth * 2);
				drawList->AddCircle(position, radius, isPainting ? accentHoverColor : IM_COL32_WHITE, 0, lineWidth);
			}
		}
	} else {
		const char* text = "No picture from the camera";

		drawList->AddText(middle - ImGui::CalcTextSize(text) / 2, mutedTextColor, text);
	}

	ImVec2 padding = ImGui::GetStyle().FramePadding / 2;
	ImVec2 labelPosition = view.position + ImVec2(padding.x, padding.x);

	drawList->AddRectFilled(labelPosition, labelPosition + ImGui::CalcTextSize(view.name) + padding * 2, outlineColor, ImGui::GetStyle().FrameRounding);
	drawList->AddText(labelPosition + padding, IM_COL32_WHITE, view.name);
	drawList->PopClipRect();
}

void Gui::drawStatus() {
	ImGui::PushStyleColor(ImGuiCol_Text, mutedTextColor);

	if (hasPicture && isMouseOverPicture) {
		int index = (int)mouse.y * width + (int)mouse.x;
		const unsigned char* pixel = &picture->image[index * 3];
		const char* colorName = getColorName(picture->classes[index]);

		ImGui::Text(
			"x %d, y %d   red %d, green %d, blue %d   %s",
			(int)mouse.x, (int)mouse.y, pixel[2], pixel[1], pixel[0], colorName != nullptr ? colorName : "no color"
		);
	} else if (tool == Tool::move) {
		ImGui::TextUnformatted("Wheel: zoom   Drag: move   Pick a color to paint");
	} else {
		ImGui::TextUnformatted("Wheel: zoom   Middle button: move   Ctrl + wheel: brush size   Right button: erase");
	}

	ImGui::PopStyleColor();
}

void Gui::drawControls() {
	ImGuiStyle& style = ImGui::GetStyle();

	for (int i = 1; i < COLOR_COUNT; i++) {
		if (getColorName(i) == nullptr) {
			continue;
		}

		ImVec2 position = ImGui::GetCursorScreenPos();
		std::string name = getColorName(i);
		name[0] = (char)toupper(name[0]);

		ImGui::PushID(i);

		if (choiceButton("##color", selectedColor == i, ImVec2(-1, 0))) {
			selectColor(i);
		}

		ImGui::PopID();

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		ImVec2 swatchPosition = position + ImVec2(style.FramePadding.x, style.FramePadding.y);
		ImVec2 swatchSize(ImGui::GetFontSize(), ImGui::GetFontSize());
		Blobber::ColorClassState* color = blobber->getColor(Blobber::BlobColor(i));

		drawList->AddRectFilled(swatchPosition, swatchPosition + swatchSize, IM_COL32(color->r, color->g, color->b, 255), style.FrameRounding / 2);
		drawList->AddRect(swatchPosition, swatchPosition + swatchSize, IM_COL32(255, 255, 255, 120), style.FrameRounding / 2);
		drawList->AddText(swatchPosition + ImVec2(swatchSize.x + style.FramePadding.x, 0), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
	}

	ImGui::Dummy(ImVec2(0, style.ItemSpacing.y));

	float toolWidth = getSharedWidth(3);

	if (choiceButton("Move", tool == Tool::move, ImVec2(toolWidth, 0))) {
		tool = Tool::move;
	}

	ImGui::SameLine();

	if (choiceButton("Paint", tool == Tool::paint, ImVec2(toolWidth, 0))) {
		selectColor(selectedColor != 0 ? selectedColor : (int)Blobber::BlobColor::green);
	}

	ImGui::SameLine();

	if (choiceButton("Erase", tool == Tool::erase, ImVec2(toolWidth, 0))) {
		tool = Tool::erase;
	}

	ImGui::BeginDisabled(isClusteringSelected);
	ImGui::TextUnformatted("Brush size");
	ImGui::SetNextItemWidth(-1);
	ImGui::SliderInt("##brushSize", &brushRadius, minBrushRadius, maxBrushRadius, "%d px", ImGuiSliderFlags_AlwaysClamp);

	ImGui::TextUnformatted("Color spread");
	ImGui::SetNextItemWidth(-1);
	ImGui::SliderFloat("##colorSpread", &colorSpread, 1.0f, 10.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SetItemTooltip("How far a color under the brush may be from the average and still be included");
	ImGui::EndDisabled();

	if (ImGui::Checkbox("Group similar colors", &isClusteringSelected)) {
		edit([this, isSelected = isClusteringSelected] { isClustering = isSelected; });
	}

	ImGui::SetItemTooltip("Paint or erase all pixels of a similar color with one click");

	if (isClusteringSelected) {
		ImGui::SetNextItemWidth(-1);
		ImGui::SliderInt("##clusterCount", &clusterCount, 1, 64, "%d groups", ImGuiSliderFlags_AlwaysClamp);

		if (ImGui::IsItemDeactivatedAfterEdit()) {
			edit([this, count = clusterCount] { clusterer.setCentroidCount(count); });
		}
	}

	ImGui::Dummy(ImVec2(0, style.ItemSpacing.y));

	float actionWidth = getSharedWidth(2);

	if (ImGui::Button("Undo", ImVec2(actionWidth, 0)) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteGlobal)) {
		edit([this] { blobber->undo(); });
	}

	ImGui::SetItemTooltip("Ctrl + Z");
	ImGui::SameLine();

	if (ImGui::Button("Clear all", ImVec2(actionWidth, 0))) {
		edit([this] {
			blobber->clearColors();
			blobber->createHistoryEntry();
		});
	}

	ImGui::BeginDisabled(selectedColor == 0);

	std::string clearLabel = selectedColor != 0 ? std::string("Clear ") + getColorName(selectedColor) : "Clear selected";

	if (ImGui::Button((clearLabel + "###clearSelected").c_str(), ImVec2(-1, 0))) {
		edit([this, color = (unsigned char)selectedColor] {
			blobber->clearColor(color);
			blobber->createHistoryEntry();
		});
	}

	ImGui::EndDisabled();

	ImGui::Dummy(ImVec2(0, style.ItemSpacing.y));

	if (saveState == SaveState::failed) {
		ImGui::TextUnformatted("Saving failed");
	} else {
		ImGui::TextUnformatted(hasUnsavedColors ? "Not saved yet" : "Saved");
	}

	if (choiceButton("Save colors", hasUnsavedColors, ImVec2(-1, 0)) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) {
		save();
	}

	ImGui::SetItemTooltip("Ctrl + S. The colors from before this session are kept in %s.", colorsBackupFilename);
}

void Gui::drawQuitDialog() {
	const char* title = "Save the colors?";

	if (isQuitRequested) {
		isQuitRequested = false;
		ImGui::OpenPopup(title);
	}

	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ImGui::GetStyle().FrameRounding);

	bool isOpen = ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

	ImGui::PopStyleVar();

	if (!isOpen) {
		return;
	}

	ImGui::TextUnformatted("The colors have changed since they were last saved.");

	if (saveState == SaveState::failed) {
		ImGui::Text("Saving %s failed.", colorsFilename);
	}

	ImGui::Dummy(ImVec2(0, ImGui::GetStyle().ItemSpacing.y));

	if (choiceButton("Save and quit", true)) {
		isQuittingAfterSave = true;
		save();
	}

	ImGui::SameLine();

	if (ImGui::Button("Quit without saving")) {
		isQuitConfirmed = true;
	}

	ImGui::SameLine();

	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
		isQuittingAfterSave = false;
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}

void Gui::setZoom(float newZoom, const ImVec2& fixedPoint) {
	newZoom = std::clamp(newZoom, fittedZoom, std::max(fittedZoom, maxZoom));

	center = fixedPoint + (center - fixedPoint) * (zoom / newZoom);
	zoom = newZoom;
	isFitted = newZoom <= fittedZoom;
}

void Gui::selectColor(int color) {
	selectedColor = color;
	tool = Tool::paint;
}

void Gui::save() {
	saveState = SaveState::saving;
	edit([this] { saveColors(); });
}

void Gui::edit(std::function<void()> action) {
	std::lock_guard<std::mutex> guard(editsMutex);

	edits.push_back(std::move(action));
}

void Gui::endStroke() {
	if (!isPainting) {
		return;
	}

	isPainting = false;

	{
		std::lock_guard<std::mutex> guard(editsMutex);

		stroke.isActive = false;
	}

	edit([this] { blobber->createHistoryEntry(); });
}

const char* Gui::getColorName(int color) {
	return color < COLOR_COUNT ? blobber->getColor(Blobber::BlobColor(color))->name : nullptr;
}
