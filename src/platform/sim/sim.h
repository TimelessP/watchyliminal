// sim.h: simulator entry points (host builds only).

#pragma once

#include "core/battery.h"

namespace liminal {

int runGallery(const char *outDir);
int runScript(const char *outDir, const char *keys);

}  // namespace liminal
