#!/usr/bin/env python3
"""Run both native resident slots against an actual loopback llama-server."""

import argparse
from contextlib import ExitStack
import json
import os
from pathlib import Path
import secrets
import socket
import struct
import subprocess
import threading
import time
import urllib.error
import urllib.request
import zlib

import v6_provider_bridge as v6


def local_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def wait_for_model(process, health):
    while process.poll() is None:
        try:
            with urllib.request.urlopen(health, timeout=0.25) as response:
                if response.status == 200:
                    return
        except (urllib.error.URLError, TimeoutError):
            pass
        if time.monotonic() >= process.start_deadline:
            raise RuntimeError("local model startup deadline")
        time.sleep(0.1)
    raise RuntimeError("local model exited during startup")


def stop_process(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(3)


def reading_args(books, slug, page):
    if books is None:
        return []
    revision, _, _ = books.entries[slug]
    root = books.ROOT + slug + "/"
    index = books.zip.read(root + "index.lwt")
    start, _, end = struct.unpack_from("<III", index, 16 + page * 12)
    with books.zip.open(root + "original.txt") as f:
        f.seek(start)
        crc = zlib.crc32(f.read(end - start))
    evidence = v6.Evidence(42, revision, page, crc, slug)
    if books.passage(evidence) is None:
        raise ValueError("test page mismatch")
    return [slug, str(revision), str(page), str(crc)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", required=True, type=Path, help="native test_v6_provider executable")
    parser.add_argument("--llama-server", required=True, type=Path)
    parser.add_argument("--model", required=True, type=Path, help="existing local GGUF model")
    parser.add_argument("--public-books", type=Path)
    parser.add_argument("--book", default="pg-23873")
    parser.add_argument("--page", type=int, default=0)
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    args.out.mkdir(parents=True, exist_ok=True)
    with ExitStack() as resources:
        model_log = resources.enter_context((args.out / "llama-server.log").open("wb"))
        port, alias = local_port(), "littleworld-local-validation"
        command = [str(args.llama_server.resolve()), "--model", str(args.model.resolve()),
                   "--host", "127.0.0.1", "--port", str(port), "--alias", alias,
                   "--parallel", "2", "--ctx-size", "4096", "--threads", str(args.threads), "--no-webui"]
        local = subprocess.Popen(command, stdout=model_log, stderr=subprocess.STDOUT,
                                 creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        local.start_deadline = time.monotonic() + 20
        resources.callback(stop_process, local)
        wait_for_model(local, f"http://127.0.0.1:{port}/health")
        books = v6.PublicBooks(args.public_books) if args.public_books else None
        if books:
            resources.callback(books.close)
        provider = v6.ChatProvider("local", 7.0, local_url=f"http://127.0.0.1:{port}/v1/chat/completions",
                                   local_model=alias, json_schema=True, public_books=books)
        bridge = v6.Bridge(provider, budget=2, interval=0.25)
        token = secrets.token_urlsafe(32)
        server = resources.enter_context(v6.Server(("127.0.0.1", 0), bridge, token))
        thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.03})
        thread.start()
        resources.callback(thread.join, 2)
        resources.callback(server.shutdown)
        url = f"http://127.0.0.1:{server.server_address[1]}/v1/life/decision"
        env = dict(os.environ, LW_V6_BRIDGE_TOKEN=token, LW_V6_PROVIDER_URL=url)
        run = subprocess.run([str(args.native.resolve()), "local", *reading_args(books, args.book, args.page)],
                             env=env, capture_output=True, encoding="utf-8", errors="replace", timeout=15)
        (args.out / "native-roundtrip.txt").write_text(run.stdout + run.stderr, encoding="utf-8")
        report = bridge.snapshot()
        report.update(model_file=args.model.name, model_server=args.llama_server.name,
                      public_evidence_check=bool(books), native_client_return_code=run.returncode)
        (args.out / "metrics.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n",
                                               encoding="utf-8")
        print(run.stdout, end="")
        if run.returncode:
            parser.exit(run.returncode, run.stderr)
        if not all(a["status"].get("local") == 1 and a["prompt_tokens"] > 0 for a in report["actors"]):
            parser.exit(1, "missing real per-actor provider response or usage\n")


if __name__ == "__main__":
    main()
