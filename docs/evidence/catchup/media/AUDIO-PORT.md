<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Audio / media port to Ladybird 2026.51.1 (e73588885f) — design record

Refs #46. Rewrites `ladybird-audio-haiku.patch` for the rearchitected audio
stack and adds `package/build-media-deps.sh` for the media runtime
dependencies.

## What changed upstream between the old pin and e73588885f

- Audio moved out of `Libraries/LibMedia/Audio/` into `Libraries/LibAudio/`
  plus a separate `Services/AudioServer` process. Only the AudioServer opens an
  output device.
- The platform backend is no longer a `PlaybackStream` subclass selected in
  `LibMedia/CMakeLists.txt`. It is three free functions declared in
  `Services/AudioServer/PlatformAudio.h`
  (`create_platform_playback_stream`, `create_platform_record_stream`,
  `watch_platform_audio_devices`), compiled from one backend translation unit
  chosen in `Services/AudioServer/CMakeLists.txt`. `PlatformAudio.cpp` provides
  rejecting stubs for whichever of `AUDIOSERVER_PLAYBACK_BACKEND`,
  `AUDIOSERVER_CAPTURE_BACKEND`, `AUDIOSERVER_DEVICE_WATCH` the backend did not
  define.
- `Audio::PlaybackStream` (now in `LibAudio/PlaybackStream.h`) changed shape:
  - `AudioDataRequestCallback` gained a second argument,
    `MonotonicTime buffer_starts_playing_at`.
  - `resume()` now returns `ThreadedPromise<void>` (was `<AK::Duration>`); all
    four control calls return `<void>`.
  - `total_time_played()` was removed — timing is carried by the callback's
    `buffer_starts_playing_at` instead.
  - Two new virtuals: `name()` and `set_on_output_lost()`.
- Video decoding moved to `Services/VideoDecoderServer`; ffmpeg is now 9.1 and
  the codec glue lives in `Libraries/LibMediaCodecs`.

## Port decisions

### Playback — `PlaybackStreamHaiku` (`Services/AudioServer/`)
Carried the proven BSoundPlayer backend forward verbatim in its callback-safety
rules (see the README "Audio" section): the node runs for the stream's whole
life and zero-fills while suspended; no `Stop`/`SetVolume`/`Latency` on the
buffer callback; volume is software gain in the callback; control tasks are a
lock-skipping queue drained from the callback. Changes for the new interface:

- The data callback now receives `buffer_starts_playing_at`, computed as
  `MonotonicTime::now() + m_latency`, where `m_latency` is read once at
  construction from `BSoundPlayer::Latency()` (a media-server round trip that
  must not happen on the callback). This replaces the removed
  `total_time_played()`, so all of the old performance-clock bookkeeping
  (`PerformanceTime()`, `m_frames_written*`, `m_output_time`) is gone.
- All control promises are `ThreadedPromise<void>`; the task struct no longer
  needs a `Duration` promise variant.
- `name()` returns `"Haiku Media Kit"`. `set_on_output_lost()` is a no-op: the
  media_server owns the mixer output for the stream's life and never hands it
  away (the AudioUnit backend does the same).

### Device enumeration — `AudioDevicesHaiku.cpp`
`watch_platform_audio_devices` reports the single system-mixer output
(`haiku:output:default`) and no inputs, then returns — Haiku's mixer output
does not change under us. Defining `AUDIOSERVER_DEVICE_WATCH=1` replaces
`PlatformAudio.cpp`'s empty-list stub so the default-device path and
getUserMedia output enumeration work. Per-hardware-node enumeration via
`BMediaRoster` is a recorded future enhancement; playback never needs it (it
always targets the mixer).

### Recording — reported unsupported (with reason)
`AUDIOSERVER_CAPTURE_BACKEND` is left undefined, so `PlatformAudio.cpp`'s stub
rejects `create_platform_record_stream` with "Audio capture is not supported on
this platform", and no input devices are advertised. Rationale: nothing in
#46's "Done when" depends on capture; `BSoundRecorder` could back it later, but
it adds a second callback-safety surface (the record callback has the same
no-blocking constraints) and a capture-device enumeration path, which is more
than this playback-focused port should carry. Deferred deliberately, not missed.

### Configure still fails with no backend
The old port made a missing backend a hard `FATAL_ERROR` rather than a silent
null stream. Upstream's `audio.cmake` only warns and leaves
`LADYBIRD_AUDIO_BACKEND` undefined. The patch keeps the port's behaviour by
adding `elseif (HAIKU) set(... "HAIKU")` in `audio.cmake` and an `else()`
`FATAL_ERROR` in `Services/AudioServer/CMakeLists.txt`, so a platform that
reaches the backend block with no backend defined fails to configure instead of
building a browser that plays nothing.

### Video / ffmpeg 9.1
No Haiku-specific source change is needed for VideoDecoderServer to use ffmpeg
9.1: upstream `LibMediaCodecs` already targets 9.1 at this tag, and the DeBeOS
no-vcpkg build finds ffmpeg through pkg-config against the `ffmpeg9` hpkg this
port builds (libavcodec + libswresample). The only deliverable is the library
itself (Part A). This is re-verified in Part C against core's headless tree.

## Build verification status
- `git apply --check` of `ladybird-audio-haiku.patch` against e73588885f: PASS
  (see `apply-check.txt`).
- Compile/link and a real-screen playback test require core group's M2 headless
  tree (Part C) and are tracked there.
