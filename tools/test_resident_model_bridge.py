import contextlib
import http.client
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import threading
import time
import unittest
import resident_model_bridge as rb

TOKEN="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef1234"
def game(**x):
    return dict(v=1,id=19,actor=0,kind="move",scene="room",weather="clear",
                choices=[0,2],event="none") | x

@contextlib.contextmanager
def serve(s):
    t=threading.Thread(target=s.serve_forever,daemon=True)
    t.start()
    try: yield s
    finally: s.shutdown(); s.server_close(); t.join()

def post(p,obj,token=None,ctype="application/json"):
    c=http.client.HTTPConnection("127.0.0.1",p,timeout=3)
    try:
        h={"Content-Type":ctype}
        if token: h["Authorization"]="Bearer "+token
        c.request("POST","/v1/resident",obj if isinstance(obj,bytes) else rb.wire(obj),h)
        r=c.getresponse()
        b=r.read()
        assert r.getheader("Content-Length")==str(len(b))
        return r.status,rb.parse(b)
    finally: c.close()

class Upstream(BaseHTTPRequestHandler):
    def log_message(self,*_): pass
    def do_POST(self):
        self.server.observed.append(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
        time.sleep(self.server.delay)
        b=rb.wire({"choices":[{"finish_reason":"stop","message":{"content":self.server.answer}}]})
        try:
            self.send_response(200)
            self.send_header("Content-Length",str(len(b)))
            self.end_headers()
            self.wfile.write(b)
        except OSError: pass

def upstream():
    s=HTTPServer(("127.0.0.1",0),Upstream)
    s.delay,s.answer,s.observed=0,'{"choice":2}',[]
    return s

def provider(s,json_schema=False):
    return rb.Provider(f"http://127.0.0.1:{s.server_port}/v1/chat/completions","fictional-model",json_schema=json_schema)

class TestBridge(unittest.TestCase):
    def test_strict_input(self):
        for x in (
            dict(actor=True),dict(kind=[]),dict(id=0),dict(id=1<<32),dict(choices=[2,2]),
            dict(choices=[False]),dict(choices=[4]),dict(chat="private"),dict(v=False),
            dict(event=["none"]),dict(scene="yard",event="read_and_return"),dict(choices=[]),
            dict(kind="dialogue",choices=[0]),
        ):
            with self.subTest(x=x), self.assertRaises(ValueError): rb.validate(game(**x))

    def test_output(self):
        self.assertNotEqual(rb.model_prompt(game(actor=0))[0],rb.model_prompt(game(actor=1))[0])
        d=game(kind="dialogue",choices=[],event="read_and_return")
        for line in ("我刚把书放在桌边。","简短中文台词","x"*49,"a\nb","<script>","https://x","a\u202eb","a\u2028b","甲打开书架。","她看到了书。"):
            with self.assertRaises(ValueError): rb.model_result(d,{"line":line})
        self.assertEqual(rb.model_result(d,{"line":"书放回去了，下回还来这层找。"}),(None,"书放回去了，下回还来这层找。"))

    def test_local_security(self):
        self.assertEqual(rb.listen_args("127.0.0.1",False,""),"127.0.0.1")
        self.assertEqual(rb.listen_args("192.168.1.20",True,TOKEN),"192.168.1.20")
        for ip,allow,t in (("0.0.0.0",True,TOKEN),("192.168.1.2",False,TOKEN),
                           ("192.168.1.2",True,"ab"*20),("8.8.8.8",True,TOKEN)):
            with self.assertRaises(ValueError): rb.listen_args(ip,allow,t)
        with self.assertRaises(ValueError): rb.endpoint("http://8.8.8.8/v1/chat/completions",True)
        with self.assertRaises(ValueError): rb.endpoint("http://127.0.0.1/v1/chat/completions?q=secret",False)

    def test_offline_http(self):
        with serve(rb.Server(("127.0.0.1",0),rb.Bridge(),TOKEN)) as s:
            p=s.server_port
            self.assertEqual(post(p,game())[0],401)
            c,r=post(p,game(),TOKEN)
            self.assertEqual((c,r),(200,dict(v=1,id=19,actor=0,kind="move",choice=0,line="",source="offline")))
            c,r=post(p,game(actor=1,kind="dialogue",choices=[],event="read_and_return"),TOKEN)
            self.assertEqual((c,r["choice"],r["source"]),(200,None,"offline"))
            self.assertIn("书",r["line"])
            self.assertEqual(post(p,b'{"v":1,"v":1}',TOKEN)[0],400)
            self.assertEqual(post(p,b"{"+b" "*1024,TOKEN)[0],413)
            self.assertEqual(post(p,game(chat="PRIVATE"),TOKEN)[0],400)
            self.assertEqual(post(p,game(),TOKEN,"text/plain")[0],415)

    def test_model_http(self):
        with serve(upstream()) as u:
            bridge=rb.Bridge(provider(u,json_schema=True),budget=3)
            with serve(rb.Server(("127.0.0.1",0),bridge)) as s:
                p=s.server_port
                self.assertEqual(post(p,game())[1]["source"],"model")
                u.answer='{"choice":99}'
                self.assertEqual(post(p,game(id=20))[1]["source"],"offline")
                u.answer='{"line":"放回原处就好，省得下回找不着。"}'
                d=game(kind="dialogue",choices=[],event="read_and_return")
                self.assertEqual(post(p,d)[1]["line"],"放回原处就好，省得下回找不着。")
                self.assertEqual(post(p,d)[1]["source"],"offline")
                self.assertEqual(len(u.observed),3)
                self.assertFalse(u.observed[0]["stream"])
                sc=u.observed[0]["response_format"]["json_schema"]["schema"]
                self.assertEqual(sc["properties"]["choice"]["enum"],[0,2])
            bridge.close()

    def test_fast_timeout_single_inflight(self):
        with serve(upstream()) as u:
            u.delay=.40
            b=rb.Bridge(provider(u),deadline=.04)
            with serve(rb.Server(("127.0.0.1",0),b)) as s:
                start=time.monotonic()
                self.assertEqual(post(s.server_port,game())[1]["source"],"offline")
                self.assertLess(time.monotonic()-start,.30)
                self.assertEqual(post(s.server_port,game(id=2))[1]["source"],"offline")
            self.assertEqual(len(u.observed),1)
            b.close()

if __name__ == "__main__":
    unittest.main()
