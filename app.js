// the mods website of pixel inferno. everything from players is only ever put on the page as text (textContent), never as html
"use strict";
const $ = id => document.getElementById(id);
function el(tag, props = {}, ...kids) { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; }
let mods = [], me = null, boss = false;
const DB = "folder,name,maker,about,version,body";

// ---- read a mod, the same way the game does it
function readMod(text) {
  const parts = [{ kind: "", v: {} }];
  for (let l of text.split("\n")) {
    l = l.split("#")[0].replace(/[^ -~]/g, "").trim().toLowerCase(); if (!l) continue;
    if (l[0] === "[") { parts.push({ kind: l.slice(1).split("]")[0].trim(), v: {} }); continue; }
    const q = l.indexOf("="); if (q < 0) continue; const k = l.slice(0, q).trim(); if (!Object.hasOwn(parts.at(-1).v, k)) parts.at(-1).v[k] = l.slice(q + 1).trim();
  }
  return parts;
}
function color(s) { if (!s) return null; const m = /^(\d+) +(\d+) +(\d+)/.exec(s); if (m) return m.slice(1, 4).map(n => Math.min(255, +n)); return null; }
const rgb = c => `rgb(${c.join(",")})`;
const FIRES = { orange: [[150, 30, 20], [255, 130, 30], [255, 226, 130]], blue: [[20, 50, 150], [50, 150, 255], [200, 244, 255]], pink: [[130, 20, 100], [255, 80, 180], [255, 214, 240]], green: [[10, 90, 60], [60, 210, 130], [214, 255, 210]], sakura: [[160, 60, 100], [255, 150, 190], [255, 236, 244]], purple: [[60, 20, 130], [150, 80, 255], [234, 210, 255]], ice: [[40, 100, 160], [130, 214, 255], [240, 252, 255]], gold: [[140, 80, 10], [255, 196, 40], [255, 250, 190]], rainbow: [[255, 60, 90], [255, 210, 60], [90, 230, 255]] };
const WORDS = {
  weapon: "of tier range spread heat rate life size power swirl push recoil shake bright wait color fire about price forge", "new weapon": "name like tier range spread heat rate life size power swirl push recoil shake bright wait color fire about price forge",
  material: "of color strong burns tier", ground: "of color", fire: "of dark middle bright", character: "of name color shine shadow line face", rules: "speed health loot reach light swim monsters heat draw" };
function problems(text) {
  const p = readMod(text), r = [];
  if (/[^\t\n\r -~]/.test(text)) r.push("only normal letters and signs are allowed (no accents, no emojis)");
  if (!p[0].v.name) r.push("write a line with: name = ..."); if (!p[0].v.by) r.push("write a line with: by = your name"); if (!p[0].v.about) r.push("write a line with: about = what the mod does");
  if (p.length < 2) r.push("the mod does not change anything yet. add a part, for example [weapon]");
  for (const q of p.slice(1)) {
    const w = Object.hasOwn(WORDS, q.kind) && WORDS[q.kind].split(" "); if (!w) { r.push(`the game doesn't know [${q.kind}]`); continue; }
    for (const k of Object.keys(q.v)) { if (!w.includes(k)) r.push(`[${q.kind}] has no "${k}"`);
      else if (["color", "dark", "middle", "bright", "shine", "shadow", "line", "face"].includes(k) && !(k === "bright" && q.kind.includes("weapon")) && !color(q.v[k])) r.push(`"${q.v[k]}" is not a color. write it like 255 120 0`);
      else if (k === "fire" && !Object.hasOwn(FIRES, q.v[k])) r.push(`there is no fire called ${q.v[k]}`); }
    if (w.includes("of") && !q.v.of) r.push(`[${q.kind}] needs a line with: of = ...`); if (q.kind === "new weapon" && !q.v.name) r.push("a new weapon needs a name");
  }
  return r.slice(0, 8);
}

// ---- a small pixel picture for every mod, made from its own colors
function picture(body, seed) {
  const W = 80, H = 40, c = el("canvas", { width: W, height: H }), x = c.getContext("2d"), parts = readMod(body); let n = 7; for (const k of seed) n = (n * 31 + k.charCodeAt(0)) >>> 0;
  const rnd = () => (n = (n * 1664525 + 1013904223) >>> 0) / 4294967296, find = (k, of) => parts.find(p => p.kind === k && (!of || p.v.of === of));
  let f = FIRES.orange; const own = find("fire"), gun = parts.find(p => p.kind.includes("weapon") && Object.hasOwn(FIRES, p.v.fire ?? "")); if (own) f = ["dark", "middle", "bright"].map((k, i) => color(own.v[k]) ?? f[i]); else if (gun) f = FIRES[gun.v.fire];
  const ground = (of, d) => color(find("ground", of)?.v.color) ?? d, grass = ground("grass", [62, 122, 48]), sea = ground("sea", [34, 74, 140]), sand = ground("beach", [214, 188, 130]);
  const dot = (px, py, q) => { x.fillStyle = rgb(q); x.fillRect(px, py, 1, 1); }, dim = (q, a) => q.map(v => Math.round(v * a));
  for (let py = 0; py < H; py++) for (let px = 0; px < W; px++) { const s = 58 + 5 * Math.sin(py * 0.23 + (n % 7)) + 2 * Math.sin(py * 0.7); dot(px, py, dim(px > s + 5 ? sea : px > s ? sand : grass, 0.78 + 0.22 * rnd())); }
  for (let k = 0; k < 9; k++) { const tx = 3 + rnd() * 46 | 0, ty = 3 + rnd() * 30 | 0; for (let a = -3; a <= 3; a++) for (let b = -3; b <= 3; b++) if (a * a + b * b < 10) dot(tx + a, ty + b, dim(grass, 0.45 + 0.12 * rnd() - 0.03 * b)); }
  const who = find("character"), draw = parts.some(p => p.kind === "rules" && p.v.draw);
  if (who || draw) { // a mod about characters: the smiley, with a pencil if you can draw
    const y = color(who?.v.color) ?? [255, 206, 70], o = color(who?.v.line) ?? [122, 72, 6], w = color(who?.v.shine) ?? [255, 250, 200], i = color(who?.v.face) ?? [52, 28, 8];
    for (let b = -9; b <= 9; b++) for (let a = -9; a <= 9; a++) { const q = a * a + b * b; if (q < 84) dot(28 + a, 20 + b, q > 62 ? o : a + b < -8 ? w : draw && a > 2 && b > 2 ? f[1] : y); }
    for (const [a, b, l, t] of [[-4, -3, 2, 3], [3, -3, 2, 3], [-3, 3, 1, 1], [3, 3, 1, 1], [-2, 4, 5, 1]]) { x.fillStyle = rgb(i); x.fillRect(28 + a, 20 + b, l, t); }
    if (draw) for (let k = 0; k < 16; k++) for (let t = -1; t <= 1; t++) dot(35 + k, 27 - k + t, k < 2 ? [52, 28, 8] : k < 4 ? [250, 214, 178] : k > 13 ? [255, 110, 140] : [70, 160, 255]);
    return c;
  }
  const cx = 26, cy = 32; for (let py = 0; py < 30; py++) { const w = Math.max(0.4, (py < 6 ? 5 + py * 0.6 : 8.6 * (1 - (py - 6) / 24)) + 1.1 * Math.sin(py * 0.7 + n % 5)); for (let px = -10; px <= 10; px++) { const h = 1 - Math.abs(px) / (w + 0.01) - py / 70; if (h > 0 && rnd() < 0.55 + h * 2) dot(cx + px, cy - py, h > 0.55 ? f[2] : h > 0.22 ? f[1] : f[0]); } }
  for (let k = 0; k < 26; k++) dot(cx - 16 + rnd() * 32 | 0, rnd() * 26 | 0, f[1 + (rnd() * 2 | 0)]);
  return c;
}

// ---- talk to the server
async function ask(path, { method = "GET", body, token, again = true } = {}) {
  let r; try { r = await fetch(URL_ + path, { method, headers: { apikey: KEY, ...(body ? { "Content-Type": "application/json" } : {}), ...(token ? { Authorization: "Bearer " + token } : {}) }, body: body ? JSON.stringify(body) : undefined }); } catch { throw Error("no connection. try again"); }
  const t = await r.text(); let j = null; try { j = t ? JSON.parse(t) : null; } catch { }
  if (r.status === 401 && token && again && await renew()) return ask(path, { method, body, token: me.token, again: false });
  if (!r.ok) { const e = Error(j?.message || j?.msg || "this did not work. try again later"); e.status = r.status; e.code = j?.code; throw e; } return j;
}
function keep(s) { me = s?.access_token ? { token: s.access_token, refresh: s.refresh_token, end: Date.now() + (s.expires_in - 60) * 1000 } : null; try { me ? localStorage.setItem("pinf", JSON.stringify(me)) : localStorage.removeItem("pinf"); } catch { } }
let renewing = null;
function renew() { return renewing ??= (async () => { try { keep(await ask("/auth/v1/token?grant_type=refresh_token", { method: "POST", body: { refresh_token: me.refresh } })); return true; } catch (e) { if (e.status) { keep(null); boss = false; } return false; } finally { renewing = null; } })(); }
async function mine(path, body) { if (me && Date.now() > me.end) await renew(); if (!me) { show(); throw Error("sign in again"); } return ask(path, { method: body ? "POST" : "GET", body, token: me.token }); }

async function loadMods() {
  const r = []; try { const t = await (await fetch("mods/list.txt")).text(); await Promise.all(t.split("\n").map(async (l, k) => { const p = l.trim().split("|"); if (p.length < 5) return; const q = await fetch("mods/" + encodeURIComponent(p[0]) + "/mod.txt"); if (q.ok) r[k] = { folder: p[0], name: p[1], maker: p[2], version: p[3], about: p[4], body: await q.text() }; })); } catch { }
  let sad = ""; try { const own = await ask(`/rest/v1/mods?select=${DB}&order=changed.desc&limit=250`); r.unshift(...own.filter(m => !r.some(o => o?.folder === m.folder))); } catch (e) { if (e.status !== 404) sad = "the mods from players can't be loaded right now."; }
  mods = r.filter(Boolean); $("listNote").textContent = sad; drawList(); show();
}
function drawList() {
  const q = $("search").value.trim().toLowerCase(), got = mods.filter(m => (m.name + " " + m.maker + " " + m.about).toLowerCase().includes(q));
  $("list").replaceChildren(...got.map(m => { const a = el("a", { className: "card", href: "#mod/" + encodeURIComponent(m.folder) }); a.append(picture(m.body, m.folder), el("div", {}, el("b", { textContent: m.name }), el("span", { className: "soft", textContent: "by " + (m.maker || "somebody") }), el("p", { textContent: m.about }))); return a; }));
  if (!got.length && mods.length) $("list").append(el("p", { textContent: "no mod with this word" }));
}
function changes(body) {
  const u = el("ul", { className: "changes" });
  for (const p of readMod(body).slice(1)) { const li = el("li"), title = p.kind === "rules" ? "rules" : p.kind + " " + (p.v.of ?? p.v.name ?? ""); li.append(el("b", { textContent: title }), " ");
    for (const [k, v] of Object.entries(p.v)) { if (k === "of" || (k === "name" && p.kind !== "character")) continue; const c = color(v); li.append(el("br"), el("span", { className: "soft", textContent: k + ": " })); if (c) { const d = el("span", { className: "dot" }); d.style.background = rgb(c); li.append(d); } else li.append(v); }
    u.append(li); }
  return u;
}
function drawMod(folder) {
  const s = $("page-mod"), m = mods.find(m => m.folder === folder); if (!m) { s.replaceChildren(el("p", { textContent: mods.length ? "this mod is not here (anymore)." : "looking for the mod ..." }), el("a", { href: "#mods", textContent: "all mods" })); return; }
  const get = el("button", { textContent: "download (zip)" }); get.onclick = () => save(m.folder + ".zip", zip(m.folder + "/mod.txt", m.body));
  s.replaceChildren(el("h1", { textContent: m.name }), el("div", { className: "big" }, picture(m.body, m.folder)), el("p", { textContent: m.about }), el("p", { className: "soft", textContent: "by " + (m.maker || "somebody") + (m.version ? ", version " + m.version : "") }), get, el("a", { className: "button plain", href: "#help", textContent: "how to use it" }), el("h2", { textContent: "what it changes" }), changes(m.body), el("details", {}, el("summary", { textContent: "show the text" }), el("pre", { textContent: m.body })));
}

// ---- a zip with one file in it (not packed smaller, it is only text)
function zip(name, text) {
  const e = new TextEncoder(), n = e.encode(name), d = e.encode(text); let crc = ~0; for (const b of d) { crc ^= b; for (let k = 0; k < 8; k++) crc = crc >>> 1 ^ (crc & 1 ? 0xEDB88320 : 0); } crc = ~crc >>> 0;
  const out = new Uint8Array(30 + n.length + d.length + 46 + n.length + 22), v = new DataView(out.buffer); let a = 0; const w2 = q => { v.setUint16(a, q, true); a += 2; }, w4 = q => { v.setUint32(a, q, true); a += 4; }, put = q => { out.set(q, a); a += q.length; };
  const both = () => { w2(20); w2(0); w2(0); w2(0); w2(0x5A21); w4(crc); w4(d.length); w4(d.length); w2(n.length); w2(0); };
  w4(0x04034b50); both(); put(n); put(d); const c = a; w4(0x02014b50); w2(20); both(); w2(0); w2(0); w2(0); w4(0); w4(0); put(n); const size = a - c; w4(0x06054b50); w2(0); w2(0); w2(1); w2(1); w4(size); w4(c); w2(0); return out;
}
function save(name, data) { const u = URL.createObjectURL(new Blob([data])), a = el("a", { href: u, download: name }); document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(u), 9999); }

// ---- sign in and send
function say(id, text, good) { $(id).textContent = text; $(id).classList.toggle("good", !!good); }
async function busy(b, id, f) { b.disabled = true; say(id, "one moment ...", true); try { await f(); } catch (e) { say(id, e.message); } b.disabled = false; }
let mail = "";
$("mailForm").onsubmit = e => { e.preventDefault(); mail = $("mail").value.trim().toLowerCase(); busy(e.submitter, "signMsg", async () => { try { await ask("/auth/v1/otp", { method: "POST", body: { email: mail, create_user: true } }); } catch (x) { throw x.status === 429 ? Error("too many codes. wait a bit and try again") : x; } $("mailForm").hidden = true; $("codeForm").hidden = false; $("code").value = ""; $("code").focus(); say("signMsg", "we sent you a code. look in the spam folder too", true); }); };
$("codeForm").onsubmit = e => { e.preventDefault(); busy(e.submitter, "signMsg", async () => { try { keep(await ask("/auth/v1/verify", { method: "POST", body: { type: "email", email: mail, token: $("code").value.replace(/\D/g, "") } })); } catch (x) { throw x.status === 403 ? Error("this code is wrong or too old") : x; } mailAgain(); await look(); show(); }); };
function mailAgain() { $("mailForm").hidden = false; $("codeForm").hidden = true; say("signMsg", ""); }
$("otherMail").onclick = mailAgain;
$("signOut").onclick = () => { const t = me?.token; keep(null); boss = false; if (t) ask("/auth/v1/logout?scope=local", { method: "POST", token: t, again: false }).catch(() => { }); show(); };
async function look() { boss = false; if (me) try { boss = await mine("/rest/v1/rpc/is_mod_boss", {}) === true; } catch { } $("checkLink").hidden = !boss; }

const slug = s => s.toLowerCase().replace(/[^a-z0-9 _-]/g, "").replace(/^[ _-]+|[ _-]+$/g, "").slice(0, 40).trim(); let ownFolder = false;
function formNow() { const t = $("body").value, bad = t.trim() ? problems(t) : []; if (!ownFolder) $("folder").value = slug(readMod(t)[0].v.name ?? ""); $("problems").replaceChildren(...bad.map(b => el("li", { textContent: b }))); $("send").disabled = !t.trim() || !!bad.length || !$("folder").value.trim(); $("preview").replaceChildren(...(t.trim() && !bad.length ? [el("div", { className: "big" }, picture(t, $("folder").value))] : [])); }
$("body").oninput = formNow; $("folder").oninput = () => { ownFolder = !!$("folder").value; formNow(); };
$("file").onchange = async () => { const f = $("file").files[0]; if (!f) return; if (f.size > 20000) { say("sendMsg", "this file is too big for a mod"); return; } $("body").value = (await f.text()).replace(/^\uFEFF/, "").replace(/\r/g, ""); say("sendMsg", ""); formNow(); };
$("modForm").onsubmit = e => { e.preventDefault(); busy($("send"), "sendMsg", async () => { await mine("/rest/v1/rpc/send_mod", { p_folder: $("folder").value.trim(), p_body: $("body").value }); $("modForm").reset(); ownFolder = false; formNow(); say("sendMsg", "sent! it is online when somebody has looked at it", true); await drawMine(); }).then(formNow); };
const STATE = { waiting: "waits for a yes", yes: "online", no: "not accepted" };
async function drawMine() {
  const box = $("mine"); let r; try { r = await mine(`/rest/v1/mod_uploads?select=${DB},state,note,rev&order=sent_at.desc${boss ? "&limit=100" : ""}`); } catch (e) { box.replaceChildren(el("p", { textContent: e.status === 404 ? "uploads are not open yet. come back soon" : e.message })); return; }
  box.replaceChildren(...(r.length ? r.map(m => { const d = el("div", { className: "box" }), edit = el("button", { className: "plain", textContent: "change" }), del = el("button", { className: "plain", textContent: "delete" }); edit.onclick = () => { $("body").value = m.body; $("folder").value = m.folder; ownFolder = true; formNow(); $("body").focus(); };
    let sure = false; del.onclick = async () => { if (!sure) { sure = true; del.textContent = "sure? it is gone for everybody"; return; } del.disabled = true; try { await mine("/rest/v1/rpc/remove_mod", { p_folder: m.folder }); await loadMods(); } catch (e) { del.textContent = e.message; } drawMine(); };
    d.append(el("b", { textContent: m.name }), el("p", { className: "soft", textContent: STATE[m.state] + (m.note ? ": " + m.note : "") }), edit, del); return d; }) : [el("p", { className: "soft", textContent: "nothing yet" })]));
}
async function drawWaiting() {
  const box = $("waiting"); let r; try { r = await mine(`/rest/v1/mod_uploads?select=${DB},state,rev&state=eq.waiting&order=sent_at.asc&limit=50`); } catch (e) { box.replaceChildren(el("p", { textContent: e.message })); return; }
  box.replaceChildren(...(r.length ? r.map(m => { const d = el("div", { className: "box" }), note = el("input", { maxLength: 200 }), msg = el("p", { className: "msg" }), yes = el("button", { textContent: "yes, put it online" }), no = el("button", { className: "plain", textContent: "no" }), old = mods.find(o => o.folder === m.folder), bad = problems(m.body);
    const go = async ok => { yes.disabled = no.disabled = true; try { await mine("/rest/v1/rpc/judge_mod", { p_folder: m.folder, p_rev: m.rev, p_yes: ok, p_note: note.value }); await loadMods(); drawWaiting(); } catch (e) { msg.textContent = e.message; yes.disabled = no.disabled = false; } }; yes.onclick = () => go(true); no.onclick = () => go(false);
    d.append(el("h2", { textContent: m.name }), el("p", { textContent: m.about }), el("p", { className: "soft", textContent: "by " + m.maker + ", folder: " + m.folder + (old ? ". this is an update of a mod that is online" : "") }), el("div", { className: "big" }, picture(m.body, m.folder)), ...bad.map(b => el("p", { className: "msg", textContent: "problem: " + b })), changes(m.body), el("details", { open: true }, el("summary", { textContent: "the whole text" }), el("pre", { textContent: m.body })), el("label", {}, "a note for the player (if no: why?)", note), yes, no, msg); return d; }) : [el("p", { textContent: "nothing waits. good job!" })]));
}

// ---- pages
let last = "";
function show() {
  let [p, id] = location.hash.slice(1).split("/"); if (!["mods", "mod", "upload", "help", "check"].includes(p) || (p === "check" && !boss)) p = "mods"; $("checkLink").hidden = !boss;
  for (const s of document.querySelectorAll("main > section")) s.hidden = s.id !== "page-" + p; for (const a of document.querySelectorAll("nav a")) a.hash === "#" + p ? a.setAttribute("aria-current", "page") : a.removeAttribute("aria-current");
  $("signin").hidden = !!me; $("sender").hidden = !me; if (p === "mod") { try { id = decodeURIComponent(id ?? ""); } catch { id = ""; } drawMod(id); } if (p === "upload" && me) drawMine(); if (p === "check") drawWaiting(); if (location.hash !== last) { if (last || p === "mod") scrollTo(0, 0); last = location.hash; }
}
addEventListener("hashchange", show); $("search").oninput = drawList;
try { const s = JSON.parse(localStorage.getItem("pinf")); if (s?.token && s?.refresh) me = s; } catch { }
formNow(); show(); loadMods(); look().then(show);

// ---- the fire at the top: every dot copies the heat from the dot below it
{ const c = $("fire"), x = c.getContext("2d"), W = c.width, H = c.height, h = new Uint8Array(W * H), im = x.createImageData(W, H), P = [[8, 9, 15], [42, 14, 20], [92, 20, 24], [150, 34, 20], [206, 64, 16], [240, 110, 24], [255, 160, 44], [255, 208, 96], [255, 246, 200]];
  const step = () => { for (let k = 0; k < W; k++) h[(H - 1) * W + k] = Math.random() < 0.6 ? 255 : 150; for (let y = 0; y < H - 1; y++) for (let k = 0; k < W; k++) { const s = Math.min(W - 1, Math.max(0, k + (Math.random() < 0.3 ? 1 : 0) - (Math.random() < 0.3 ? 1 : 0))); h[y * W + k] = Math.max(0, h[(y + 1) * W + s] - Math.random() * 25); } for (let k = 0; k < W * H; k++) { const q = P[h[k] * 9 >> 8]; im.data.set([q[0], q[1], q[2], 255], k * 4); } x.putImageData(im, 0, 0); };
  for (let k = 0; k < 70; k++) step(); if (!matchMedia("(prefers-reduced-motion: reduce)").matches) setInterval(() => { if (!document.hidden && scrollY < 300) step(); }, 55); }
