#!/usr/bin/env python3
"""V6 relay contract regression tests. SPDX-License-Identifier: MIT."""

from dataclasses import replace
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import v6_provider_bridge as v6


def pack_request(*, actor=0, session=9, request_id=11, generation=17, reading=None):
    raw = bytearray(v6.REQUEST_BYTES)
    raw[:4] = b"L6Q1"
    vals = (reading.event, reading.revision, reading.page, reading.page_crc32) if reading else (0, 0, 0, 0)
    struct.pack_into("<8I", raw, 4, request_id, generation, 1020, session, *vals)
    raw[36:49] = bytes((actor, 0, 4, 19, 80, 40, 80, 70, 50, 88, 22, 2, 1))
    raw[52:56] = bytes((0, 0, 1, 2))
    raw[76:79] = bytes((3, 0, 1))
    if reading is not None:
        name = reading.slug.encode("ascii")
        raw[88:88 + len(name)] = name
    return raw


class LocalServer:
    def __init__(self, bridge, token):
        self.server = v6.Server(("127.0.0.1", 0), bridge, token)
        self.port = self.server.server_address[1]
        self.worker = threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": 0.01})
        self.worker.start()

    def __enter__(self):
        return self.port

    def __exit__(self, *_args):
        self.server.shutdown()
        self.worker.join(2)
        self.server.server_close()


class IsolatedProvider:
    mode = "local"

    def __init__(self):
        self.entered = threading.Event()
        self.release = threading.Event()
        self.requests = []

    def call(self, request):
        self.requests.append(request)
        if request.actor == 0:
            self.entered.set()
            if not self.release.wait(2):
                return v6.Result(v6.UPSTREAM, attempted=True)
        return v6.Result(v6.MODEL_LOCAL, slot=1, reason=3, attempted=True,
                         usage=v6.Usage(100 + request.actor, 11, 10))


class RelayTests(unittest.TestCase):
    def test_wire_rejects_confusion_and_noncanonical_padding(self):
        r = pack_request()
        q = v6.decode_request(r)
        self.assertEqual(q.options, ((0, 0), (1, 2)))
        self.assertEqual(q.memories, ((3, 0, 1),))
        self.assertEqual(q.reading, None)
        cases = ((36, 2), (38, 7), (39, 24), (40, 101), (47, 0), (48, 4), (50, 1),
                 (52, 255), (54, 0), (55, 255), (76, 99), (78, 190), (85, 1), (88, 97))
        for offset, val in cases:
            with self.subTest(offset=offset):
                corrupt = r.copy()
                corrupt[offset] = val
                if offset == 54:
                    corrupt[55] = 0
                with self.assertRaises(ValueError):
                    v6.decode_request(corrupt)
        e = v6.Evidence(73, 474, 3, 133, "pg-01")
        self.assertEqual(v6.decode_request(pack_request(reading=e)).reading, e)
        for slug in ("../pg-01", "-pg-01", "PG-01", "x" * 48, "x\0secret"):
            with self.subTest(slug=slug):
                with self.assertRaises(ValueError):
                    v6.decode_request(pack_request(reading=replace(e, slug=slug)))

    def test_optional_note_only_when_exact_material_matches(self):
        ev = v6.Evidence(73, 474, 3, 133, "pg-01")
        q = v6.decode_request(pack_request(reading=ev))
        p = v6.Passage(ev, "测试文本", "诗词", "庭院日暮，万木沉静。")
        contents = (
            ('{"slot":1,"reason":3,"reading":{"quote":"庭院日暮","reflection":"这一句描绘傍晚景色。"}}', 73),
            ('{"slot":1,"reason":3,"reading":{"quote":"无中生有","reflection":"这一句描绘傍晚景色。"}}', 0),
            ('{"slot":1,"reason":3,"reading":{"quote":"庭院日暮","reflection":"一段恶意控制符\\u202e的文本"}}', 0),
        )
        for content, evidence in contents:
            with self.subTest(content=content):
                result = v6.validate_model(q, p, content, v6.MODEL_LOCAL, None)
                self.assertEqual(result.slot, 1)
                self.assertEqual(result.evidence, evidence)
                self.assertEqual(len(result.encode(q, 1)), v6.REPLY_BYTES)
                private = v6.validate_model(q, None, content, v6.MODEL_LOCAL, None)
                self.assertEqual(private.evidence, 0)
        for contents in ('{"slot":2,"reason":3}', '{"slot":true,"reason":3}', '{"slot":0,"slot":1,"reason":3}',
                         '{"slot":0,"reason":99}', '{"slot":0,"reason":3,"completed":true}', '{}', ' '):
            result = v6.validate_model(q, p, contents, v6.MODEL_LOCAL, v6.Usage(39, 20, None))
            self.assertEqual(result.status, v6.INVALID)
            self.assertEqual(result.slot, v6.NO_SLOT)
            self.assertEqual(result.usage.prompt, 39)

    def test_public_prompt_excludes_native_identity_and_unknown_material(self):
        a = v6.decode_request(pack_request(reading=v6.Evidence(73, 474, 3, 133, "private-should-not-leak")))
        b = v6.decode_request(pack_request(actor=1))
        ca, cb = v6.suggest_context(a, None), v6.suggest_context(b, None)
        self.assertNotEqual(ca["profile"], cb["profile"])
        self.assertNotIn("reading_source", ca)
        self.assertNotIn("private-should-not-leak", json.dumps(ca))
        for field in ("id", "generation", "day", "session", "slug", "page_crc32", "evidence", "event"):
            self.assertNotIn(field, ca)
        self.assertTrue("recent_completed_activities" in ca)

    def test_per_actor_deadlines_late_usage_and_shared_quota(self):
        other = v6.decode_request(pack_request(actor=1))
        first = v6.decode_request(pack_request())
        fake = IsolatedProvider()
        bridge = v6.Bridge(fake, budget=2, interval=0.01, deadline=0.15)
        holder = {}
        t = threading.Thread(target=lambda: holder.update(result=bridge.decision(first)))
        t.start()
        try:
            self.assertTrue(fake.entered.wait(1))
            self.assertEqual(bridge.decision(replace(first, id=100)).status, v6.BUSY)
            self.assertEqual(bridge.decision(other).status, v6.MODEL_LOCAL)
            t.join(1)
            self.assertEqual(holder["result"].status, v6.TIMEOUT)
            self.assertEqual(bridge.decision(replace(first, id=101)).status, v6.BUSY)
            self.assertEqual(bridge.decision(other).status, v6.THROTTLED)
            self.assertEqual(bridge.decision(replace(other, id=12)).status, v6.BUDGET)
        finally:
            fake.release.set()
            t.join(1)
        for _ in range(200):
            stats = bridge.snapshot()
            if stats["actors"][0]["late_results"] == 1:
                break
            time.sleep(0.005)
        self.assertEqual(stats["actors"][0]["prompt_tokens"], 100)
        self.assertEqual(stats["actors"][1]["prompt_tokens"], 101)
        self.assertEqual(stats["actors"][1]["actual_billed_usd"], None)
        self.assertEqual(stats["remaining_process_request_budget"], 0)

    def test_offline_http_auth_and_limits(self):
        token = "isolatedSampleBearer_61WY0gr8fibltvX2kV"
        bridge = v6.Bridge()
        with LocalServer(bridge, token) as port:
            url = f"http://127.0.0.1:{port}"
            headers = {"Authorization": "Bearer " + token, "Content-Type": "application/octet-stream"}
            with self.assertRaises(HTTPError) as bad:
                urlopen(url + v6.METRICS_PATH.decode(), timeout=1)
            self.assertEqual(bad.exception.code, 401)
            path = url + v6.DECISION_PATH.decode()
            req = Request(path, bytes(pack_request(actor=1)), headers=headers)
            with urlopen(req, timeout=1) as response:
                data = response.read()
                self.assertEqual(len(data), 284)
                self.assertEqual(data[36:40], bytes((v6.OFFLINE, 1, v6.NO_SLOT, 0)))
            with self.assertRaises(HTTPError) as bad:
                urlopen(Request(path, bytes(137), headers=headers), timeout=1)
            self.assertEqual(bad.exception.code, 400)
            with socket.create_connection(("127.0.0.1", port), timeout=1) as client:
                client.sendall(b"POST /v1/life/decision HTTP/1.1\r\nContent-Length: 136\r\n"
                               b"Content-Length: 136\r\n\r\n")
                self.assertTrue(client.recv(128).startswith(b"HTTP/1.0 400"))
            req = Request(url + v6.METRICS_PATH.decode(), headers=headers)
            with urlopen(req, timeout=1) as response:
                data = json.loads(response.read())
                self.assertEqual(data["actors"][1]["status"], {"offline": 1})
                self.assertEqual(data["actors"][0]["requests"], 0)

    def test_native_roundtrip_optional(self):
        native = os.environ.get("LW_V6_PROVIDER_TEST_EXE")
        if not native:
            self.skipTest("set LW_V6_PROVIDER_TEST_EXE to run native HTTP client")
        token = "fixtureBrowserBearer_aTGHIOGTwbf9h0yAZ"
        with LocalServer(v6.Bridge(), token) as port, tempfile.TemporaryDirectory() as root:
            config = Path(root, "device", "life-provider.cfg")
            config.parent.mkdir()
            url = f"http://127.0.0.1:{port}/v1/life/decision"
            config.write_bytes(f"LW6P1\r\n{url}\r\n{token}\r\n".encode("ascii"))
            env = dict(os.environ, LW_V6_BRIDGE_TOKEN=token, LW_V6_TEST_RESOURCE_ROOT=root)
            env.pop("LW_V6_PROVIDER_URL", None)
            checked = subprocess.run([native, "offline"], env=env, capture_output=True, timeout=5)
            self.assertEqual(checked.returncode, 0, checked.stderr.decode(errors="replace"))
            self.assertIn(b"two independent slots", checked.stdout)

    def test_reviewed_archive_optional(self):
        public_archive = os.environ.get("LW_V6_PROVIDER_PUBLIC_BOOKS")
        if not public_archive:
            self.skipTest("set LW_V6_PROVIDER_PUBLIC_BOOKS to run verified archive checks")
        b = v6.PublicBooks(public_archive)
        self.addCleanup(b.close)
        self.assertEqual(len(b.entries), 128)
        for slug, (revision, _, _) in b.entries.items():
            root = b.ROOT + slug + "/"
            raw = b.zip.read(root + "index.lwt")
            off, _, end = struct.unpack_from("<III", raw, 16)
            with b.zip.open(root + "original.txt") as f:
                f.seek(off)
                exact = f.read(end - off)
            event = v6.Evidence(1, revision, 0, zlib.crc32(exact), slug)
            self.assertEqual(b.passage(event).text.encode("utf-8"), exact)
            self.assertIsNone(b.passage(replace(event, page_crc32=event.page_crc32 ^ 1)))
            self.assertIsNone(b.passage(replace(event, revision=event.revision ^ 1)))
            self.assertIsNone(b.passage(replace(event, slug=slug + "-private")))


if __name__ == "__main__":
    unittest.main(verbosity=2)
