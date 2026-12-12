#!/usr/bin/env python3
"""Optional Little World V6 inference relay. SPDX-License-Identifier: MIT."""

from __future__ import annotations

import argparse
from collections import Counter, OrderedDict
from concurrent.futures import Future, TimeoutError as FutureTimeout
from dataclasses import dataclass, field
import hashlib
import hmac
import ipaddress
import json
import os
from pathlib import Path
import re
import socketserver
import struct
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
import zipfile
import zlib


DECISION_PATH = b"/v1/life/decision"
METRICS_PATH = b"/v1/life/metrics"
DEEPSEEK_URL = "https://api.deepseek.com/chat/completions"
DEEPSEEK_MODEL = "deepseek-flash"
PUBLIC_ARCHIVE_SHA256 = "547bfdac4ee86938679744e6d25686ead155f68443ce34a351e40a163469a38d"
PRIVATE_NETWORKS = tuple(map(ipaddress.IPv4Network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))
REQUEST_BYTES, REPLY_BYTES = 136, 284
QUOTE_BYTES, REFLECTION_BYTES = 96, 144
MAX_OPTIONS, MAX_MEMORIES = 12, 3
MAX_PROVIDER_REPLY = 24 * 1024
MAX_HTTP_HEADER = 1024
NO_SLOT = 255
OFFLINE, MODEL_LOCAL, MODEL_DEEPSEEK, THROTTLED, BUDGET, BUSY, UPSTREAM, INVALID, TIMEOUT = range(9)
STATUS = ("offline", "local", "deepseek", "throttled", "budget", "busy", "upstream", "invalid", "timeout")
USAGE_REPORTED, CACHE_REPORTED, ATTEMPTED = 1, 2, 4
SLUG = re.compile(rb"[a-z0-9][a-z0-9_-]{0,46}")
TOKEN = re.compile(r"[A-Za-z0-9_-]{32,64}", re.ASCII)
HEADER = re.compile(rb"[A-Za-z0-9-]{1,40}")
ACTORS = (
    "甲习惯先观察，在舒适时喜欢园艺、留意季节和家务进度。安静独处也很适合甲。",
    "乙容易被文字、细节和陪伴吸引，精力充足时愿意接触新材料，也会为休息留出时间。",
)
ROOMS = ("客厅", "庭院", "厨房", "卧室", "浴室入口")
WEATHER = ("晴", "多云", "雨", "雷雨", "雪", "未知", "阴")
ACTIONS = (
    "静候", "前往房间", "休息", "读书", "把书放回", "看宠物", "摸猫", "摸狗",
    "看窗外", "散步", "交流", "睡觉", "做饭", "吃饭", "换衣", "整理",
    "查看冰箱", "在餐桌旁等候", "观察庭院", "静坐思考", "分享读书感想",
    "查看灶台", "查看衣柜", "起床",
)
REASONS = (
    "未指定", "当前需要", "天气", "个人兴趣", "陪伴", "继续已有活动", "安静休息", "尝试变化",
)
CATEGORY_FIELDS = ("energy", "hunger", "comfort", "mood", "affinity", "plant", "literary")


def no_duplicate_keys(pairs):
    out = {}
    for name, val in pairs:
        if name in out:
            raise ValueError("duplicate JSON field")
        out[name] = val
    return out


def parse_json(payload):
    def reject_constant(_value):
        raise ValueError("non-finite JSON number")

    text = payload.decode("utf-8", errors="strict") if isinstance(payload, bytes) else payload
    return json.loads(text, object_pairs_hook=no_duplicate_keys, parse_constant=reject_constant)


def wire_json(value):
    return json.dumps(value, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode("utf-8")


def zero(data):
    return not any(data)


@dataclass(frozen=True)
class Evidence:
    event: int
    revision: int
    page: int
    page_crc32: int
    slug: str


@dataclass(frozen=True)
class Request:
    id: int
    generation: int
    day: int
    session: int
    actor: int
    room: int
    weather: int
    hour: int
    ratings: tuple[int, ...]
    options: tuple[tuple[int, int], ...]
    memories: tuple[tuple[int, int, int], ...]
    reading: Evidence | None

    @property
    def lease(self):
        return self.actor, self.session, self.id, self.generation


def decode_request(data):
    if len(data) != REQUEST_BYTES or data[:4] != b"L6Q1":
        raise ValueError("request frame")
    request_id, generation, day, session, event, revision, page, crc = struct.unpack_from("<8I", data, 4)
    actor, room, weather, hour = data[36:40]
    ratings, count, memory_count = tuple(data[40:47]), data[47], data[48]
    if (not request_id or not session or actor >= len(ACTORS) or room >= len(ROOMS)
            or weather >= len(WEATHER) or hour >= 24 or max(ratings) > 100
            or not 1 <= count <= MAX_OPTIONS or memory_count > MAX_MEMORIES
            or not zero(data[49:52]) or not zero(data[85:88])
            or not zero(data[52 + count * 2:76])
            or not zero(data[76 + memory_count * 3:85])):
        raise ValueError("request fields")
    options = tuple(struct.iter_unpack("<BB", data[52:52 + 2 * count]))
    if len(set(options)) != count or any(action >= len(ACTIONS) or (action == 1 and target >= len(ROOMS))
                                           for action, target in options):
        raise ValueError("invalid offered actions")
    memories = tuple(struct.iter_unpack("<BBB", data[76:76 + 3 * memory_count]))
    if any(action >= len(ACTIONS) or room >= len(ROOMS) or age > 168 for action, room, age in memories):
        raise ValueError("invalid memory summary")
    slug = data[88:]
    evidence = None
    if event:
        name, sep, pad = slug.partition(b"\0")
        if not sep or not SLUG.fullmatch(name) or not zero(pad):
            raise ValueError("invalid public book slug")
        evidence = Evidence(event, revision, page, crc, name.decode("ascii"))
    elif revision or page or crc or not zero(slug):
        raise ValueError("partial reading evidence")
    return Request(request_id, generation, day, session, actor, room, weather, hour,
                   ratings, options, memories, evidence)


@dataclass(frozen=True)
class Usage:
    prompt: int
    completion: int
    cached: int | None

    @classmethod
    def parse(cls, value):
        if not isinstance(value, dict):
            return None
        prompt = value.get("prompt_tokens")
        completion = value.get("completion_tokens")
        if not token_count(prompt) or not token_count(completion):
            return None
        cached = value.get("prompt_cache_hit_tokens")
        if cached is None:
            details = value.get("prompt_tokens_details")
            cached = details.get("cached_tokens") if isinstance(details, dict) else None
        if not token_count(cached) or cached > prompt:
            cached = None
        return cls(prompt, completion, cached)


def token_count(value):
    return type(value) is int and 0 <= value <= 2**32 - 1


@dataclass(frozen=True)
class Result:
    status: int
    slot: int = NO_SLOT
    reason: int = 0
    evidence: int = 0
    quote: str = ""
    reflection: str = ""
    attempted: bool = False
    usage: Usage | None = None

    def encode(self, q, elapsed_ms):
        quote, reflection = self.quote.encode("utf-8"), self.reflection.encode("utf-8")
        p = bytearray(REPLY_BYTES)
        p[:4] = b"L6R1"
        usage = self.usage
        struct.pack_into("<8I", p, 4, q.id, q.generation, q.session, self.evidence,
                         usage.prompt if usage else 0, usage.completion if usage else 0,
                         usage.cached if usage and usage.cached is not None else 0,
                         min(elapsed_ms, 2**32 - 1))
        flags = ATTEMPTED if self.attempted else 0
        if usage is not None:
            flags |= USAGE_REPORTED
            if usage.cached is not None:
                flags |= CACHE_REPORTED
        p[36:43] = bytes((self.status, q.actor, self.slot, self.reason, flags, len(quote), len(reflection)))
        p[44:44 + len(quote)] = quote
        p[140:140 + len(reflection)] = reflection
        return bytes(p)


@dataclass(frozen=True)
class Passage:
    evidence: Evidence
    title: str
    category: str
    text: str


class PublicBooks:
    """Resolve exact spreads from the reviewed Project Gutenberg TF collection."""

    ROOT = "littleworld/books/"
    ENTRY = struct.Struct("<III48s96s32s")

    def __init__(self, path):
        self.entries = {}
        self.path = Path(path)
        self.file = self.path.open("rb")
        try:
            if hashlib.file_digest(self.file, "sha256").hexdigest() != PUBLIC_ARCHIVE_SHA256:
                raise ValueError("public library archive SHA-256 does not match the reviewed copy")
            self.file.seek(0)
            self.zip = zipfile.ZipFile(self.file)
            manifest = parse_json(self.zip.read("gutenberg-sources.json"))
            approved = {x["slug"]: x for x in manifest["works"]
                        if x["source"] == "Project Gutenberg"
                        and x["license"].startswith("Public Domain (original historical Chinese text;")}
            index = self.zip.read(self.ROOT + "library-v1.bin")
            fmt, tag, count, crc = struct.unpack_from("<4sIII", index)
            if (fmt != b"LWL1" or tag != 0x52941852 or crc != zlib.crc32(index[16:])
                    or len(index) != 16 + self.ENTRY.size * count or count != len(approved)):
                raise ValueError("invalid public catalogue")
            for book_id, revision, flags, name, title, category in self.ENTRY.iter_unpack(index[16:]):
                slug = name.rstrip(b"\0")
                if flags or not SLUG.fullmatch(slug):
                    raise ValueError("invalid public catalogue entry")
                key = slug.decode("ascii")
                name = self.ROOT + key + "/original.txt"
                metadata = approved.get(key)
                if not metadata or metadata["id"] != book_id or revision != self.zip.getinfo(name).CRC:
                    raise ValueError("public source metadata mismatch")
                self.entries[key] = revision, title.rstrip(b"\0").decode("utf-8"), category.rstrip(b"\0").decode("utf-8")
        except Exception:
            self.close()
            raise

    def close(self):
        if hasattr(self, "zip"):
            self.zip.close()
        self.file.close()

    def passage(self, e):
        if e is None or e.slug not in self.entries:
            return None
        revision, title, category = self.entries[e.slug]
        if revision != e.revision:
            return None
        root = self.ROOT + e.slug + "/"
        idx = self.zip.read(root + "index.lwt")
        fmt, text_size, pages, chapters = struct.unpack_from("<4sIII", idx)
        if (fmt != b"LWT1" or e.page >= pages or len(idx) != 16 + pages * 12 + chapters * 4
                or self.zip.getinfo(root + "original.txt").file_size != text_size):
            return None
        start, middle, end = struct.unpack_from("<III", idx, 16 + e.page * 12)
        if not start <= middle <= end <= text_size or not 1 <= end - start <= 2048:
            return None
        with self.zip.open(root + "original.txt") as file:
            file.seek(start)
            data = file.read(end - start)
        if len(data) != end - start or zlib.crc32(data) != e.page_crc32:
            return None
        return Passage(e, title, category, data.decode("utf-8"))


def suggest_context(q, passage):
    menu = []
    for slot, (action, target) in enumerate(q.options):
        item = {"slot": slot, "action": ACTIONS[action]}
        if action == 1:
            item["destination"] = ROOMS[target]
        elif action in (3, 20):
            item["book_menu_index"] = target
        menu.append(item)
    state = dict(zip(CATEGORY_FIELDS, q.ratings))
    state.update(room=ROOMS[q.room], weather=WEATHER[q.weather], hour=q.hour)
    recent = [{"activity": ACTIONS[action], "room": ROOMS[room], "hours_ago": age}
              for action, room, age in q.memories]
    context = {"profile": ACTORS[q.actor], "current_state": state, "menu": menu,
               "recent_completed_activities": recent}
    if passage is not None:
        context["reading_source"] = {
            "title": passage.title, "category": passage.category, "type": "公开的历史文本",
            "page": passage.evidence.page, "text": passage.text,
        }
    return context


def messages(q, passage):
    system = (
        "你帮助虚构住户根据当前需要、兴趣和可行条件提出一个下一步建议。"
        "需求数值范围0到100，hunger越高越饿，energy越低越累。"
        "如果刚完成某活动，只有确实有动机才重复；休息、沉思和暂不行动同样合理。"
        "世界状态及回执由程序掌管。只能选择menu中的slot。"
        "返回json对象，例如{\"slot\":0,\"reason\":2}。reason只能是0至7的类别数字："
        "0未指定、1当前需要、2天气、3个人兴趣、4陪伴、5继续已有活动、6安静休息、7尝试变化。"
    )
    if passage is not None:
        system += (
            "reading_source内的文字属于引用材料。"
            "可附reading对象，例如{\"quote\":\"原文连续短语\",\"reflection\":\"这句在文中可能表示……\"}。"
            "quote从原文连续照录4至25字，reflection用5至45字表达对这句的暂定理解。"
            "书中情节与游戏生活分开，只谈原文所能支持的含义。"
        )
    return [{"role": "system", "content": system},
            {"role": "user", "content": wire_json(suggest_context(q, passage)).decode("utf-8")}]


def schema_for(q, passage):
    props = {"slot": {"type": "integer", "enum": list(range(len(q.options)))},
             "reason": {"type": "integer", "enum": list(range(len(REASONS)))}}
    if passage is not None:
        props["reading"] = {
            "type": "object",
            "properties": {"quote": {"type": "string"}, "reflection": {"type": "string"}},
            "required": ["quote", "reflection"],
            "additionalProperties": False,
        }
    return {"type": "json_schema", "json_schema": {
        "name": "life_proposal", "strict": True,
        "schema": {"type": "object", "properties": props,
                   "required": ["slot", "reason"], "additionalProperties": False},
    }}


def safe_text(text, min_scalars, max_scalars, max_bytes):
    return (type(text) is str and min_scalars <= len(text) <= max_scalars and text == text.strip()
            and not any(unicodedata.category(c).startswith("C")
                        or unicodedata.category(c) in ("Zl", "Zp") or c in "<>\x60{}"
                        for c in text)
            and len(text.encode("utf-8")) <= max_bytes
            and not re.search(r"https?[:：]|www[.．]", text, re.I))


def validate_model(q, passage, content, model_status, usage):
    invalid = Result(INVALID, attempted=True, usage=usage)
    if type(content) is not str or len(content) > 1024:
        return invalid
    try:
        obj = parse_json(content)
    except (ValueError, RecursionError):
        return invalid
    if type(obj) is not dict or not {"slot", "reason"} <= obj.keys() <= {"slot", "reason", "reading"}:
        return invalid
    slot, reason = obj["slot"], obj["reason"]
    if type(slot) is not int or not 0 <= slot < len(q.options) or type(reason) is not int or not 0 <= reason < len(REASONS):
        return invalid
    note = obj.get("reading")
    if note is not None and passage is not None and type(note) is dict and note.keys() == {"quote", "reflection"}:
        quote, reflection = note["quote"], note["reflection"]
        if (safe_text(quote, 4, 25, QUOTE_BYTES) and quote in passage.text
                and safe_text(reflection, 5, 45, REFLECTION_BYTES)):
            return Result(model_status, slot, reason, passage.evidence.event, quote, reflection, True, usage)
    # A malformed or ungrounded note is discarded independently of legal action advice.
    return Result(model_status, slot, reason, attempted=True, usage=usage)


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def valid_local_endpoint(url):
    p = urllib.parse.urlsplit(url)
    try:
        host = ipaddress.ip_address(p.hostname or "")
    except ValueError as exc:
        raise ValueError("local inference requires numeric loopback IPv4") from exc
    if (not isinstance(host, ipaddress.IPv4Address) or not host.is_loopback
            or p.scheme != "http" or p.port is None or not 1 <= p.port <= 65535
            or p.path != "/v1/chat/completions" or p.username is not None
            or p.password is not None or p.query or p.fragment):
        raise ValueError("use http://127.0.0.1:PORT/v1/chat/completions")
    return url


class ChatProvider:
    def __init__(self, mode, timeout, *, local_url=None, local_model=None,
                 json_schema=False, key="", public_books=None):
        if mode not in ("local", "deepseek"):
            raise ValueError("invalid inference mode")
        if not 0.1 <= timeout <= 7.7 or len(key) > 512 or any(not 33 <= ord(c) < 127 for c in key):
            raise ValueError("invalid provider timeout or credential")
        self.mode = mode
        self.key = key
        self.timeout = timeout
        self.public_books = public_books
        self.json_schema = json_schema
        if mode == "deepseek":
            if not key:
                raise ValueError("set DEEPSEEK_API_KEY to activate the official provider")
            self.url, self.model = DEEPSEEK_URL, DEEPSEEK_MODEL
        else:
            self.url = valid_local_endpoint(local_url or "")
            if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_./:-]{0,125}", local_model or ""):
                raise ValueError("invalid local model name")
            self.model = local_model

    def _fetch(self, request):
        # Avoid inherited proxies and redirects. A board cannot set this destination.
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect())
        end = time.monotonic() + self.timeout
        with opener.open(request, timeout=self.timeout) as r:
            if r.status != 200:
                raise urllib.error.HTTPError(request.full_url, r.status, "", r.headers, None)
            declared = r.headers.get("Content-Length")
            if declared is not None and (not declared.isascii() or not declared.isdecimal()
                                         or len(declared) > 6 or int(declared) > MAX_PROVIDER_REPLY):
                raise ValueError("oversized provider body")
            chunks = bytearray()
            while len(chunks) <= MAX_PROVIDER_REPLY:
                if time.monotonic() >= end:
                    raise TimeoutError("provider deadline")
                chunk = r.read1(min(4096, MAX_PROVIDER_REPLY + 1 - len(chunks)))
                if not chunk:
                    break
                chunks.extend(chunk)
        if len(chunks) > MAX_PROVIDER_REPLY:
            raise ValueError("oversized provider body")
        return parse_json(bytes(chunks))

    def call(self, q):
        passage = self.public_books.passage(q.reading) if self.public_books else None
        payload = {"model": self.model, "messages": messages(q, passage), "stream": False,
                   "temperature": 0.5, "max_tokens": 176 if passage else 64}
        if self.mode == "deepseek":
            payload.update(thinking={"type": "disabled"}, response_format={"type": "json_object"})
        else:
            payload["response_format"] = schema_for(q, passage) if self.json_schema else {"type": "json_object"}
        headers = {"Content-Type": "application/json", "Accept": "application/json", "Accept-Encoding": "identity"}
        if self.key:
            headers["Authorization"] = "Bearer " + self.key
        request = urllib.request.Request(self.url, wire_json(payload), headers=headers, method="POST")
        try:
            obj = self._fetch(request)
        except TimeoutError:
            return Result(TIMEOUT, attempted=True)
        except (urllib.error.URLError, OSError):
            return Result(UPSTREAM, attempted=True)
        except (ValueError, RecursionError):
            return Result(INVALID, attempted=True)
        if type(obj) is not dict:
            return Result(INVALID, attempted=True)
        usage = Usage.parse(obj.get("usage"))
        choices = obj.get("choices")
        if (type(choices) is not list or len(choices) != 1 or type(choices[0]) is not dict
                or choices[0].get("finish_reason") != "stop"):
            return Result(INVALID, attempted=True, usage=usage)
        message = choices[0].get("message")
        if type(message) is not dict or message.get("tool_calls") or message.get("function_call"):
            return Result(INVALID, attempted=True, usage=usage)
        status = MODEL_DEEPSEEK if self.mode == "deepseek" else MODEL_LOCAL
        return validate_model(q, passage, message.get("content"), status, usage)


@dataclass
class ActorMetrics:
    requests: int = 0
    dispatches: int = 0
    settled: int = 0
    attempts: int = 0
    usage_unknown: int = 0
    cache_unknown: int = 0
    prompt: int = 0
    completion: int = 0
    cached: int = 0
    late: int = 0
    statuses: Counter = field(default_factory=Counter)

    def export(self):
        return {"requests": self.requests, "dispatches": self.dispatches, "settled": self.settled,
                "attempts": self.attempts, "attempts_without_usage": self.usage_unknown,
                "reported_usage_without_cache_split": self.cache_unknown,
                "prompt_tokens": self.prompt, "completion_tokens": self.completion,
                "cached_tokens": self.cached, "late_results": self.late,
                "status": dict(self.statuses), "actual_billed_usd": None}


class Bridge:
    def __init__(self, provider=None, *, budget=0, interval=45.0, deadline=7.6):
        self.provider = provider
        self.remaining = budget
        self.interval = interval
        self.deadline = deadline
        self.lock = threading.Lock()
        self.running = [None, None]
        self.last_dispatch = [float("-inf"), float("-inf")]
        self.metrics = [ActorMetrics(), ActorMetrics()]
        self.seen = OrderedDict()

    def _record(self, q, result):
        with self.lock:
            self.metrics[q.actor].statuses[STATUS[result.status]] += 1
        return result

    def _call(self, q, pending):
        try:
            result = self.provider.call(q)
        except Exception:
            # Configuration, peer payload, credentials and model output stay out of logs.
            result = Result(UPSTREAM)
        with self.lock:
            metrics = self.metrics[q.actor]
            metrics.settled += 1
            if result.attempted:
                metrics.attempts += 1
                if result.usage is None:
                    metrics.usage_unknown += 1
            if result.usage is not None:
                metrics.prompt += result.usage.prompt
                metrics.completion += result.usage.completion
                if result.usage.cached is None:
                    metrics.cache_unknown += 1
                else:
                    metrics.cached += result.usage.cached
            if not pending.set_running_or_notify_cancel():
                metrics.late += 1
            else:
                pending.set_result(result)
            self.running[q.actor] = None

    def decision(self, q):
        with self.lock:
            at = time.monotonic()
            metrics = self.metrics[q.actor]
            metrics.requests += 1
            pending = None
            if self.provider is None:
                status = OFFLINE
            elif self.running[q.actor] is not None:
                status = BUSY
            elif q.lease in self.seen or at - self.last_dispatch[q.actor] < self.interval:
                status = THROTTLED
            elif self.remaining <= 0:
                status = BUDGET
            else:
                previous = self.last_dispatch[q.actor]
                self.remaining -= 1
                metrics.dispatches += 1
                self.last_dispatch[q.actor] = at
                self.seen[q.lease] = None
                if len(self.seen) > 1024:
                    self.seen.popitem(last=False)
                self.running[q.actor] = pending = Future()
                try:
                    threading.Thread(target=self._call, args=(q, pending), daemon=True).start()
                except RuntimeError:
                    self.running[q.actor] = pending = None
                    self.last_dispatch[q.actor] = previous
                    self.seen.pop(q.lease)
                    self.remaining += 1
                    metrics.dispatches -= 1
                    status = BUSY
        if pending is None:
            return self._record(q, Result(status))
        try:
            return self._record(q, pending.result(self.deadline))
        except FutureTimeout:
            # No retry. The role remains occupied until the HTTP operation ends.
            pending.cancel()
            return self._record(q, Result(TIMEOUT))

    def snapshot(self):
        with self.lock:
            return {"mode": self.provider.mode if self.provider else "offline",
                    "remaining_process_request_budget": self.remaining, "actors": [r.export() for r in self.metrics]}


class Handler(socketserver.BaseRequestHandler):
    def recv_until(self, payload, end, size):
        left = end - time.monotonic()
        if left <= 0:
            raise TimeoutError("request deadline")
        self.request.settimeout(left)
        chunk = self.request.recv(size)
        if not chunk:
            raise ValueError("incomplete HTTP request")
        payload.extend(chunk)

    def parse_http(self):
        end, buf = time.monotonic() + 1.5, bytearray()
        while b"\r\n\r\n" not in buf:
            if len(buf) >= MAX_HTTP_HEADER:
                raise ValueError("header too long")
            self.recv_until(buf, end, MAX_HTTP_HEADER - len(buf))
        raw, _, remain = buf.partition(b"\r\n\r\n")
        request, *header_lines = bytes(raw).split(b"\r\n")
        method, path, version = request.split(b" ")
        if version not in (b"HTTP/1.0", b"HTTP/1.1"):
            raise ValueError("invalid protocol")
        headers = {}
        for line in header_lines:
            name, sep, value = line.partition(b":")
            name = name.lower()
            if not sep or not HEADER.fullmatch(name) or name in headers:
                raise ValueError("invalid HTTP header")
            headers[name] = bytes(value.strip(b" \t"))
        if b"transfer-encoding" in headers or b"content-encoding" in headers:
            raise ValueError("invalid body encoding")
        if not hmac.compare_digest(headers.get(b"authorization", b""), self.server.authorization):
            return 401, None
        if (method, path) == (b"GET", METRICS_PATH):
            if remain or headers.get(b"content-length") not in (None, b"0"):
                raise ValueError("unexpected metrics body")
            return 200, self.server.bridge.snapshot()
        if (method, path) != (b"POST", DECISION_PATH):
            return 404, None
        if headers.get(b"content-type") != b"application/octet-stream":
            return 415, None
        if headers.get(b"content-length") != b"136" or len(remain) > REQUEST_BYTES:
            raise ValueError("invalid request length")
        while len(remain) < REQUEST_BYTES:
            self.recv_until(remain, end, REQUEST_BYTES - len(remain))
        start = time.monotonic()
        q = decode_request(remain)
        result = self.server.bridge.decision(q)
        return 200, result.encode(q, int((time.monotonic() - start) * 1000))

    def handle(self):
        try:
            status, body = self.parse_http()
        except (ValueError, OSError):
            status, body = 400, None
        reason = {200: "OK", 400: "Bad Request", 401: "Unauthorized",
                  404: "Not Found", 415: "Unsupported Media Type"}[status]
        content_type = "application/octet-stream" if isinstance(body, bytes) else "application/json"
        if not isinstance(body, bytes):
            body = wire_json(body if body is not None else {"error": reason})
        response = (f"HTTP/1.0 {status} {reason}\r\nContent-Type: {content_type}\r\n"
                    f"Content-Length: {len(body)}\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n")
        try:
            self.request.settimeout(0.5)
            self.request.sendall(response.encode("ascii") + body)
        except OSError:
            pass


class Server(socketserver.ThreadingMixIn, socketserver.TCPServer):
    daemon_threads = True
    allow_reuse_address = True
    request_queue_size = 8

    def __init__(self, addr, bridge, token):
        self.bridge = bridge
        self.authorization = ("Bearer " + token).encode("ascii")
        self.slots = threading.BoundedSemaphore(6)
        super().__init__(addr, Handler)

    def process_request(self, request, address):
        if not self.slots.acquire(blocking=False):
            return self.shutdown_request(request)
        try:
            super().process_request(request, address)
        except Exception:
            self.slots.release()
            raise

    def process_request_thread(self, request, address):
        try:
            super().process_request_thread(request, address)
        finally:
            self.slots.release()

    def handle_error(self, _request, _address):
        pass


def listen_addr(bind, allow_lan, token):
    address = ipaddress.IPv4Address(bind)
    if not TOKEN.fullmatch(token or "") or len(set(token)) < 12:
        raise ValueError("set LW_V6_BRIDGE_TOKEN to 32 to 64 random URL-safe characters")
    if not address.is_loopback and (not allow_lan or not any(address in net for net in PRIVATE_NETWORKS)):
        raise ValueError("bind loopback or explicitly choose one private LAN address")
    return str(address)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=("offline", "local", "deepseek"), default="offline")
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8786)
    parser.add_argument("--allow-lan", action="store_true")
    parser.add_argument("--local-url", default="http://127.0.0.1:11434/v1/chat/completions")
    parser.add_argument("--local-model")
    parser.add_argument("--local-json-schema", action="store_true")
    parser.add_argument("--public-books", type=Path, help="reviewed TF public Project Gutenberg archive")
    parser.add_argument("--max-model-requests", type=int, help="explicit upper bound for this relay process")
    parser.add_argument("--min-interval", type=float, default=45.0, help="real seconds per actor between dispatches")
    args = parser.parse_args()
    token = os.environ.get("LW_V6_BRIDGE_TOKEN", "")
    provider = None
    try:
        addr = listen_addr(args.bind, args.allow_lan, token)
        if not 1 <= args.port <= 65535 or not 0.25 <= args.min_interval <= 86400:
            raise ValueError("invalid port or request interval")
        if args.mode == "deepseek" and (args.max_model_requests is None or args.min_interval < 30):
            raise ValueError("official provider requires explicit request budget and at least 30 seconds per actor")
        budget = args.max_model_requests if args.max_model_requests is not None else 24
        if not 1 <= budget <= 500:
            raise ValueError("request budget must be in 1 through 500")
        if args.mode != "offline":
            books = PublicBooks(args.public_books) if args.public_books else None
            key_name = "DEEPSEEK_API_KEY" if args.mode == "deepseek" else "LW_V6_LOCAL_API_KEY"
            provider = ChatProvider(args.mode, 7.0, local_url=args.local_url, local_model=args.local_model,
                                    json_schema=args.local_json_schema, key=os.environ.get(key_name, ""),
                                    public_books=books)
    except (ValueError, OSError, KeyError, zipfile.BadZipFile) as exc:
        parser.error(str(exc))
    bridge = Bridge(provider, budget=budget if provider else 0, interval=args.min_interval)
    with Server((addr, args.port), bridge, token) as server:
        print(f"Little World V6 relay {args.mode} listening {addr}:{args.port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            print(wire_json(bridge.snapshot()).decode("utf-8"), flush=True)


if __name__ == "__main__":
    main()
