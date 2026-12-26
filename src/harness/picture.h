// Turns what a failed check saw into pictures. PNG without compression, so no library is needed.
#pragma once
#include "backend/evidence.h"
#include <string>
#include <vector>

struct Image { uint32_t w = 0, h = 0; std::vector<uint8_t> rgb; };
struct FailurePictures { Image expected, actual, difference; bool compared = false; };   // compared: false if no single pixel was checked, so only actual exists
FailurePictures drawFailure(const Pictures&);
std::string png(const Image&);
std::string base64(const std::string&);
