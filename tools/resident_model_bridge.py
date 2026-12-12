"""Explicit, opt-in model gateway for fictional Little World residents."""
import argparse
import concurrent.futures
import hmac
import ipaddress
import json
import os
import re
import time
import threading
import unicodedata
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, HTTPServer
from socketserver import ThreadingMixIn

WIRE = 1
MAX_BODY = 1024
MAX_REPLY = 24 * 1024
KINDS = {"move", "outfit", "dialogue"}
WEATHER = {"clear", "cloudy", "rain", "storm", "snow", "unknown"}
SCENES = {"room", "yard"}
EVENTS = {"none", "read_and_return"}
MOVE = ("看窗户", "走到地毯边", "去书架", "看宠物")
OUTFIT = ("常服", "针织衣", "户外冬装", "家居服")
PERSONA = {
    0: "虚构住户甲，安静，常看窗和光影，说话短，偶尔带一点幽默。",
    1: "虚构住户乙，爱读书和照顾宠物，说话自然，会留意屋里发生的小事。",
}
FALLBACK = {
    ("room", "none", 0): "在窗边坐一会儿吧。",
    ("room", "none", 1): "客厅安静下来，正好休息。",
    ("yard", "none", 0): "这里的光线真舒服。",
    ("yard", "none", 1): "我想在院子里再待会儿。",
    ("room", "read_and_return", 0): "书放回去了，下回还来这层找。",
    ("room", "read_and_return", 1): "书放回原处了，下次还想接着看。",
}
DIALOGUE_OPTIONS = {
    ("room", "none", 0): ("想在窗边多坐一会儿。", "不用急，歇会儿吧。"),
    ("room", "none", 1): ("我想在客厅待一会儿。", "要不要在这儿坐坐？"),
    ("yard", "none", 0): ("在院子里待一会儿吧。", "远处也值得多看一眼。"),
    ("yard", "none", 1): ("要不在院子里慢慢走？", "我还想多待一会儿。"),
    ("room", "read_and_return", 0): ("下次还去同一层找那本书。", "放回原处就好，省得下回找不着。"),
    ("room", "read_and_return", 1): ("那本书还在原来的位置，下回继续。", "书放回原位了，我还想再看看。"),
}
TOKEN = re.compile(r"[A-Za-z0-9._~-]{32,200}\Z")
LAN = tuple(ipaddress.ip_network(x) for x in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))


def wire(obj):
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":"), allow_nan=False).encode("utf-8")


def reject_dup(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key")
        result[key] = value
    return result


def parse(blob):
    return json.loads(blob.decode("utf-8"), object_pairs_hook=reject_dup)


def validate(o):
    if not isinstance(o, dict) or set(o) != {
        "v", "id", "actor", "kind", "scene", "weather", "choices", "event",
    }:
        raise ValueError("bad request shape")
    for field, low, high in (("v", WIRE, WIRE), ("id", 1, (1 << 32) - 1), ("actor", 0, 1)):
        if type(o[field]) is not int or not low <= o[field] <= high:
            raise ValueError("bad numeric field")
    for field, valid in (("kind", KINDS), ("scene", SCENES), ("weather", WEATHER), ("event", EVENTS)):
        if type(o[field]) is not str or o[field] not in valid:
            raise ValueError("bad enum")
    if o["event"] == "read_and_return" and o["scene"] != "room":
        raise ValueError("room-only event")
    ids = o["choices"]
    if not isinstance(ids, list) or len(ids) > 4:
        raise ValueError("bad choices")
    if any(type(x) is not int or not 0 <= x <= 3 for x in ids):
        raise ValueError("bad choice")
    if len(ids) != len(set(ids)) or bool(ids) == (o["kind"] == "dialogue"):
        raise ValueError("wrong choices for request")
    return o


def fallback(o):
    kind = o["kind"]
    if kind == "dialogue":
        return None, FALLBACK[o["scene"], o["event"], o["actor"]]
    if kind == "move":
        order = (0, 1, 3, 2) if o["actor"] == 0 else (2, 3, 1, 0)
    elif o["weather"] == "snow":
        order = (2, 1, 3, 0)
    else:
        order = (1, 3, 0, 2) if o["weather"] in {"rain", "storm"} else (0, 3, 1, 2)
    return next(v for v in order if v in o["choices"]), ""


def dialogue_options(o):
    key = o["scene"], o["event"], o["actor"]
    return (FALLBACK[key], *DIALOGUE_OPTIONS[key])


def model_prompt(o):
    # Rebuild from allowlisted typed fields. Never interpolate caller-supplied text.
    game = {
        "地点": {"room": "客厅", "yard": "庭院"}[o["scene"]],
        "天气分类": {"clear": "晴", "cloudy": "多云", "rain": "雨", "storm": "雷雨",
                     "snow": "雪", "unknown": "未知"}[o["weather"]],
        "刚发生": {"none": "没有可报告的物品互动",
                    "read_and_return": "书架互动完成，书已放回原处"}[o["event"]],
    }
    if o["kind"] == "dialogue":
        game["可选台词"] = dialogue_options(o)
        rule = '原样挑一句符合你的角色和此刻场景的可选台词，只输出 {"line":"该句原文"}。不要新增事件或说明。'
    else:
        labels = MOVE if o["kind"] == "move" else OUTFIT
        game["可选"] = {str(i): labels[i] for i in o["choices"]}
        rule = '只输出 {"choice":整数}，数字必须来自可选项。'
    return [
        {"role": "system", "content": PERSONA[o["actor"]] + " 这是游戏中的虚构角色。" + rule},
        {"role": "user", "content": json.dumps(game, ensure_ascii=False, separators=(",", ":"))},
    ]


def model_result(req, response):
    if not isinstance(response, dict):
        raise ValueError("not a model object")
    if req["kind"] != "dialogue":
        if (set(response) != {"choice"} or type(response["choice"]) is not int
                or response["choice"] not in req["choices"]):
            raise ValueError("choice outside visible capabilities")
        return response["choice"], ""
    if set(response) != {"line"} or type(response["line"]) is not str:
        raise ValueError("expected one dialogue line")
    value = response["line"].strip(" ")
    if (not value or len(value) > 48 or len(value.encode("utf-8")) > 144
            or any(unicodedata.category(c)[0] == "C" or c in "<>\u0060{}" for c in value)
            or any(unicodedata.category(c) in {"Zl", "Zp"} for c in value)
            or re.search(r"https?[:：]|www[.．]", value, re.I)
            or re.match(r"^(?:(?:角色|住户)?[甲乙ABab](?![A-Za-z])|他|她|旁白|（|\(|[【\[])", value)):
        raise ValueError("invalid dialogue line")
    if value not in dialogue_options(req):
        raise ValueError("dialogue line not grounded in approved state")
    return None, value


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def endpoint(url, allow_remote):
    x = urllib.parse.urlsplit(url)
    if x.scheme not in {"http", "https"} or not x.hostname or x.username is not None or x.password is not None:
        raise ValueError("invalid provider URL")
    if x.query or x.fragment or not x.path.endswith("/chat/completions"):
        raise ValueError("URL must end with /chat/completions and contain no query or fragment")
    try:
        local = ipaddress.ip_address(x.hostname).is_loopback
    except ValueError:
        local = False
    if not local and (not allow_remote or x.scheme != "https"):
        raise ValueError("numeric loopback provider, or explicit HTTPS remote opt-in required")
    if x.port is not None and not 1 <= x.port <= 65535:
        raise ValueError("invalid provider port")
    return url


class Provider:
    def __init__(self, url, model, key="", remote=False, json_schema=False):
        self.url = endpoint(url, remote)
        if (not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_./:-]{0,125}", model)
                or len(key) > 512 or any(ord(c) < 33 or ord(c) > 126 for c in key)):
            raise ValueError("invalid model or provider credential")
        self.model = model
        self.key = key
        self.json_schema = json_schema
        # Do not let environment settings silently redirect private LAN calls.
        self.opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect())

    def call(self, o):
        payload = {"model": self.model, "messages": model_prompt(o), "stream": False,
                   "temperature": 0.25, "max_tokens": 96}
        if self.json_schema:
            if o["kind"] == "dialogue":
                key, field = "line", {"type": "string", "enum": dialogue_options(o)}
            else:
                key, field = "choice", {"type": "integer", "enum": o["choices"]}
            payload["response_format"] = {"type": "json_schema", "json_schema": {
                "name": "resident_reply", "strict": True,
                "schema": {"type": "object", "properties": {key: field},
                           "required": [key], "additionalProperties": False},
            }}
        request = urllib.request.Request(self.url, wire(payload),
                                         headers={"Content-Type": "application/json", "Accept": "application/json"})
        if self.key:
            request.add_header("Authorization", "Bearer " + self.key)
        end = time.monotonic() + 1.5
        buf = bytearray()
        with self.opener.open(request, timeout=1.35) as r:
            while len(buf) <= MAX_REPLY:
                if time.monotonic() >= end:
                    raise TimeoutError("provider deadline")
                chunk = r.read1(min(4096, MAX_REPLY + 1 - len(buf)))
                if not chunk:
                    break
                buf.extend(chunk)
        payload = bytes(buf)
        if len(payload) > MAX_REPLY:
            raise ValueError("provider response too large")
        obj = parse(payload)
        choice = obj["choices"][0]
        if choice.get("finish_reason") not in {None, "stop"}:
            raise ValueError("provider did not complete answer")
        line = choice["message"]["content"]
        if not isinstance(line, str) or len(line) > 512:
            raise ValueError("provider content too large")
        return model_result(o, parse(line.encode("utf-8")))


class Bridge:
    def __init__(self, provider=None, budget=120, deadline=1.65):
        self.provider = provider
        self.remaining = budget
        self.deadline = deadline
        self.lock = threading.Lock()
        self.pending = None
        self.closed = False

    def _invoke(self, call, request):
        try:
            call.set_result(self.provider.call(request))
        except Exception as exc:
            call.set_exception(exc)

    def decide(self, o):
        source = "offline"
        choice, line = fallback(o)
        if self.provider:
            with self.lock:
                if not self.closed and self.remaining > 0 and (self.pending is None or self.pending.done()):
                    self.remaining -= 1
                    pending = self.pending = concurrent.futures.Future()
                    threading.Thread(target=self._invoke, args=(pending, o), daemon=True).start()
                else:
                    pending = None
            if pending is not None:
                try:
                    choice, line = pending.result(self.deadline)
                    source = "model"
                except Exception:
                    # Provider errors, budget, timeout and malformed results are offline.
                    # A pending timed-out call holds the only slot until it finishes.
                    pass
        return dict(v=WIRE, id=o["id"], actor=o["actor"], kind=o["kind"],
                    choice=choice, line=line, source=source)

    def close(self):
        with self.lock:
            self.closed = True


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"
    server_version = "LittleWorldBridge/1"
    sys_version = ""

    def log_message(self, *_):
        # No request paths, answers, bearer or other peer data in logs.
        pass

    def reply(self, status, obj):
        data = wire(obj)
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        if self.path != "/v1/resident":
            return self.reply(404, {"error": "not found"})
        token = self.server.token
        auth = self.headers.get_all("Authorization") or []
        if token and (len(auth) != 1 or not hmac.compare_digest(
                auth[0].encode("utf-8"), ("Bearer " + token).encode("ascii"))):
            return self.reply(401, {"error": "unauthorized"})
        n = self.headers.get_all("Content-Length") or []
        if self.headers.get_all("Transfer-Encoding") or len(n) != 1 or not re.fullmatch(r"[0-9]{1,4}", n[0]):
            return self.reply(400, {"error": "invalid length"})
        if not 0 < int(n[0]) <= MAX_BODY:
            return self.reply(413, {"error": "invalid length"})
        if self.headers.get_content_type() != "application/json":
            return self.reply(415, {"error": "JSON required"})
        try:
            data = self.rfile.read(int(n[0]))
            if len(data) != int(n[0]):
                raise ValueError("incomplete")
            o = validate(parse(data))
        except (ValueError, RecursionError, OSError):
            return self.reply(400, {"error": "invalid request"})
        return self.reply(200, self.server.bridge.decide(o))


class Server(ThreadingMixIn, HTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, addr, bridge, token=""):
        self.bridge = bridge
        self.token = token
        self.threads_limit = threading.BoundedSemaphore(6)
        super().__init__(addr, Handler)

    def process_request(self, request, address):
        if not self.threads_limit.acquire(blocking=False):
            return self.shutdown_request(request)
        try:
            request.settimeout(2.0)
            super().process_request(request, address)
        except Exception:
            self.threads_limit.release()
            raise

    def process_request_thread(self, request, address):
        try:
            super().process_request_thread(request, address)
        finally:
            self.threads_limit.release()

    def handle_error(self, *_):
        pass


def listen_args(bind, allow_lan, token):
    addr = ipaddress.IPv4Address(bind)
    if token and not TOKEN.fullmatch(token):
        raise ValueError("invalid bridge token")
    if not addr.is_loopback:
        if not allow_lan or not any(addr in r for r in LAN):
            raise ValueError("use loopback or explicitly opt into a specific private LAN address")
        if not TOKEN.fullmatch(token or "") or len(set(token)) < 12:
            raise ValueError("non-loopback requires a strong random LW_RESIDENT_BRIDGE_TOKEN")
    return str(addr)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--mode", choices=("offline", "model"), default="offline")
    p.add_argument("--bind", default="127.0.0.1")
    p.add_argument("--port", type=int, default=8783)
    p.add_argument("--allow-lan", action="store_true")
    p.add_argument("--provider-url", default="http://127.0.0.1:11434/v1/chat/completions")
    p.add_argument("--model")
    p.add_argument("--provider-json-schema", action="store_true",
                   help="ask a compatible provider to constrain reply JSON while sampling")
    p.add_argument("--allow-remote-provider", action="store_true")
    p.add_argument("--max-model-requests", type=int, default=120)
    a = p.parse_args()
    token = os.environ.get("LW_RESIDENT_BRIDGE_TOKEN", "")
    try:
        bind = listen_args(a.bind, a.allow_lan, token)
        if not 1 <= a.port <= 65535 or not 1 <= a.max_model_requests <= 500:
            raise ValueError("invalid port or request budget")
        provider = Provider(a.provider_url, a.model or "", os.environ.get("LW_RESIDENT_MODEL_API_KEY", ""),
                            a.allow_remote_provider, a.provider_json_schema) if a.mode == "model" else None
    except ValueError as e:
        p.error(str(e))
    bridge = Bridge(provider, a.max_model_requests)
    with Server((bind, a.port), bridge, token) as http:
        print(f"resident bridge {a.mode}: {bind}:{a.port}", flush=True)
        try:
            http.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            bridge.close()


if __name__ == "__main__":
    main()
