# Installing
Vision works on 64-bit Windows and Linux

## Windows
* Install CLion
  * https://www.jetbrains.com/clion/
* Install Ximea API
  * https://www.ximea.com/support/wiki/apis/XIMEA_Windows_Software_Package
* Install node.js (for testing UDP)
  * https://nodejs.org/en/
* Install Intel OpenCL SDK
  * https://software.intel.com/en-us/intel-opencl

## Linux
Use Ubuntu 24.04 on the robot's computer, vision was tested there with 24.04.5. Older versions have a CMake older than the needed 3.28. Newer versions have moved the OpenCL driver for its graphics processor (Intel UHD Graphics 620) to another package: replace `intel-opencl-icd` with `intel-opencl-icd-legacy` there.
* Install the compiler, OpenCL for Intel graphics and the parts that SDL needs to open a window
```
sudo apt install build-essential cmake pkg-config ocl-icd-opencl-dev intel-opencl-icd \
    libgl1-mesa-dev libegl1-mesa-dev libx11-dev libxext-dev libxcursor-dev libxfixes-dev libxi-dev \
    libxrandr-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev libdecor-0-dev
```
* Install Ximea API by running `./install` in the unpacked package
  * https://www.ximea.com/support/wiki/apis/XIMEA_Linux_Software_Package
* Allow your user to use the camera and the graphics processor, then log out and in again
```
sudo gpasswd -a $USER plugdev
sudo gpasswd -a $USER render
```
* Remove the limit of USB memory now and at every start of the computer. With the limit, starting the camera fails with error 13.
  * https://www.ximea.com/support/wiki/apis/Linux_USB30_Support
  * The same page tells how to give the camera real-time priority. Without that, it prints a warning and uses normal priority.
```
echo "w /sys/module/usbcore/parameters/usbfs_memory_mb - - - - 0" | sudo tee /etc/tmpfiles.d/ximea.conf
sudo systemd-tmpfiles --create /etc/tmpfiles.d/ximea.conf
```

# Building
The first time a build folder is used, SDL and Dear ImGui are downloaded to `downloads` and built, which takes a few minutes

On Windows, use the MinGW toolchain and CMake that are bundled with CLion. The build puts the DLLs that the exe needs (`xiapi64.dll` and `libwinpthread-1.dll`) next to it.

On Linux, use CLion or run this in the `vision` folder. The runner expects vision in `cmake-build-release`.
```
cmake -DCMAKE_BUILD_TYPE=Release -B cmake-build-release
cmake --build cmake-build-release -j 4
```

# GUI
Start `bbr18_vision.exe gui` (`./bbr18_vision gui` on Linux) in the build folder to see what the camera sees and to teach vision its colors
* Pick a color and paint over things of that color, in either of the pictures
* Mouse wheel zooms, the middle button or the Move tool moves the picture
* Right button erases, Ctrl + wheel changes the brush size
* Ctrl + Z is undo and Ctrl + S saves. The colors from before the session are kept in `colors_backup.dat`.
* Closing the window stops vision and asks what to do with unsaved colors
* When vision is stopped in another way, unsaved colors are written to `colors_unsaved.dat`

# Updating dependencies
* Compiler: update CLion, on Linux it comes from the system
* SDL and Dear ImGui: change the version in the URL and the checksum in `CMakeLists.txt`
* Ximea API: replace the files in `xiApi` with the ones from `C:\XIMEA\API`. Linux uses the installed API instead.
* JSON library: replace `lib/json.hpp` with a newer one from https://github.com/nlohmann/json/releases

# Based on
* https://github.com/kallaspriit/soccervision
  * https://github.com/zidik/soccervision
* https://github.com/lwd8cmd/pyXiQ
