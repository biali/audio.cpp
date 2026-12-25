#include "duration.h"

#include "engine/framework/runtime/errors.h"

#include <cmath>
#include <cstdlib>
#include <optional>

namespace engine::models::ace_music {

namespace {

std::optional<double> number(const std::string & written) {
    char * rest = nullptr;
    const double seconds = std::strtod(written.c_str(), &rest);
    if (rest == written.c_str() || !std::isfinite(seconds) ||
        std::string(rest).find_first_not_of(" \t\r") != std::string::npos)
        return std::nullopt;
    return seconds;
}

} // namespace

std::string auto_duration(const std::string & written) {
    const auto seconds = number(written);
    if (!seconds) return "120";
    if (*seconds < 10) return "10";
    if (*seconds > 600) return "600";
    return written;
}

double saved_duration(const std::string & written) {
    const auto seconds = number(written);
    if (!seconds || *seconds <= 0)
        throw runtime::InvalidRequestError("ACE Music saved song's plan has no usable duration: " + written);
    return *seconds;
}

} // namespace engine::models::ace_music
