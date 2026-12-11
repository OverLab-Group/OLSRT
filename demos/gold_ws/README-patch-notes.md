# `gold_ws` FastCGI path fix — historical v1.3.2 notes

> This page documents a specific older fix. It is useful context for the request path, but the exact code may have evolved. Confirm the current `main.c` and `router.c` before applying or relying on these notes.

The patch addressed PHP-FPM returning **“File not found”** for requests such as `/` and `/index.php`.

## Root causes recorded

1. **Relative `SCRIPT_FILENAME`.** The configured script root was `"public"`. PHP-FPM runs as a separate process with its own working directory, so the relative path could resolve somewhere other than the project’s `public/` directory.
2. **Directory path for the root request.** A request for `/` could produce a script path pointing at the `public/` directory rather than a PHP file.
3. **Query string included in the script path.** A request like `/index.php?foo=bar` could pass the query portion as part of `SCRIPT_FILENAME`, which is not the path PHP-FPM should execute.

## Changes described by the patch

### `main.c`

- Added a `make_abs_path()` helper that attempts `realpath()` and falls back to the current working directory plus the relative path.
- Converted the static root and script root to absolute paths before passing them to the router.
- Added a startup warning when the configured script root does not exist.

### `router.c`

- Removed the query string before constructing the script path.
- Rewrote the `/` route to `/index.php` for the FastCGI request.
- Updated the relevant comments to explain the path handling.

## Historical verification

The notes used this build/run flow:

```bash
cd demos/gold_ws
make clean && make
./gold_ws
```

The startup output was expected to show an absolute script-root path. The original test paths were:

```bash
curl -i http://localhost:8080/
curl -i http://localhost:8080/index.php
curl -i 'http://localhost:8080/index.php?foo=bar'
curl -i http://localhost:8080/style.css
```

All should return content rather than PHP-FPM’s `File not found` response if the same configuration issue is present and the PHP-FPM pool can read the script.

## If PHP-FPM still cannot find the script

Check the actual pool configuration under `/etc/php/*/fpm/pool.d/`:

- Confirm the pool’s listen address and port match `GOLD_WS_FPM_HOST` / `GOLD_WS_FPM_PORT`.
- Confirm the PHP-FPM user can read the script and traverse its parent directories.
- Check the pool logs while making a request; the server-side log usually reveals the path PHP-FPM attempted to open.

The right debugging target is the path PHP-FPM receives—not just the URL visible in the browser.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
