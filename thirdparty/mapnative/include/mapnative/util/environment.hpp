#pragma once

#include <cstdlib>

// An explicitly set MapNative option (even an empty value) overrides the old spelling.
#define MAPNATIVE_ENV_KEY(option) \
    (std::getenv("MAPNATIVE_" #option) ? "MAPNATIVE_" #option : "MAPBOX_" #option)
