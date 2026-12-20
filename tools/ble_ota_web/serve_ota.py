#!/usr/bin/env python3
"""Serve the Exlink Web Bluetooth OTA page on localhost with an available port."""
import argparse
import sys
import threading
import webbrowser
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

WEB_DIR = Path(__file__).resolve().parent
PORT_CANDIDATES = range(8000, 8011)


class LocalServer(ThreadingHTTPServer):
    allow_reuse_address = False
    daemon_threads = True


def make_server(requested_port: int) -> LocalServer:
    handler = partial(SimpleHTTPRequestHandler, directory=str(WEB_DIR))
    ports = [requested_port] if requested_port else PORT_CANDIDATES
    last_error = None
    for port in ports:
        try:
            return LocalServer(("127.0.0.1", port), handler)
        except OSError as exc:
            last_error = exc
    raise SystemExit(f"无法监听端口 {ports[0]}..{ports[-1]}: {last_error}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Exlink Web OTA local server")
    parser.add_argument("--port", type=int, default=0, help="指定端口；默认从 8000 起自动选择空闲端口")
    parser.add_argument("--no-browser", action="store_true", help="只启动服务，不打开浏览器")
    args = parser.parse_args()

    server = make_server(args.port)
    url = f"http://localhost:{server.server_address[1]}/"
    print(f"Exlink Web OTA: {url}")
    print("请使用 Chrome 或 Edge 打开；按 Ctrl+C 停止服务。")
    if not args.no_browser:
        threading.Timer(0.3, webbrowser.open, args=(url,)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n服务已停止。")
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
