#pragma once
#include "divers.hpp"
#include <raylib.h>
#include <string>

namespace ml {
void drawDiverPreview(Diver diver, Rectangle screenPixels, float seconds, const std::string& assetRoot="assets",
                      bool alternate=false);
void releaseDiverPreview();
}
