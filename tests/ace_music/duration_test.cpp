// The length ACE Music's auto_duration takes from the plan, without a model.
#include "duration.h"

#include "test_assert.h"

#include <iostream>
#include <utility>
#include <vector>

int main() {
    const std::vector<std::pair<std::string, std::string>> cases{
        // Kept as written, bounds included.
        {"184", "184"}, {"183.6", "183.6"}, {"184 ", "184 "}, {"10", "10"}, {"600", "600"},
        // The nearest bound.
        {"9.9", "10"}, {"0", "10"}, {"-5", "10"}, {"600.5", "600"}, {"3000", "600"},
        // No number.
        {"", "120"}, {"unknown", "120"}, {"3:20", "120"}, {"nan", "120"}, {"inf", "120"},
    };
    int failed = 0;
    for (const auto & [written, expected] : cases) {
        try {
            engine::test::require_eq(engine::models::ace_music::auto_duration(written), expected, "'" + written + "'");
        } catch (const std::exception & error) {
            ++failed;
            std::cout << "FAILED " << error.what() << "\n";
        }
    }
    return failed != 0;
}
