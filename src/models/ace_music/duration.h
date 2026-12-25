#pragma once

#include <string>

namespace engine::models::ace_music {

// What the plan's duration line should hold when the song's length is left to the language model. Its own text is
// kept from 10 to 600 seconds. Outside that it becomes the nearest bound, and 120 when there is no number.
std::string auto_duration(const std::string & written);

// The seconds in a saved song's duration line. Throws runtime::InvalidRequestError when it holds no positive number.
double saved_duration(const std::string & written);

} // namespace engine::models::ace_music
