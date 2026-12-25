// The lengths ACE Music takes from a plan, for auto_duration and for a saved song, without a model.
#include "duration.h"

#include "engine/framework/runtime/errors.h"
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
    engine::test::require_eq(engine::models::ace_music::saved_duration("0.12"), 0.12, "a short saved song");
    engine::test::require_eq(engine::models::ace_music::saved_duration("184 "), 184.0, "a saved song");
    // "N/A" is what a plan without a duration line gives.
    for (const std::string written : {"N/A", "", "3:20", "nan", "inf", "0", "-5"}) {
        try {
            (void) engine::models::ace_music::saved_duration(written);
        } catch (const engine::runtime::InvalidRequestError & error) {
            if (std::string(error.what()).find("saved song") != std::string::npos) continue;
        } catch (const std::exception &) {
        }
        ++failed;
        std::cout << "FAILED a saved song of '" << written << "' seconds was not refused\n";
    }
    return failed != 0;
}
