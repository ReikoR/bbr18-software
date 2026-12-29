#include "stdafx.h"
#include <cstring>
#include <iostream>
#include "VisionManager.h"

int main(int argc, char* argv[]) {
    bool showGui = false;

    if (argc > 0) {
        std::cout << "! Parsing command line options" << std::endl;

        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "gui") == 0) {
                showGui = true;

                std::cout << "  > Showing the GUI" << std::endl;
            } else {
                std::cout << "  > Unknown command line option: " << argv[i] << std::endl;

                return 1;
            }
        }
    }

    auto* visionManager = new VisionManager();

    visionManager->showGui = showGui;

    visionManager->setup();

    visionManager->run();

    delete visionManager;
    visionManager = nullptr;
}

