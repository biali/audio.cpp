#include "duration.h"

#include <cmath>
#include <cstdlib>

namespace engine::models::ace_music {

std::string auto_duration(const std::string & written) {
    char * rest = nullptr;
    const double seconds = std::strtod(written.c_str(), &rest);
    const bool number = rest != written.c_str() && std::isfinite(seconds) &&
        std::string(rest).find_first_not_of(" \t\r") == std::string::npos;
    if (!number) return "120";
    if (seconds < 10) return "10";
    if (seconds > 600) return "600";
    return written;
}

} // namespace engine::models::ace_music
