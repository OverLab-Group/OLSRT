# `future/` — aspirational designs, NOT shipped code

Everything under this directory is **a sketch of where OLSRT could
go**, not a description of what OLSRT is today.

**None of this code is built, installed, linked, or exercised by
`ci/`.** It exists to capture design intent for future work.

Concretely:

- `future/cli/compiler/` sketches a multi-language transpiler
  (C, C++, Rust, Go, Java, JS, Python, Ruby, PHP, Julia, Mojo, ...).
  Only the naming convention and one file per language exist; there
  is no working compiler.
- `future/network/` sketches headers for ~70 network protocols
  (BGP, OSPF, MPLS, QUIC, WebRTC, gRPC, ...). The headers are
  placeholders; `future/network/src/` contains empty stubs.
- `future/utils/` sketches utilities (AI, board, GPU, security,
  ...). None of them are implemented.
- `future/virtualization/` sketches platform abstractions
  (desktop, phone, IoT, server, human). None of them are
  implemented.
- `future/olsrt_placeholder.c` is a placeholder to keep the
  directory tracked.

If you are looking for the **shipped** runtime, see
`src/code/streams/` and `includes/code/streams/`. If you are looking
for the **shipped** networking layer, see `src/code/network/` and
`includes/code/network/` (currently TCP and UDP).

## Graduating a sketch into the real tree

When a sketch here graduates to a real module, it must:

1. move to `src/code/<area>/` and `includes/code/<area>/`;
2. get a test under `tests/`;
3. be added to the build (`CMakeLists.txt`, `demos/Makefile`, the
   relevant `ci/` tool);
4. be documented in `ARCHITECTURE.md`.

Until then, treat `future/` as documentation, not source.
