<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Request to `core`: add EGL 1.5 fence-sync to the DeBeOS angle-shim (#45 Phase 2)

`Services/Compositor` (`ladybird-gpu`) does not compile against the DeBeOS
angle-shim at `2026.51.1`, which blocks the headless render path (headless-shot
requires `ladybird-gpu`). Core M2 did not build Compositor, so this was not caught.

File (core-owned, `DEBEOS_ANGLE_SHIM_DIR` in `Meta/CMake/check_for_dependencies.cmake`):
`angle-shim/include/EGL/egl.h` — currently an EGL 1.4 stub.

Break:

```
Services/Compositor/OpenGLContext.cpp:126:5: error: unknown type name 'EGLSync'
Services/Compositor/OpenGLContext.cpp:126:33: error: use of undeclared identifier 'EGL_NO_SYNC'
```

`OpenGLContext.cpp:126` has an unconditional member `EGLSync upload_copy_fence { EGL_NO_SYNC };`.
The `eglCreateSync`/`eglClientWaitSync`/`eglDestroySync` uses (lines ~1121-1136) are
behind `#ifdef ENABLE_WEBGL` (OFF on DeBeOS), so the type + null constant are the
minimum needed; declaring the entry points too is harmless and future-proofs a WebGL build.

Add to the shim `egl.h`, inside the `extern "C"` block (verified to build Compositor
on the box — `ladybird-gpu` linked and rendered):

```c
// EGL 1.5 fence sync (Services/Compositor/OpenGLContext.cpp). no-device stub.
typedef void* EGLSync;
typedef uint64_t EGLTime;
#define EGL_NO_SYNC ((EGLSync)0)
#define EGL_SYNC_FENCE 0x30F9
#define EGL_FOREVER 0xFFFFFFFFFFFFFFFFull
EGLAPI EGLSync EGLAPIENTRY eglCreateSync(EGLDisplay dpy, EGLenum type, EGLAttrib const* attrib_list);
EGLAPI EGLint EGLAPIENTRY eglClientWaitSync(EGLDisplay dpy, EGLSync sync, EGLint flags, EGLTime timeout);
EGLAPI EGLBoolean EGLAPIENTRY eglDestroySync(EGLDisplay dpy, EGLSync sync);
```

If `ENABLE_WEBGL` is ever turned on for Haiku, add matching no-device definitions to
`gles_null_backend.cpp` (`eglCreateSync` -> `EGL_NO_SYNC`, waits return immediately,
destroy returns `EGL_TRUE`).

The exact fixed header used in Phase 2 is staged at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/processes/phase2-evidence/egl-shim-fixed.h`.

Also: add `Compositor` (`ladybird-gpu`) to the headless build/target set so this is
covered by the core build, and ship `ladybird-gpu` in the package (see the
build-package.sh request).
