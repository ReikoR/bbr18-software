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
* The build puts the DLLs that the exe needs (`xiapi64.dll` and `libwinpthread-1.dll`) next to it

# Updating dependencies
* Compiler: update CLion
* Ximea API: replace the files in `xiApi` with the ones from `C:\XIMEA\API`
* JSON library: replace `lib/json.hpp` with a newer one from https://github.com/nlohmann/json/releases

# Based on
* https://github.com/kallaspriit/soccervision
  * https://github.com/zidik/soccervision
* https://github.com/lwd8cmd/pyXiQ
