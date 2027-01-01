#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2027 PD2EMC
# WaveX's Channel Manager (one HTML file, https://wavexradio.com/dm32/manager) with what this firmware has more:
# - TETRA channels (PR #332): a mode to pick, receive only, network or direct mode (record byte 27 = 9, byte 35 bit 0:
#   src/chans.h)
# - two rows in Settings > Display & sound (PR #270): Volume range (x[50] bits 6-7) and Big caller (x[45] bit 7)
# On a WaveX without them a TETRA channel is a receive-only FM one, and the two rows do nothing. Every place it
# changes must be there exactly once (or as often as said): a version that differs is refused, nothing is written.
#   python3 tools/channel_manager_tetra.py                            downloads WaveX's newest page into build/ and
#                                                                     makes the one with -tetra in its name beside it
#   python3 tools/channel_manager_tetra.py <the page> <the new page>  from a page already here
# Inside the page the mode stays 1009, as the original keeps a mode it doesn't know ("Other (9)"): a project saved by one
# opens in the other.
import os, re, sys, urllib.parse, urllib.request

SITE = "https://wavexradio.com/dm32/manager"

EDITS = [
 # what it is, for who opens the file or sends a report
 (re.compile(r'(?m)^  Build (?=20\d\d-)'), '  Changed 2027-01-02 by PD2EMC: TETRA channels, Volume range and Big caller (tools/channel_manager_tetra.py of github.com/javastraat/wavex-dm32).\n  Build '),
 ('<title>WaveX Channel Manager: DM-32</title>', '<title>WaveX Channel Manager + TETRA: DM-32</title>'),
 (re.compile(r'(?<=WX\.TOOL_VERSION = ")([^"+]+)(?=";)'), r'\1 + TETRA'),	# (whatever its version is)
 ('.md8{background:#ffd166}', '.md8{background:#ffd166}.md1009{background:#ff6b6b}'),
 # the mode
 ('  { v: 8, label: "D-STAR", csv: "D-STAR" }\n];', '  { v: 8, label: "D-STAR", csv: "D-STAR" },\n  { v: 1009, label: "TETRA", csv: "TETRA", rxOnly: true }	// (9 in the record; 1009 here, as a page without TETRA keeps it)\n];\nconst TETRA = 1009, TETRA_LO = 380000000, TETRA_HI = 470000000;	// (tetra_view.c: what the radio takes)\nconst isOwn = m => (m >= 1 && m <= 8) || m === TETRA;	// a mode with settings of its own\nconst isOther = m => m >= 1000 && m !== TETRA;'),
 ('const isAnalog = v => v === 0 || v === 100 || v === 101 || v >= 1000;', 'const isAnalog = v => v === 0 || v === 100 || v === 101 || isOther(v);'),
 ('    case "name": case "rx": case "mode": case "sq": case "skip": return true;', '    case "name": case "rx": case "mode": return true;\n    case "sq": case "skip": return mode !== TETRA;	// (no squelch, and scans pass it by)'),
 ('    case "rxTone": case "txTone": return mode === 0 || mode >= 1000;', '    case "rxTone": case "txTone": return mode === 0 || isOther(mode);'),
 ('return gate !== false && mode >= 1 && mode <= 8;	// 1.7', 'return gate !== false && isOwn(mode);	// 1.7'),
 ('      if (r.name.length > LIM.chName) push("error", "Name longer than 14 characters.", "name");', '      if (r.mode === TETRA && r.rx && (r.rx < TETRA_LO || r.rx > TETRA_HI)) push("warn", "TETRA: the radio listens from 380 to 470 MHz.", "rx");\n      if (r.name.length > LIM.chName) push("error", "Name longer than 14 characters.", "name");'),
 ('Object.assign(WX, { chanSig, isAirband,', 'Object.assign(WX, { TETRA, isOwn, isOther, chanSig, isAirband,'),
 # its own setting
 ('const dig = r => r && r.mode >= 1 && r.mode <= 8 ? r.mode : 0;', 'const TETRA = WX.TETRA;\nconst dig = r => r && WX.isOwn(r.mode) ? r.mode : 0;'),
 ('// ---- D-STAR: route 0 the radio\'s,', '// ---- TETRA: a network\'s carrier, or direct mode (chmode.c chm_tetra_direct) ----\nconst tetraDirect = r => { const R = raw(r); return R.on && dig(r) === TETRA && !!(R.xb[0] & 1); };\nconst setTetraDirect = (r, d) => change(r, R => { R.xb[0] = (R.xb[0] & 0xFE) | (d ? 1 : 0); });\n// ---- D-STAR: route 0 the radio\'s,'),
 ('  const p = { mode: m }, was = dig(r), now = m >= 1 && m <= 8 ? m : 0;', '  const p = { mode: m }, was = dig(r), now = WX.isOwn(m) ? m : 0;\n  // receive only: no TX; another mode gets back the TX the channel had here (one read from the radio had none)\n  if (now === TETRA) p.tx = 0; else if (was === TETRA && !r.tx && r.was && r.was.tx) p.tx = r.was.tx === r.was.rx ? r.rx : r.was.tx;'),
 ('  const keep = { mode: r.mode, tg: r.tg,', '  const keep = { mode: r.mode, rx: r.rx, tx: r.tx, tg: r.tg,'),
 ('  8: ["dsroute", "dsrpt", "dsur", "dsref"]\n};', '  8: ["dsroute", "dsrpt", "dsur", "dsref"],\n  [TETRA]: ["tnet"]\n};'),
 ('"dsroute", "dsrpt", "dsur", "dsref"]);	// kept with', '"dsroute", "dsrpt", "dsur", "dsref", "tnet"]);	// kept with'),
 ('case "dsref": return "Reflector";\n  }\n  return k;', 'case "dsref": return "Reflector";\n    case "tnet": return "Listen to";\n  }\n  return k;'),
 ('(not on Direct). Only numbered reflectors.";\n', '(not on Direct). Only numbered reflectors.";\n    case "tnet": return "Network: the carrier of a TETRA network. Direct mode: radios that talk to each other without a network.";\n'),
 ('    case "dsref": return dsReflText(dsRefl(r)) || "None";\n', '    case "dsref": return dsReflText(dsRefl(r)) || "None";\n    case "tnet": return tetraDirect(r) ? "Direct mode" : "Network";\n'),
 ('const CHOICES = {\n', 'const CHOICES = {\n  tnet: [[false, "Network"], [true, "Direct mode"]],\n'),
 ('const choiceValue = (k, r) => k === "sel"', 'const choiceValue = (k, r) => k === "tnet" ? tetraDirect(r) : k === "sel"'),
 ('    return k === "sel" || k === "canonly" ? false :', '    return k === "sel" || k === "canonly" || k === "tnet" ? false :'),
 ('    case "canonly": return /^(this|', '    case "tnet": if (/^(direct|direct mode|dmo)$/i.test(t)) return true; if (/^(network|net|tmo)$/i.test(t)) return false; throw new Error("TETRA: Network or Direct");\n    case "canonly": return /^(this|'),
 ('    case "dsref": return setDsRefl(r, v);\n', '    case "dsref": return setDsRefl(r, v);\n    case "tnet": return setTetraDirect(r, !!v);\n'),
 ('    case CHM.DSTAR: {\n      const rt', '    case TETRA: if (tetraDirect(r)) out.push("Direct mode"); break;\n    case CHM.DSTAR: {\n      const rt'),
 ('  DS_DIRECT, dsRoute, setDsRoute,', '  tetraDirect, setTetraDirect, DS_DIRECT, dsRoute, setDsRoute,'),
 # Settings
 ('"off":1906,"values":["On","Off"],"bits":[6,1]}],"groups"', '"off":1906,"values":["On","Off"],"bits":[6,1]},{"id":87,"key":"SET_BIGCALL","name":"Big caller","n":2,"def":0,"off":1906,"values":["Off","On"],"bits":[7,1]},{"id":88,"key":"SET_VOLRANGE","name":"Volume range","n":4,"def":0,"off":1911,"values":["Loud","Mid","Low","Indoor"],"bits":[6,2]}],"groups"'),
 ('"rows":[28,43,15,44,64,18,17,27,45,84,72,71,86]', '"rows":[28,43,15,44,64,18,17,27,45,84,88,72,71,86,87]'),
 # the radio's bytes
 ('  p32(img, o + 14, r.rx); p32(img, o + 18, r.tx);', '  p32(img, o + 14, r.rx); p32(img, o + 18, r.mode === WX.TETRA ? 0 : r.tx);'),
 ('  const own = dg >= 1 && dg <= 8 && r[28]', '  const own = dg >= 1 && dg <= 9 && r[28]'),
 # files
 ('  const o = t.match(/^OTHER (\\d+)$/);', '  if (/^(TETRA|TETRA RX|OTHER 9)$/.test(t)) return { mode: WX.TETRA };	// (OTHER 9: a file of the page without TETRA)\n  const o = t.match(/^OTHER (\\d+)$/);'),
 ('dsroute: "Route", dsrpt: "Repeater", dsur: "To (UR)", dsref: "Reflector" };\nfunction modeVals', 'dsroute: "Route", dsrpt: "Repeater", dsur: "To (UR)", dsref: "Reflector", tnet: "Route" };\nfunction modeVals'),
 ('dsroute: get("route"), dsrpt: get("rpt"), dcc:', 'dsroute: get("route"), tnet: get("route"), dsrpt: get("rpt"), dcc:'),
 ('  const rec = { name: cut, rx, tx, mode, wide: !narrow };\n  if (mode === 0 || mode >= 1000) {', '  const rec = { name: cut, rx, tx: mode === WX.TETRA ? 0 : tx, mode, wide: !narrow };\n  if (mode === 0 || WX.isOther(mode)) {'),
 ('  if (mode >= 1 && mode <= 8) modeVals(rec, modeColumns', '  if (WX.isOwn(mode)) modeVals(rec, modeColumns'),
 ('|M17|D-STAR|Other \\d+)\\b/i);', '|M17|D-STAR|TETRA|Other \\d+)\\b/i);'),
 ('  const rec = { name: "", rx, tx, mode, wide: !/^(NFM|NAM)$/.test(md) };', '  const rec = { name: "", rx, tx: mode === WX.TETRA ? 0 : tx, mode, wide: !/^(NFM|NAM)$/.test(md) };'),
 ('  if (mode === 0 || mode >= 1000) { rec.rxTone = rt; rec.txTone = tt; }', '  if (mode === 0 || WX.isOther(mode)) { rec.rxTone = rt; rec.txTone = tt; }'),
 ('  if (wx && mode >= 1 && mode <= 8) modeVals(rec, tokensIn', '  if (wx && WX.isOwn(mode)) modeVals(rec, tokensIn'),
 ('  if (m === 8) { if ((v = C.dsRoute(r))) out.push("ROUTE="', '  if (C.tetraDirect(r)) out.push("ROUTE=DIRECT");\n  if (m === 8) { if ((v = C.dsRoute(r))) out.push("ROUTE="'),
 ('dsroute: w(/\\bROUTE=(\\S+)/i), dsrpt:', 'dsroute: w(/\\bROUTE=(\\S+)/i), tnet: w(/\\bROUTE=(\\S+)/i), dsrpt:'),
 ('String.fromCharCode(64 + C.dsRoute(c))) : "";\n  return [e("id"', 'String.fromCharCode(64 + C.dsRoute(c))) : C.tetraDirect(c) ? "Direct" : "";\n  return [e("id"'),
 ('const c = st.recs[id], m = c.mode, an = m === 0 || m >= 1000;', 'const c = st.recs[id], m = c.mode, an = m === 0 || WX.isOther(m);'),
 ('  const an = c.mode === 0 || c.mode >= 1000 || c.mode === 100', '  const an = c.mode === 0 || WX.isOther(c.mode) || c.mode === 100'),
 # (Memories and the radio's Repeaters hold FM: a TETRA channel isn't copied there as FM)
 ('rxTone: r.mode === 0 || r.mode >= 1000 ? r.rxTone : 0, txTone: r.mode === 0 || r.mode >= 1000 ? r.txTone : 0', 'rxTone: r.mode === 0 || WX.isOther(r.mode) ? r.rxTone : 0, txTone: r.mode === 0 || WX.isOther(r.mode) ? r.txTone : 0'),
 ('chans.filter(c => c.rec.mode === 0 || c.rec.mode >= 1000)', 'chans.filter(c => c.rec.mode === 0 || WX.isOther(c.rec.mode))'),
 ('recs.filter(r => r.mode === 0 || r.mode >= 1000).map(WX.memFit)', 'recs.filter(r => r.mode === 0 || WX.isOther(r.mode)).map(WX.memFit)'),
 ('rows.filter(r => r.rec.mode === 0 || r.rec.mode >= 1000)', 'rows.filter(r => r.rec.mode === 0 || WX.isOther(r.rec.mode))'),
 # the screen
 ('if (r.mode >= 1000) o.push({ v: r.mode, label: WX.modeLabel(r.mode) });', 'if (WX.isOther(r.mode)) o.push({ v: r.mode, label: WX.modeLabel(r.mode) });'),
 ('.concat(r0.mode >= 1000 ? [{ v: r0.mode', '.concat(WX.isOther(r0.mode) ? [{ v: r0.mode'),
 ('dg = kind !== "mem" && oneMode && m0 >= 1 && m0 <= 8;', 'dg = kind !== "mem" && oneMode && WX.isOwn(m0);'),
 ('rows.some(r => r.rec.mode >= 1 && r.rec.mode <= 8)) {', 'rows.some(r => WX.isOwn(r.rec.mode))) {'),
 ('m0 === 5 ? "color code, ID" : "my ID"}', 'm0 === 5 ? "color code, ID" : m0 === WX.TETRA ? "direct mode" : "my ID"}'),
 ('    if (m >= 1000) notes.add("A mode from a newer WaveX', '    if (m === WX.TETRA) notes.add("TETRA channels need a WaveX with TETRA: without it the radio takes this for a receive-only FM channel.");\n    if (WX.isOther(m)) notes.add("A mode from a newer WaveX'),
 ('case "dsroute": case "vw": pick(k); break;', 'case "dsroute": case "vw": case "tnet": pick(k); break;'),
 ('esc(prob.length ? prob[0][1] : "Empty: the radio', 'esc(prob.length ? prob[0][1] : m === WX.TETRA ? C.help("tnet", r0) : "Empty: the radio'),
 ('targets = rows.filter(r => r.rec.mode >= 1 && r.rec.mode <= 8), patches', 'targets = rows.filter(r => WX.isOwn(r.rec.mode)), patches'),
 ('      case "sel": case "canonly": p = C.set(k, r, raw === "true"); break;', '      case "sel": case "canonly": case "tnet": p = C.set(k, r, raw === "true"); break;'),
]

def patch(src, dst):
    t = open(src, encoding="utf-8", newline="").read()
    count = lambda a: len(a.findall(t)) if isinstance(a, re.Pattern) else t.count(a)
    bad = [(a, count(a)) for a, _ in EDITS if count(a) != 1]
    if bad:
        for a, n in bad: print(f"{n} times, not once: {(a.pattern if isinstance(a, re.Pattern) else a)[:110]!r}")
        sys.exit(f"{src} differs from the version this script knows: {dst} not written.")
    for a, b in EDITS: t = a.sub(b, t) if isinstance(a, re.Pattern) else t.replace(a, b)
    open(dst, "w", encoding="utf-8", newline="").write(t)
    print(f"{dst}: {len(EDITS)} changes")

def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"}), timeout=60) as r:
        if not r.url.startswith("https://wavexradio.com/"): sys.exit("Sent on to another site, stopped: " + r.url)
        return r.read()

def download():     # the newest page, as the site's own Channel Manager page links to it
    try:
        links = set(re.findall(r'href="([^"]*/wavex-dm32-channel-manager-[0-9A-Za-z.-]+\.html)"', get(SITE).decode("utf-8", "replace")))
        if len(links) != 1: sys.exit(f"{len(links)} pages to download found on {SITE}, not one: download it there yourself.")
        url = urllib.parse.urljoin(SITE, links.pop())
        page = get(url)
    except OSError as e: sys.exit(f"Not downloaded ({e}): download it yourself from {SITE}")
    if b"WX.TOOL_VERSION" not in page or not page.rstrip().endswith(b"</html>"): sys.exit("That is not a whole Channel Manager page: " + url)
    build = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build")
    os.makedirs(build, exist_ok=True)
    src = os.path.relpath(os.path.join(build, url.rsplit("/", 1)[1]))
    same = os.path.exists(src) and open(src, "rb").read() == page
    if not same: open(src, "wb").write(page)
    print(f"{src}: " + ("the newest already" if same else f"downloaded, {len(page) // 1024} KB"))
    return src

def main():
    if len(sys.argv) == 1:
        src = download()
        patch(src, src[:-len(".html")] + "-tetra.html")
    elif len(sys.argv) == 3: patch(sys.argv[1], sys.argv[2])
    else: sys.exit("channel_manager_tetra.py                            download the newest page, and make ours from it\n"
                   "channel_manager_tetra.py <the page> <the new page>  from a page already here")

main()
