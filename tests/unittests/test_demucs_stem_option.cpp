// The request option stem: which of the separated sources are returned.

#include "engine/framework/runtime/errors.h"
#include "engine/models/demucs/session.h"

#include "test_assert.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using engine::models::demucs::requested_sources;
using engine::test::require;

namespace {

const std::vector<std::string> kSources = {"drums", "bass", "other", "vocals"};

void test_no_stem_returns_every_source() {
    require(requested_sources(kSources, {}) == std::vector<int>{0, 1, 2, 3}, "all four sources, in the model's order");
}

void test_one_stem_returns_only_that_source() {
    require(requested_sources(kSources, {{"stem", "vocals"}}) == std::vector<int>{3}, "only the vocals");
}

void test_an_unknown_stem_is_the_callers_error() {
    std::string message;
    try {
        (void) requested_sources(kSources, {{"stem", "piano"}});
    } catch (const engine::runtime::InvalidRequestError & error) {
        message = error.what();
    }
    require(message.find("piano") != std::string::npos && message.find("vocals") != std::string::npos,
        "the refusal names the stem and the ones there are: " + message);
}

}  // namespace

int main() {
    try {
        test_no_stem_returns_every_source();
        test_one_stem_returns_only_that_source();
        test_an_unknown_stem_is_the_callers_error();
    } catch (const std::exception & error) {
        std::cerr << "demucs_stem_option_test: " << error.what() << "\n";
        return 1;
    }
    std::cout << "demucs_stem_option_test: ok\n";
    return 0;
}
