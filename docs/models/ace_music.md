# ACE Music V1 Flash

[ACE Music](https://acemusic.ai) V1 Flash generates songs from a description and
optional lyrics. The native implementation combines a looped language model,
two text encoders, a diffusion transformer and a stereo waveform decoder.

## Quick Start

```bash
build/debug/bin/audiocpp_cli --task gen --family ace_music \
  --model ace-music-v1-flash-q8_0.gguf --backend cuda --threads 8 \
  --text "An instrumental piano trio with upright bass and brushed drums." \
  --request-option duration_sec=30 --seed 42 --out music.wav --log
```

For vocals, supply lyrics with `--request-option 'lyrics=...'`. Section labels
such as `[Verse]` and `[Chorus]` may be included.

## Render with YuE2

The [offline pipeline](../../assets/pipeline/ace_music_yue2.json) uses ACE Music
to compose a song and [YuE2](yue2.md) to render it. Both stages receive the
same caption and lyrics. Use absolute model paths.

```bash
build/debug/bin/audiocpp_cli --pipeline assets/pipeline/ace_music_yue2.json \
  --workflow-input ace_model=/models/ace-music-v1-flash-q4_0.gguf \
  --workflow-input yue2_model=/models/Yue2-3B-GGUF \
  --workflow-input 'caption=Acoustic folk pop, female vocals and guitar' \
  --workflow-input 'lyrics=[Verse]
Morning light across the water
We follow the river home' \
  --workflow-input duration_sec=30 --workflow-input seed=42 \
  --backend cuda --out-dir song --log
```

ACE writes `song/compose/semantic.json` and skips audio rendering. YuE2
writes `song/render/render.wav`. The JSON contains 25 codec indices per
second in `[0, 32768)`, without vocabulary offsets or stop tokens.
In the WebUI, open **Score and semantic codes**. Choose **ABC score only** to
download a new score without rendering audio. Load the saved ABC, edit it, and
switch back to **Audio** to render with the supplied score. Keep the original
caption, lyrics, duration and seed to reuse the same plan. For the CLI, use
`--request-option stop_after=abc --out-dir song`, then replace those options
with `--request-option abc_file=song/score.abc`. Supply plain notation without
`<abc>` tags. A supplied score overrides `generate_score` and cannot be used
with `stop_after=abc`.

For a standalone export, use `--request-option stop_after=semantic --out-dir song`.

## Rewrite a section

`save_song` keeps what a later edit needs next to the audio: `<prefix>.plan`,
`.tokens`, `.latents` and `.samples`. The folder must exist. Use a new prefix for
every save: the files are written one after the other, so overwriting a song and
being interrupted can leave a mix of two songs. Then `edit_song` writes one
section of that song again. Supply the original caption, with the lyrics changed
as you like.

```bash
build/debug/bin/audiocpp_cli --task gen --family ace_music \
  --model ace-music-v1-flash-q8_0.gguf --backend cuda \
  --text "Acoustic folk pop, female vocals and guitar" \
  --request-option 'lyrics=[Verse]
Morning light across the water
We follow the river home' \
  --request-option edit_song=songs/river --request-option section_start=12.4 \
  --request-option section_end=18 --request-option next_line=3 \
  --request-option save_song=songs/river-2 --seed 7 --out river-2.wav
```

Up to 16 music frames (640 ms) on each side of the section are rendered again
and blended in. All other samples stay exactly the same. Set `next_line` to the
line of the lyrics that the kept music after the section starts with. Every
line counts, including blank lines and section labels. The model then reads the
music after the section too, so the new part leads into it. A section cannot
start at the very beginning of the song. Editing is offline only and does not
support batching.

An edit keeps the song's length and returns audio only. It ignores `duration_sec`,
`stop_after`, `export_semantic`, `generate_score`, `abc`, `abc_file`,
`stream_chunk_policy` and `stream_frames_per_event`.

## Progress

While the server makes a song, [`GET /v1/tasks/progress`](../../app/server/api.md#get-v1tasksprogress)
returns the stage and how far it is. `done` never goes down within a stage.

| Stage | `done` and `total` |
|---|---|
| `plan` | Both `0`: the length of the plan is not known. Includes the ABC score and the text encoding. |
| `music` | Music tokens, 25 per second of the requested or planned duration. The song can end earlier. |
| `sound` | Diffusion steps over all render windows, including the decoding of every window but the last. |
| `decode` | Music frames (25 per second) of the last window. |

With `ace_music.stage_release=true` the stages come once and in this order.
Otherwise windows are rendered while tokens are still being generated, so the
stage of a song longer than one window goes back and forth between `music` and
`sound`, and the `sound` total is an estimate until the last token.

An edit has no `plan` stage. Its `music` total is the number of tokens in the
section. When the model ends the song inside the section and part of it is
written again, `done` waits at its highest value until the section has grown past
it. A batch counts the tokens and steps of all songs that are generated together,
and goes through the stages again for the next group.

## Offline batching

**Native offline batching is experimental.**

Send multiple songs to an offline ACE Music session with `POST /v1/tasks/batch`.
Use the configured server model ID in `model`.

```json
{
  "model": "ace",
  "requests": [
    {"text": "Acoustic folk duet", "options": {"lyrics": "We follow the river home", "duration_sec": 30, "seed": 7}},
    {"text": "Instrumental jazz trio", "options": {"duration_sec": 30, "seed": 42}}
  ]
}
```

Songs with the same `loop_depth` share a music-token generation graph in groups
of up to four. Planning, text encoding and rendering run per song. Group songs
of similar length for best throughput. Each result carries its original request
index. A fixed seed can produce different music at different batch sizes.

## Model

| Field | Value |
|---|---|
| Family | `ace_music` |
| Task | `gen` |
| Modes | `offline`, `streaming` |
| Output | 48 kHz stereo |
| Packages | Self-contained F16, Q8_0 (default) and Q4_0 GGUFs |
| Downloads and demos | [ACE-Music-V1-Flash-GGUF](https://huggingface.co/audio-cpp/ACE-Music-V1-Flash-GGUF) |

Q4_0 reduces weight memory. Q8_0 remains the recommended package for lyric
coverage; in the matched English sample, ASR recovered six of eight supplied
lines from Q4_0 and all eight from Q8_0.

## Common Options (use directly)

| Option | Values | Default | Meaning |
|---|---|---|---|
| `--text` | text | required | Description of the music. |
| `--seed` | integer, 0–4294967295 | `42` | Sampling seed. |
| `--mode` | `offline`, `streaming` | `offline` | Incremental audio output in streaming mode. |

## Request Options (use with `--request-option`)

| Option | Values | Default | Meaning |
|---|---|---|---|
| `lyrics` | text | empty | Lyrics; empty selects instrumental generation. |
| `stop_after` | `abc`, `semantic`, `audio` | `audio` | Generate a new ABC score or export codes (offline only), or render the song. |
| `export_semantic` | bool | `false` | Include `semantic.json` alongside the audio. |
| `duration_sec` | float, 0.08–600 | `30` | Requested duration. Generation can end earlier. |
| `auto_duration` | bool | `false` | Keep the length the model plans for the song, held between 10 and 600 seconds. Offline only. Cannot be combined with `duration_sec` or `edit_song`. |
| `language` | language code, `auto` | `auto` | Lyric language; automatic selection uses the plan and packaged language classifier. |
| `num_inference_steps` | positive integer | `15` | Diffusion solver intervals. |
| `sampler_mode` | `ab3`, `euler` | `ab3` | Diffusion integration method. |
| `loop_depth` | `1`, `2`, `3` | `2` | Visits to the shared language-model core. |
| `stream_chunk_policy` | `fixed`, `grow` | `fixed` | Streaming only. Use `grow` to receive the first audio sooner. |
| `stream_frames_per_event` | integer, 32–768 | `768` | Streaming render window in music frames, including overlap. One frame is 40 ms. |
| `save_song` | path prefix | unset | Save the song's plan, tokens, latents and samples for `edit_song`, under a new prefix in an existing folder. With `edit_song`, saves the new state. |
| `edit_song` | path prefix | unset | Write a section of a saved song again. Offline only. |
| `section_start`, `section_end` | float, seconds | unset | The section. Required with `edit_song`. |
| `next_line` | integer | `0` | Line of `lyrics`, counted from 1, that the kept music after the section starts with. `0` means unknown. |
| `generate_score` | bool | `false` | Generate an ABC score before music tokens and return it as `score.abc`. |
| `abc` | string | unset | Supply ABC notation instead of generating a score. |
| `abc_file` | path | unset | Read ABC from a local file instead of inline `abc`. |

## Session Options (use with `--session-option`)

| Option | Values | Default | Meaning |
|---|---|---|---|
| `ace_music.llm_weight_type` | `native`, `f32`, `f16`, `bf16`, `q8_0` | `native` | Language-model matrix and embedding storage. |
| `ace_music.dit_weight_type` | `native`, `f32`, `f16`, `bf16`, `q8_0` | `native` | Diffusion transformer matrix storage. |
| `ace_music.text_encoder_weight_type` | `native`, `f32`, `f16`, `bf16`, `q8_0` | `native` | Caption and lyric encoder storage, independently of the LLM and DiT. |
| `ace_music.vae_weight_type` | `native`, `f16`, `f32` | `native` | Waveform decoder matrix and convolution storage. F32 requires `ace_music.exec_plan.vae.impl=ggml`; cuDNN and ANE require FP16. |
| `ace_music.mem_saver` | bool | `false` | **Deprecated.** Use `ace_music.mem_saver_level` instead. `true` selects level 1 and `false` selects level 0. |
| `ace_music.mem_saver_level` | integer | `0` | Level 1 and above use CPU text encoding and cap VAE tiles at 64 frames. Level 2 and above also enable stage release offline. |
| `ace_music.stage_release` | bool | `false` unless offline at level 2 or higher | Release LM weights and graph buffers before rendering. Incompatible with streaming and `ace_music.pipeline_overlap=true`. |
| `ace_music.kv_cache_alignment` | integer, 1–24576 | `256` on CUDA, HIP and Vulkan, `64` on Metal, `1` elsewhere | Aligns AR KV capacity in tokens for grouped flash attention. Set `1` to disable padding. Padding can change generated tokens and must fit the context. |
| `ace_music.perf_mode` | `off`, `cuda_perf` | `off` | **Despite its name, `cuda_perf` can also improve performance on other backends.** It enables packed projections and, for offline generation without stage release, pipeline overlap. Explicit session options override either setting. |
| `ace_music.packed_projections` | bool | `false` | Pack language-model feed-forward and Gated DeltaNet input projections at load time. Can change generated tokens. |
| `ace_music.pipeline_overlap` | bool | `false` | Generate music tokens while rendering the previous window on a worker thread. Requires offline inference. |
| `ace_music.vae_implicit_gemm` | bool | `true` | Enables implicit GEMM for the GGML decoder on Vulkan, on CUDA/HIP with FP32 inputs and FP16 weights, and on Metal with FP32 inputs and input channels divisible by 32. Set `false` to use tiled im2col. `ace_music.vae_direct_output_conv` takes precedence for the final layer. |
| `ace_music.vae_direct_output_conv` | bool | `false` | Uses direct convolution for the final 7×7 layer only. Requires CUDA and `ace_music.exec_plan.vae.impl=ggml`. |
| `ace_music.vae_tile_frames` | integer, 33–128 | `128` | Decoder tile length including its 32-frame overlap. Smaller tiles reduce memory and repeat more context computation. Capped at 64 at level 1 or higher. |
| `ace_music.exec_plan` | JSON | `{}` | `text_encoder.backend` selects CPU or the model backend; `text_encoder.impl` is `ggml`. `text_embedding.backend` defaults to `cpu` on CUDA/HIP and follows the text encoder elsewhere. `vae.impl` is `ggml`, `cudnn`, or `ane`. |

> [!NOTE]
> Prefer the `ace_music.` prefix. Unprefixed session keys also work. Use only one spelling per option.
>
> The legacy names on the left still work. Prefer the names on the right for new configurations.
>
> - `decoder_tile_frames` → `ace_music.vae_tile_frames`
> - `decoder_implicit_gemm` → `ace_music.vae_implicit_gemm`
> - `decoder_direct_output_conv` → `ace_music.vae_direct_output_conv`
> - `exec_plan.decoder.impl` → `ace_music.exec_plan.vae.impl`

Weight controls do not change activation or accumulation precision. Biases, normalization
and other control tensors keep their existing loading rules. Expanding a quantized or
FP16 package to F32 does not restore precision lost during conversion.

For example, keep the LLM and DiT at package precision and use F32 VAE weights:

```bash
--session-option ace_music.llm_weight_type=native \
--session-option ace_music.dit_weight_type=native \
--session-option ace_music.vae_weight_type=f32 \
--session-option 'ace_music.exec_plan={"vae":{"impl":"ggml"}}'
```

On CUDA and HIP, the GGML decoder uses implicit GEMM for FP16 weights by default. The prompt and lyrics embedding tables default to CPU memory while the encoder layers stay on the GPU. To keep the tables on the GPU as well, use the following option on CUDA or replace `cuda` with `hip` on HIP.

```bash
--session-option 'ace_music.exec_plan={"text_embedding":{"backend":"cuda"}}'
```

Use `--session-option ace_music.mem_saver_level=1` for moderate VRAM savings.
Values below 1 leave the defaults unchanged.
Do not set both `ace_music.mem_saver_level` and the deprecated Boolean `ace_music.mem_saver`,
even when one is explicitly set to its default.

For the lowest offline VRAM usage, use `--session-option ace_music.mem_saver_level=2`.
Streaming uses the same settings for all levels above 0.

With stage release, the LM generates all music tokens before rendering begins.
This lowers peak VRAM at the cost of later first audio and weight transfers
between requests. Set `--session-option ace_music.stage_release=false` to keep the LM
resident while using the other memory savings. Streaming keeps the LM resident
automatically. Explicit `ace_music.pipeline_overlap=true` overrides automatic stage release.
Explicitly enabling both options is an error. The preset `cuda_perf` skips
pipeline overlap when stage release is active.

CUDA selects the cuDNN decoder when built with
`GGML_CUDA_CUDNN_CONV2D=ON`. Other builds use GGML. Explicit cuDNN selection
requires a CUDA backend and a build with cuDNN support.

Leave `ace_music.vae_direct_output_conv=false` when using implicit GEMM. In a 300-second
Q8_0 song test with lyrics on an RTX 5090, enabling direct output increased mean
session time from 50.83 s to 51.58 s (+1.48%). With `ace_music.vae_implicit_gemm=false`,
direct output can still speed up the final layer compared with im2col.

On Apple Silicon with ANE support enabled, select the experimental FP16 ANE
decoder explicitly while running the model on Metal:

```bash
--session-option 'ace_music.exec_plan={"vae":{"impl":"ane"}}'
```

The first decode for a tile shape compiles the ANE programs. Later tiles of
the same shape reuse them. Inverse STFT still runs on CPU.

## LM LoRA

Set `--session-option ace_music.lora=/path/to/hoppouai-flash-lm-lora.safetensors` and optionally
`--session-option ace_music.lora_scale=0.7`. Studio provides the same settings under **LoRA adapter**.
Reload the model to apply changes. Strength defaults to 1 and zero disables the adapter.

The adapter merges into the language model at load time. For the HoppouAI adapter, prefix the music
description with `hoppouai,` to use its published trigger. See the [adapter model card](https://huggingface.co/HoppouAI/ACE-Music-v1-Flash-LM-HoppouAI-LoRA).

## Streaming

**The `grow` streaming policy is experimental.** The default is `fixed`.

Streaming renders overlapping latent windows while music tokens are generated.
Audio is emitted once enough context is available; it does not start on the
first music token. The CLI saves the completed result to `--out`. Server
streaming consumers receive audio packets during generation.

By default, the first render waits for 768 music tokens or the end of the song.
Set `--request-option stream_frames_per_event=128` to use a smaller window.
The overlap is half the window rounded down, capped at 256 frames. A render
can emit multiple audio packets.

With `--mode streaming --request-option stream_chunk_policy=grow`, rendering
starts at 32 tokens and holds back 16 for crossfading. The first packet contains
640 ms of audio for a song longer than 32 tokens. The window doubles up to
`stream_frames_per_event`. With the default size, subsequent renders start at
64, 128, 256, 512 and 768 total tokens, then every 512 tokens. The extra
renders increase generation time and can change the sound for the same seed.

The optional upstream speculative drafter is not used.

## License

The weights use the [ACE Music V1 Flash Community License
Agreement](https://huggingface.co/ACE-Music/ACE-Music-V1-Flash/blob/main/LICENSE),
including attribution and commercial/service conditions. It is separate from
the Apache-2.0 source-code license. Products using the model must follow its
[ACE Music](https://acemusic.ai) attribution requirements.
