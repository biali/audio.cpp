#pragma once

#include "engine/models/ace_music/denoiser.h"

namespace engine::models::ace_music {

struct RenderRequest {
    std::vector<int32_t> music_tokens;
    std::vector<float> reference;
    // The kept latents after the generated part; their first tail_redo rows are generated too and blended.
    std::vector<float> tail;
    uint64_t seed = 42;
    int64_t steps = 15;
    int64_t redo = 0;
    int64_t tail_redo = 0;
    bool full_context = false;
    std::string solver = "ab3";
    // Where this window's steps lie in the progress of the whole request. By default they are all of it.
    int64_t steps_before = 0;
    int64_t steps_total = 0;
};

std::vector<float> render_latents(Denoiser & denoiser, const TextConditioning & text,
                                 const std::vector<float> & silence, const RenderRequest & request);

} // namespace engine::models::ace_music
