# a pretend supabase for tests: same addresses and answers as the real one
import json,sys,uuid,time,re,base64,hashlib,struct; from http.server import *; from urllib.parse import *
U={};TOK={};REF={};DB={};LOG=[];CTL={"down":0,"slow":0}
ROOMS={}; WS=dict(joined=0,msgs=0)
class H(BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(s,*a): pass
    def out(s,c,o):
        b=b"" if o is None else json.dumps(o).encode(); s.send_response(c); s.send_header("Content-Length",str(len(b))); s.end_headers(); s.wfile.write(b)
    def sess(s,u):
        a,r="A"+uuid.uuid4().hex,"R"+uuid.uuid4().hex; TOK[a]=u; REF[r]=u; return dict(access_token=a,refresh_token=r,expires_in=3600,token_type="bearer",user=dict(id=U[u],email=u))
    def line(s): # lobbies: a websocket that gives every message to the others in the same room
        s.close_connection=True; key=s.headers["Sec-WebSocket-Key"]; s.wfile.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+base64.b64encode(hashlib.sha1((key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()+"\r\n\r\n").encode()); s.wfile.flush(); mine=set(); part=b""
        def send(o,op=129):
            d=o if isinstance(o,bytes) else json.dumps(o).encode(); n=len(d); s.wfile.write((struct.pack("!BB",op,n) if n<126 else struct.pack("!BBH",op,126,n) if n<65536 else struct.pack("!BBQ",op,127,n))+d); s.wfile.flush()
        try:
            while True:
                h=s.rfile.read(2)
                if len(h)<2: break
                n=h[1]&127; n=struct.unpack("!H",s.rfile.read(2))[0] if n==126 else struct.unpack("!Q",s.rfile.read(8))[0] if n==127 else n; m=s.rfile.read(4) if h[1]&128 else b"\0"*4; d=bytes(b^m[k&3] for k,b in enumerate(s.rfile.read(n))); op=h[0]&15
                if op==8: break
                if op==9: send(d,138); continue
                if op>2: continue
                part+=d
                if not h[0]&128: continue
                j=json.loads(part); part=b""; t=j["topic"]
                if j["event"]=="phx_join": ROOMS.setdefault(t,[]).append(send); mine.add(t); WS["joined"]+=1
                if j["event"]=="broadcast":
                    WS["msgs"]+=1
                    for o in ROOMS.get(t,[]):
                        if o is not send: o(dict(ref=None,event="broadcast",payload=j["payload"],topic=t))
                else: send(dict(ref=j["ref"],event="phx_reply",payload=dict(status="ok",response={}),topic=t))
        except OSError: pass
        for t in mine: ROOMS[t].remove(send)
    def go(s):
        if s.headers.get("Upgrade","").lower()=="websocket": return s.line()
        n=int(s.headers.get("Content-Length") or 0); b=s.rfile.read(n); p=urlparse(s.path); q=dict(parse_qsl(p.query)); j=json.loads(b) if b else {}; LOG.append(s.command+" "+p.path)
        if p.path=="/ctl": CTL.update({k:float(v) for k,v in q.items() if k in CTL}); 
        if p.path=="/ctl" and "expire" in q: TOK.clear(); REF.clear() 
        if p.path=="/ctl": return s.out(200,dict(rows={k[1]:dict(rev=v["rev"],deleted=v["deleted"],n=len(v["data"])) for k,v in DB.items()},users=len(U),log=len(LOG),lobby=WS))
        if CTL["down"]: return s.out(503,{})
        if CTL["slow"]: time.sleep(CTL["slow"])
        if s.headers.get("apikey")!="sb_publishable_test": return s.out(401,{})
        if p.path=="/auth/v1/otp": return s.out(422 if "bad" in j["email"] else 200,{})
        if p.path=="/auth/v1/verify":
            if j["token"]!="123456" or j["type"]!="email": return s.out(403,dict(error_code="otp_expired"))
            U.setdefault(j["email"],str(uuid.uuid4())); return s.out(200,s.sess(j["email"]))
        if p.path=="/auth/v1/token":
            u=REF.pop(j["refresh_token"],None); return s.out(200,s.sess(u)) if u else s.out(400,{})
        a=(s.headers.get("Authorization") or "")[7:]; u=TOK.get(a)
        if not u: return s.out(401,{})
        if p.path=="/auth/v1/logout": return s.out(204,None)
        if p.path=="/rest/v1/rpc/delete_my_account":
            for k in [k for k in DB if k[0]==U[u]]: del DB[k]
            del U[u]; return s.out(204,None)
        if p.path!="/rest/v1/saves": return s.out(404,{})
        me=U[u]; nm=q.get("name","")[3:]; rows=[v for k,v in DB.items() if k[0]==me and (not nm or k[1]==nm) and ("rev" not in q or str(v["rev"])==q["rev"][3:])]
        pick=lambda v:{c:v[c] for c in q["select"].split(",")}
        if s.command=="POST":
            assert re.match(r'^(characters[.]txt|(survival|limitless)_[A-Za-z0-9 ()_-]{1,60}[.]sav)$',j["name"]) and set(j)<={"name","hash","size","data","deleted"}
            if (me,j["name"]) in DB: return s.out(409,{})
            DB[me,j["name"]]=v=dict(j,rev=1,updated_at=time.strftime("%Y-%m-%dT%H:%M:%S.123456+00:00",time.gmtime())); return s.out(201,[pick(v)])
        if s.command=="PATCH":
            assert set(j)<={"hash","size","data","deleted"}
            for v in rows: v.update(j); v["rev"]+=1; v["updated_at"]=time.strftime("%Y-%m-%dT%H:%M:%S+00:00",time.gmtime())
        return s.out(200,[pick(v) for v in rows])
    do_GET=do_POST=do_PATCH=go
ThreadingHTTPServer(("127.0.0.1",int(sys.argv[1])),H).serve_forever()
