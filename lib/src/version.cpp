#include <imglib/version.hpp>

#ifndef IMGLIB_VERSION
#define IMGLIB_VERSION "0.0.0"
#endif

namespace imglib {

const char* version() noexcept { return IMGLIB_VERSION; }

} // namespace imglib
