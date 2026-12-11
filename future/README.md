# `future/` — design sketches, not runtime features

This directory is where OLSRT ideas can be explored without pretending they’re already part of the shipped runtime.

**Code and headers under `future/` are not built, installed, linked, or exercised by the current `ci/` suite unless a specific integration is added.** A filename, header stub, or placeholder implementation is not evidence that a feature works.

## What’s represented here

- **`future/cli/compiler/`** — sketches a multi-language compiler/transpiler direction (C, C++, Rust, Go, Java, JavaScript, Python, Ruby, PHP, Julia, Mojo, and others). The tree captures naming and organization ideas; it is not a working compiler.
- **`future/network/`** — sketches a broad protocol catalog, including BGP, OSPF, MPLS, QUIC, WebRTC, gRPC, and others. Many headers are placeholders; source stubs do not imply protocol support.
- **`future/utils/`** — ideas for utilities such as AI, board, GPU, and security components. They are not implemented as shipped runtime features.
- **`future/virtualization/`** — sketches abstractions around desktop, phone, IoT, server, and human-oriented environments. These are not implemented.
- **`future/olsrt_placeholder.c`** — keeps the directory represented in the repository.

For the runtime that is actually part of the build, look at `src/code/streams/` and `includes/code/streams/`. For the currently implemented networking tree, inspect `src/code/network/` and `includes/code/network/`; the documented current transports are TCP and UDP.

## When a sketch is ready to graduate

Don’t move an idea into the real tree just because its API looks tidy. It should have a concrete implementation path and evidence. At minimum:

1. Move the source and public header into the matching `src/code/<area>/` and `includes/code/<area>/` locations.
2. Define the API’s behavior, ownership, threading, and failure semantics.
3. Add focused tests under `tests/`.
4. Integrate it into the relevant build files and CI checks.
5. Add a demo when it helps users understand the feature.
6. Document the implementation and its limitations in `ARCHITECTURE.md`.
7. Update the roadmap and changelog only after the status genuinely changes.

Until that work is done, treat `future/` as design material. It is useful, but it is not a feature promise.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
