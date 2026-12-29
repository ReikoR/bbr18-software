#include "Util.h"
#include <iostream>
#include <chrono>
#include <new>
#include <thread>

long long Util::timerStartCount = 0;

static const std::align_val_t pageSize{4096};
//float Util::cameraCorrectionK = Config::cameraCorrectionK;
//float Util::cameraCorrectionZoom = Config::cameraCorrectionZoom;

static long long getNanoseconds() {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Util::sleep(int milliseconds) {
	std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

long long Util::timerStart() {
	timerStartCount = getNanoseconds();

	return timerStartCount;
}

// Returns milliseconds
double Util::timerEnd(long long startTime) {
	return (double)(getNanoseconds() - (startTime != -1 ? startTime : timerStartCount)) / 1000000.0;
}

unsigned char* Util::allocateAligned(std::size_t size) {
	return static_cast<unsigned char*>(::operator new(size, pageSize));
}

void Util::freeAligned(unsigned char* memory) {
	::operator delete(memory, pageSize);
}

const std::string Util::base64Chars =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789+/";

std::string Util::base64Encode(const unsigned char* data, unsigned int length) {
    std::string ret;
    int i = 0;
    int j = 0;
    unsigned char char_array_3[3];
    unsigned char char_array_4[4];

    while (length--) {
        char_array_3[i++] = *(data++);
        if (i == 3) {
            char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
            char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
            char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
            char_array_4[3] = char_array_3[2] & 0x3f;

            for(i = 0; (i <4) ; i++)
                ret += base64Chars[char_array_4[i]];
            i = 0;
        }
    }

    if (i) {
        for(j = i; j < 3; j++)
            char_array_3[j] = '\0';

        char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
        char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
        char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
        char_array_4[3] = char_array_3[2] & 0x3f;

        for (j = 0; (j < i + 1); j++)
            ret += base64Chars[char_array_4[j]];

        while((i++ < 3))
            ret += '=';

    }

    return ret;
}

double Util::millitime() {
	return (double)getNanoseconds() / 1000000000.0;
}

double Util::duration(double start) {
    return Util::millitime() - start;
}

float Util::signum(float value) {
    if (value > 0) return 1;
    if (value < 0) return -1;

    return 0;
}

float Util::limit(float num, float min, float max) {
    if (num < min) {
        num = min;
    } else if (num > max) {
        num = max;
    }

    return num;
}

int Util::strpos(const std::string &haystack, const std::string &needle) {
    int inputLength = haystack.length();
    int needleLength = needle.length();

    if (inputLength == 0 || needleLength == 0) {
        return -1;
    }

    for (int i = 0, j = 0; i < inputLength; j = 0, i++) {
        while (i + j < inputLength && j < needleLength && haystack[i + j] == needle[j]) {
            j++;
        }

        if (j == needleLength) {
            return i;
        }
    }

    return -1;
}
