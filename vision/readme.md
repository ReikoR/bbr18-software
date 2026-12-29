# Installing
Everything should be for Windows and 64-bit
* Install CLion
  * https://www.jetbrains.com/clion/
* Install Ximea API
  * https://www.ximea.com/support/wiki/apis/XIMEA_Windows_Software_Package
* Install node.js (for testing UDP)
  * https://nodejs.org/en/
* Install Intel OpenCL SDK
  * https://software.intel.com/en-us/intel-opencl

# Building
* Use the MinGW toolchain and CMake that are bundled with CLion
* The first time a build folder is used, SDL and Dear ImGui are downloaded to `downloads` and built, which takes a few minutes
* The build puts the DLLs that the exe needs (`xiapi64.dll` and `libwinpthread-1.dll`) next to it

# GUI
Start `bbr18_vision.exe gui` to see what the camera sees and to teach vision its colors
* Pick a color and paint over things of that color, in either of the pictures
* Mouse wheel zooms, the middle button or the Move tool moves the picture
* Right button erases, Ctrl + wheel changes the brush size
* Ctrl + Z is undo and Ctrl + S saves. The colors from before the session are kept in `colors_backup.dat`.
* Closing the window stops vision and asks what to do with unsaved colors
* When vision is stopped in another way, unsaved colors are written to `colors_unsaved.dat`

# Updating dependencies
* Compiler: update CLion
* SDL and Dear ImGui: change the version in the URL and the checksum in `CMakeLists.txt`
* Ximea API: replace the files in `xiApi` with the ones from `C:\XIMEA\API`
* JSON library: replace `lib/json.hpp` with a newer one from https://github.com/nlohmann/json/releases

# Based on
* https://github.com/kallaspriit/soccervision
  * https://github.com/zidik/soccervision
* https://github.com/lwd8cmd/pyXiQ
