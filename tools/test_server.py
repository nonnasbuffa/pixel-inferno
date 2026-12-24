# a pretend supabase for tests: same addresses and answers as the real one
import os,json,sys,uuid,time,re,base64,hashlib,struct; from http.server import *; from urllib.parse import *
U={};TOK={};REF={};DB={};LOG=[];CTL={"down":0,"slow":0,"noprof":0}
PROF={}; UP={}; MODS={}; SITE=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),"website"); ROOMS={}; WS=dict(joined=0,msgs=0)
class H(BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(s,*a): pass
    def out(s,c,o):
        b=b"" if o is None else json.dumps(o).encode(); s.send_response(c); s.send_header("Content-Length",str(len(b))); s.end_headers(); s.wfile.write(b)
    def site(s,p): # the website, but it talks to this server
        f=os.path.normpath(os.path.join(SITE,unquote(p)[6:] or "index.html"))
        if not f.startswith(SITE) or not os.path.isfile(f): return s.out(404,{})
        b=open(f,"rb").read()
        if f.endswith("config.js"): b=b'const URL_ = location.origin, KEY = "sb_publishable_test";'
        s.send_response(200); s.send_header("Content-Type",dict(html="text/html",js="text/javascript",css="text/css",png="image/png",ttf="font/ttf").get(f.split(".")[-1],"text/plain")); s.send_header("Content-Length",str(len(b))); s.end_headers(); s.wfile.write(b)
    def mods(s,p,q,j,me): # does what supabase/mods.sql does (the real rules are tested with tools/test_mods.sql)
        fn=p.split("/")[-1]; no=lambda t:s.out(400,dict(message=t,code="P0001")); boss=me==U.get("boss@test")
        if s.command=="GET":
            L=MODS if fn=="mods" else {k:v for k,v in UP.items() if v["user"]==me or boss}; r=[v for v in L.values() if all(str(v[k])==q[k][3:] for k in ("folder","state") if k in q)]
            return s.out(200,[{c:v[c] for c in q["select"].split(",")} for v in r])
        if fn=="is_mod_boss": return s.out(200,boss)
        f=j["p_folder"]
        if fn=="remove_mod":
            for L in (MODS,UP):
                if f in L and (boss or L[f]["user"]==me): del L[f]
            return s.out(204,None)
        if fn=="send_mod":
            if f in UP and UP[f]["user"]!=me: return no("this name is taken")
            w=lambda k:(re.findall(r"(?m)^\s*"+k+r"\s*=\s*(.*?)\s*$",j["p_body"])+[""])[0].lower(); UP[f]=dict(folder=f,user=me,name=w("name"),maker=w("by"),about=w("about"),version=w("version"),body=j["p_body"],state="waiting",note="",rev=str(uuid.uuid4())); return s.out(204,None)
        if fn=="judge_mod":
            if not boss: return no("only the boss can do this")
            if UP.get(f,{}).get("rev")!=j["p_rev"]: return no("this mod has changed. load the page again")
            UP[f].update(state="yes" if j["p_yes"] else "no",note=j["p_note"])
            if j["p_yes"]: MODS[f]=dict(UP[f])
            return s.out(204,None)
        return s.out(404,{})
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
        if p.path.startswith("/site/"): return s.site(p.path)
        if p.path=="/ctl" and "mod" in q: MODS[q["mod"]]=dict(folder=q["mod"],user="x",name=q["mod"],maker="anna",about="a mod from a player",version="1",body="name = "+q["mod"]+"\nby = anna\nabout = a mod from a player\n[rules]\nspeed = x1.5\n")
        if p.path=="/ctl": CTL.update({k:float(v) for k,v in q.items() if k in CTL}); 
        if p.path=="/ctl" and "prof" in q: PROF[q["prof"]]=dict(name=q["prof"],head=int(q["head"]),chars=20,secs=int(q["secs"]),mobs=321,bosses=3,which=11,burned=1234567,chests=40,flown=9876543,planets=7,t=time.time())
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
        fn=p.path.split("/")[-1]
        if p.path=="/ctl" or fn not in ("find_profiles","my_profile","send_profile","hide_profile"): pass
        elif CTL.get("noprof"): return s.out(404,{})
        elif fn=="find_profiles": # does what supabase/profiles.sql does
            w=j["p_name"].lower(); r=[v for v in PROF.values() if v["name"].startswith(w)]; r.sort(key=lambda v:(v["name"]!=w,-v["t"])); return s.out(200,[{k:x for k,x in v.items() if k!="t"} for v in r[:20]])
        else:
            u=TOK.get((s.headers.get("Authorization") or "")[7:])
            if not u: return s.out(401,{})
            if fn=="my_profile": return s.out(200,[dict(name=PROF[u]["name"])] if u in PROF else [])
            if fn=="hide_profile": PROF.pop(u,None); return s.out(204,None)
            assert set(j)=={"p_"+k for k in "name head chars secs mobs bosses which burned chests flown planets".split()}
            if any(k!=u and v["name"]==j["p_name"] for k,v in PROF.items()): return s.out(400,dict(message="this name is taken",code="P0001"))
            PROF[u]=dict({k[2:]:v for k,v in j.items()},t=time.time()); return s.out(204,None)
        if p.path=="/rest/v1/mods": return s.mods(p.path,q,j,None)
        a=(s.headers.get("Authorization") or "")[7:]; u=TOK.get(a)
        if not u: return s.out(401,{})
        if p.path=="/auth/v1/logout": return s.out(204,None)
        if p.path=="/rest/v1/rpc/delete_my_account":
            for k in [k for k in DB if k[0]==U[u]]: del DB[k]
            del U[u]; return s.out(204,None)
        if p.path=="/rest/v1/mod_uploads" or p.path.split("/")[-1] in ("is_mod_boss","send_mod","judge_mod","remove_mod"): return s.mods(p.path,q,j,U[u])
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
