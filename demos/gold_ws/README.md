# `gold_ws` — a server-shaped OLSRT demo

`gold_ws` is the larger HTTP/1.1 example in the OLSRT demo tree. It brings several runtime pieces together in one workload: TCP accept, request handling, actor-based dispatch, static file serving, and a FastCGI bridge to PHP-FPM.

The name “Gold” means this demo is intended to go beyond a tiny hello-world example. It does **not** mean the server is hardened, audited, or suitable for exposing directly to the public internet. It is a learning and integration example; read its limitations before deploying it anywhere.

## What it does

- Listens on `0.0.0.0:8080` by default.
- Accepts TCP connections using `ol_tcp_socket_accept`.
- Creates an actor for each HTTP request using `ol_actor_create` and `ol_actor_ask`.
- Parses a subset of HTTP/1.1 using the small parser in this directory.
- Routes requests to static-file handling or PHP-FPM.
- Sends `.php` requests to PHP-FPM over FastCGI, by default at `127.0.0.1:9000`.
- Serves static content from `public/`.
- Closes the connection after the response (`Connection: close`).

The purpose is to demonstrate an end-to-end server-shaped workload built on OLSRT components. It is not a replacement for nginx, Apache, or a hardened application server.

## Source layout

```text
gold_ws/
├── main.c                 # entry point, listener, accept loop
├── http.h / http.c        # HTTP parser and response builder
├── router.h / router.c    # URL routing and handler dispatch
├── static.h / static.c    # static-file serving from public/
├── fpm.h / fpm.c          # FastCGI client for PHP-FPM
├── public/
│   ├── index.php          # example landing page
│   ├── style.css
│   └── favicon.ico        # optional asset
├── Makefile
└── README.md
```

## Build

Build OLSRT first from the repository root:

```bash
make TARGET=linux ARCH=x86_64
```

Then build the server:

```bash
cd demos/gold_ws
make
```

The demo Makefile links against the Linux x86_64 artifact at `../../bin/linux/x86_64/libolsrt.so`. If you built OLSRT for a different target or architecture, review the Makefile paths rather than assuming they’ll line up automatically.

## Run it locally

For PHP pages, PHP-FPM needs to be running. On Debian or Ubuntu, the package and service name depend on the PHP version installed:

```bash
sudo apt install php-fpm
sudo service php8.2-fpm start
```

The default pool configuration commonly listens on `127.0.0.1:9000`; verify your actual configuration:

```bash
ss -tlnp | grep :9000
```

Start the demo:

```bash
cd demos/gold_ws
./gold_ws
```

Try a few paths from another terminal:

```bash
curl -i http://localhost:8080/
curl -i http://localhost:8080/style.css
curl -i http://localhost:8080/index.php
curl -i http://localhost:8080/missing
```

If PHP-FPM is not configured or running, static paths may still work while PHP paths fail. Diagnose the FastCGI connection separately from the OLSRT actor flow.

## Configuration

The server reads these environment variables at startup:

| Variable | Default | Meaning |
|---|---|---|
| `GOLD_WS_PORT` | `8080` | TCP listen port |
| `GOLD_WS_ROOT` | `public` | Static-file root |
| `GOLD_WS_FPM_HOST` | `127.0.0.1` | PHP-FPM host |
| `GOLD_WS_FPM_PORT` | `9000` | PHP-FPM port |
| `GOLD_WS_WORKERS` | `4` | Parallel pool size for actor driver threads |

Check the source if you need to know how invalid values are handled. Do not assume that a variable is validated just because it appears in this table.

## Request path at a glance

```text
listener / accept loop
        |
        | accept client connection
        v
worker handles client request bytes
        |
        | create actor + ask envelope
        v
per-request actor
  - parse HTTP request
  - route URL
  - static path -> file handler
  - PHP path    -> FastCGI / PHP-FPM
  - missing     -> 404 response
        |
        | promise reply
        v
worker writes response and closes client fd
```

The actor’s mailbox, request-associated arena, and reply path are scoped around the request in the intended flow. That makes the example useful for examining actor lifecycle and request dispatch. Confirm the current implementation before relying on a particular teardown guarantee under load.

## Current limitations

- **HTTP/1.1 subset.** No full protocol implementation; no HTTP/2 or HTTP/3.
- **Connection close per response.** Keep-alive is not implemented in this example.
- **No TLS.** A TLS-terminating reverse proxy would be required for HTTPS.
- **FastCGI connection behavior is simple.** PHP-FPM is contacted per request; this is not a pooled FastCGI client.
- **Not hardened for untrusted traffic.** Request parsing, path handling, resource limits, and error handling need a security review before deployment.
- **Not a benchmark by itself.** Use `demos/bench/` for controlled comparisons, and keep its fairness caveats.

## License

See the repository root `LICENSE`. The demo’s source headers and license metadata are the authority for the exact terms.

---

<p align="center">
  <a href="https://github.com/OverLab-Group/OLSRT"><img src="https://img.shields.io/badge/Made%20by-OverLab%20Group-6f42c1?style=for-the-badge" alt="Made by OverLab Group"></a>
</p>
