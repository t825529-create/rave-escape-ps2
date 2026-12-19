#!/usr/bin/env python3
"""convert.py - converte um projeto GameMaker (2.3+/2024+) em game.bin + tex.bin para o port PS2.

uso: python3 tools/convert.py <proj_dir> <out_dir>

Formato (little-endian). Veja src/data.h / src/data.c.

game.bin
    u32 magic 'GMP2', u32 version(1)
    u32 strtab_size, bytes[strtab_size]   (strings NUL-terminadas; offset 0 == "")
    header: i32 nsprites nobjects nrooms nfonts nscripts nsounds start_room gui_w gui_h game_speed
    sprites, objects, rooms, fonts, scripts, sounds (ver write_* abaixo)
    string ref = u32 offset na strtab, 0xFFFFFFFF = NULL

tex.bin
    16 bytes de cabecalho ('GMTEX'), depois blobs alinhados em 16: pixels 8bpp, paletas RGBA, grades.
"""
import sys, os, re, json, struct, hashlib, math
import numpy as np
from PIL import Image

NULLREF = 0xFFFFFFFF
WARN = []


def warn(msg):
    WARN.append(msg)
    print("AVISO:", msg, file=sys.stderr)


def load_yy(path):
    with open(path, encoding="utf-8") as f:
        t = f.read()
    t = re.sub(r",(\s*[}\]])", r"\1", t)
    return json.loads(t)


def read_code(path):
    if not os.path.isfile(path):
        return ""
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        t = f.read().replace("\r\n", "\n").replace("\r", "\n")
    if t.strip() == "":
        return ""
    return t + "\n"


# ----------------------------------------------------------------------------
class Out:
    def __init__(self):
        self.b = bytearray()

    def u8(self, v): self.b += struct.pack("<B", v & 0xFF)
    def i16(self, v): self.b += struct.pack("<h", int(v))
    def u16(self, v): self.b += struct.pack("<H", int(v))
    def i32(self, v): self.b += struct.pack("<i", int(v))
    def u32(self, v): self.b += struct.pack("<I", int(v) & 0xFFFFFFFF)
    def f32(self, v): self.b += struct.pack("<f", float(v))


class StrTab:
    def __init__(self):
        self.data = bytearray(b"\0")
        self.map = {"": 0}

    def ref(self, s):
        if s is None:
            return NULLREF
        if s in self.map:
            return self.map[s]
        off = len(self.data)
        self.data += s.encode("utf-8") + b"\0"
        self.map[s] = off
        return off


class Tex:
    """acumula blobs de textura com deduplicacao"""

    def __init__(self):
        self.b = bytearray(b"GMTEX\0\0\0\0\0\0\0\0\0\0\0")
        self.cache = {}
        self.pix_bytes = 0
        self.pal_bytes = 0
        self.grid_bytes = 0

    def add(self, data, kind):
        key = (kind, hashlib.md5(data).digest(), len(data))
        if key in self.cache:
            return self.cache[key]
        while len(self.b) % 16:
            self.b.append(0)
        off = len(self.b)
        self.b += data
        self.cache[key] = off
        if kind == "pix": self.pix_bytes += len(data)
        elif kind == "pal": self.pal_bytes += len(data)
        else: self.grid_bytes += len(data)
        return off


# ----------------------------------------------------------------------------
def to_indexed(arr):
    """arr: HxWx4 uint8 (RGBA). retorna (idx uint8 HxW, pal bytes ncol*4, lossy)"""
    arr = arr.copy()
    arr[arr[..., 3] == 0] = 0
    packed = (arr[..., 0].astype(np.uint32) | (arr[..., 1].astype(np.uint32) << 8) |
              (arr[..., 2].astype(np.uint32) << 16) | (arr[..., 3].astype(np.uint32) << 24))
    uniq, inv = np.unique(packed, return_inverse=True)
    if len(uniq) <= 256:
        pal = np.zeros((len(uniq), 4), np.uint8)
        pal[:, 0] = uniq & 0xFF
        pal[:, 1] = (uniq >> 8) & 0xFF
        pal[:, 2] = (uniq >> 16) & 0xFF
        pal[:, 3] = (uniq >> 24) & 0xFF
        # transparente em primeiro lugar se existir (conveniencia)
        idx = inv.reshape(arr.shape[:2]).astype(np.uint8)
        return idx, pal.tobytes(), False
    # quantiza
    im = Image.fromarray(arr, "RGBA")
    q = im.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    p = q.getpalette("RGBA")
    ncol = min(256, len(p) // 4)
    pal = np.array(p[:ncol * 4], np.uint8).reshape(ncol, 4)
    idx = np.array(q, np.uint8)
    # garante que alpha 0 original => entrada totalmente transparente
    tmask = arr[..., 3] == 0
    if tmask.any():
        tcand = np.where(pal[:, 3] == 0)[0]
        if len(tcand) == 0:
            if ncol < 256:
                pal = np.vstack([pal, np.zeros((1, 4), np.uint8)])
                ti = ncol
            else:
                ti = int(np.argmin(pal[:, 3]))
                pal[ti] = 0
        else:
            ti = int(tcand[0])
        idx[tmask] = ti
    pal[pal[:, 3] == 0, :3] = 0
    return idx, pal.tobytes(), True


class SpriteOut:
    pass


def build_sprite(name, proj, tex, st, out_info):
    d = load_yy(f"{proj}/sprites/{name}/{name}.yy")
    w, h = int(d["width"]), int(d["height"])
    seq = d["sequence"]
    xo, yo = int(seq["xorigin"]), int(seq["yorigin"])
    frames = d["frames"]
    s = SpriteOut()
    s.name = name
    s.w, s.h, s.xo, s.yo = w, h, xo, yo
    s.bl, s.bt, s.br, s.bb = int(d["bbox_left"]), int(d["bbox_top"]), int(d["bbox_right"]), int(d["bbox_bottom"])
    s.nframes = len(frames)
    s.speed = float(seq["playbackSpeed"])
    s.speed_type = int(seq["playbackSpeedType"])
    s.grid_cell = s.grid_w = s.grid_h = 0
    s.grid_off = NULLREF
    s.frames = []
    s.lossy = False
    s.bytes = 0
    is_grid = name == "spr_layout"
    grid_data = bytearray()
    if is_grid:
        s.grid_cell = 32
        s.grid_w = math.ceil(w / 32)
        s.grid_h = math.ceil(h / 32)
    for fr in frames:
        png = f"{proj}/sprites/{name}/{fr['name']}.png"
        im = Image.open(png).convert("RGBA")
        if im.size != (w, h):
            warn(f"sprite {name}: png {im.size} != {(w, h)}; ajustando")
            canvas = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            canvas.paste(im, (0, 0))
            im = canvas
        arr = np.array(im, np.uint8)
        if is_grid:
            for r in range(s.grid_h):
                for c in range(s.grid_w):
                    px = min(c * 32 + 16, w - 1)
                    py = min(r * 32 + 16, h - 1)
                    grid_data += bytes(arr[py, px])
            s.frames.append((0, 0, 0, 0, NULLREF, NULLREF, 0))
            continue
        a = arr[..., 3]
        ys, xs = np.nonzero(a)
        if len(xs) == 0:
            s.frames.append((0, 0, 0, 0, NULLREF, NULLREF, 0))
            continue
        tx, ty = int(xs.min()), int(ys.min())
        tw, th = int(xs.max()) - tx + 1, int(ys.max()) - ty + 1
        crop = arr[ty:ty + th, tx:tx + tw]
        idx, pal, lossy = to_indexed(crop)
        s.lossy = s.lossy or lossy
        pix_off = tex.add(idx.tobytes(), "pix")
        pal_off = tex.add(pal, "pal")
        s.frames.append((tx, ty, tw, th, pix_off, pal_off, len(pal) // 4))
        s.bytes += tw * th + len(pal)
    if is_grid:
        s.grid_off = tex.add(bytes(grid_data), "grid")
        s.bytes = len(grid_data)
    return s


def build_font_atlas(name, proj, tex):
    png = f"{proj}/fonts/{name}/{name}.png"
    im = Image.open(png).convert("RGBA")
    w, h = im.size
    arr = np.array(im, np.uint8)
    s = SpriteOut()
    s.name = "__font_" + name
    s.w, s.h, s.xo, s.yo = w, h, 0, 0
    s.bl, s.bt, s.br, s.bb = 0, 0, w - 1, h - 1
    s.nframes = 1
    s.speed, s.speed_type = 0.0, 0
    s.grid_cell = s.grid_w = s.grid_h = 0
    s.grid_off = NULLREF
    s.lossy = False
    s.bytes = 0
    ys, xs = np.nonzero(arr[..., 3])
    if len(xs) == 0:
        s.frames = [(0, 0, 0, 0, NULLREF, NULLREF, 0)]
        return s
    tx, ty = int(xs.min()), int(ys.min())
    tw, th = int(xs.max()) - tx + 1, int(ys.max()) - ty + 1
    idx, pal, lossy = to_indexed(arr[ty:ty + th, tx:tx + tw])
    s.lossy = lossy
    s.frames = [(tx, ty, tw, th, tex.add(idx.tobytes(), "pix"), tex.add(pal, "pal"), len(pal) // 4)]
    s.bytes = tw * th + len(pal)
    return s


# ----------------------------------------------------------------------------
EVT_NAMES = {0: "Create", 1: "Destroy", 2: "Alarm", 3: "Step", 5: "Keyboard", 6: "Mouse", 7: "Other",
             8: "Draw", 9: "KeyPress", 10: "KeyRelease", 12: "CleanUp", 13: "Gesture"}


def colour_split(c):
    """colour yy (uint32 0xAABBGGRR) -> (blend 0xBBGGRR, alpha float)"""
    c = int(c) & 0xFFFFFFFF
    return c & 0xFFFFFF, ((c >> 24) & 0xFF) / 255.0


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    proj, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    yyp = load_yy(f"{proj}/Thiago LITERALLY Rave Escape.yyp")

    res = {}
    for r in yyp["resources"]:
        p = r["id"]["path"]
        kind = p.split("/")[0]
        res.setdefault(kind, []).append(r["id"]["name"])
    sprite_names = res.get("sprites", [])
    object_names = [n for n in res.get("objects", []) if os.path.isdir(f"{proj}/objects/{n}")]
    for n in os.listdir(f"{proj}/objects"):
        if n not in object_names:
            warn(f"objeto '{n}' no disco mas fora do .yyp: ignorado")
    font_names = res.get("fonts", [])
    script_names = res.get("scripts", [])
    sound_names = res.get("sounds", [])
    room_order = [n["roomId"]["name"] for n in yyp["RoomOrderNodes"]]
    room_names = room_order + [n for n in res.get("rooms", []) if n not in room_order]

    tex = Tex()
    st = StrTab()

    # ---- sprites
    sprites = []
    for i, n in enumerate(sprite_names):
        sprites.append(build_sprite(n, proj, tex, st, None))
    spr_idx = {s.name: i for i, s in enumerate(sprites)}

    # ---- fontes
    fonts = []
    for n in font_names:
        fy = load_yy(f"{proj}/fonts/{n}/{n}.yy")
        atlas = build_font_atlas(n, proj, tex)
        spr_idx[atlas.name] = len(sprites)
        sprites.append(atlas)
        glyphs = []
        for k, g in fy["glyphs"].items():
            glyphs.append((int(g["character"]), g["x"], g["y"], g["w"], g["h"], g["shift"], g["offset"]))
        glyphs.sort()
        lineh = max([g[4] for g in glyphs] or [int(fy.get("lineHeight", 0))])
        fonts.append(dict(name=n, size=int(round(fy["size"])), lineh=lineh, ascender=int(fy["ascender"]),
                          glyphs=glyphs, atlas=spr_idx[atlas.name]))
        if fy.get("usesSDF"):
            warn(f"fonte {n} usa SDF (ignorado)")

    # ---- objetos
    obj_idx = {n: i for i, n in enumerate(object_names)}
    objects = []
    for n in object_names:
        oy = load_yy(f"{proj}/objects/{n}/{n}.yy")
        sp = oy.get("spriteId")
        mk = oy.get("spriteMaskId")
        pr = oy.get("parentObjectId")
        o = dict(name=n,
                 sprite=spr_idx[sp["name"]] if sp else -1,
                 mask=spr_idx[mk["name"]] if mk else -1,
                 parent=obj_idx.get(pr["name"], -1) if pr else -1,
                 depth=int(oy.get("depth", 0)) if isinstance(oy.get("depth", 0), (int, float)) else 0,
                 visible=1 if oy.get("visible", True) else 0,
                 solid=1 if oy.get("solid") else 0,
                 persistent=1 if oy.get("persistent") else 0,
                 events=[])
        if pr and pr["name"] not in obj_idx:
            warn(f"objeto {n}: pai {pr['name']} nao existe")
        for e in oy["eventList"]:
            t, num = int(e["eventType"]), int(e["eventNum"])
            coll = -1
            if t == 4:
                co = e["collisionObjectId"]
                if co is None or co["name"] not in obj_idx:
                    warn(f"objeto {n}: colisao com objeto inexistente {co}")
                    continue
                coll = obj_idx[co["name"]]
                fname = f"Collision_{co['name']}.gml"
                srcname = f"{n}/Collision_{co['name']}"
            else:
                if t not in EVT_NAMES:
                    warn(f"objeto {n}: evento tipo {t} desconhecido")
                    continue
                fname = f"{EVT_NAMES[t]}_{num}.gml"
                srcname = f"{n}/{EVT_NAMES[t]}_{num}"
            path = f"{proj}/objects/{n}/{fname}"
            code = read_code(path)
            if code == "" and o["parent"] < 0:
                continue
            if code == "" and not os.path.isfile(path):
                warn(f"objeto {n}: arquivo de evento {fname} ausente")
            o["events"].append(dict(type=t, num=num, coll=coll, code=code, src=srcname))
        objects.append(o)

    # ---- scripts
    scripts = []
    for n in script_names:
        scripts.append((n, read_code(f"{proj}/scripts/{n}/{n}.gml")))

    # ---- rooms
    rooms = []
    for rn in room_names:
        ry = load_yy(f"{proj}/rooms/{rn}/{rn}.yy")
        rs = ry["roomSettings"]
        vs = ry["viewSettings"]
        v0 = ry["views"][0]
        room = dict(name=rn, w=int(rs["Width"]), h=int(rs["Height"]), speed=int(yyp_speed()),
                    persistent=1 if rs.get("persistent") else 0,
                    view_enabled=1 if (vs.get("enableViews") and v0.get("visible")) else 0,
                    view=(v0["xview"], v0["yview"], v0["wview"], v0["hview"], v0["wport"], v0["hport"]),
                    layers=[], inst=[], assets=[], bgs=[], ccode=None)
        cc = ry.get("creationCodeFile") or ""
        if cc:
            room["ccode"] = read_code(resolve_cc(proj, cc))
        layers = ry["layers"]
        lname_idx = {}
        byname = {}
        for li, l in enumerate(layers):
            rt = l["resourceType"]
            kind = {"GMRInstanceLayer": 0, "GMRAssetLayer": 1, "GMRBackgroundLayer": 2}.get(rt, 3)
            if kind == 3:
                warn(f"room {rn}: layer '{l['name']}' do tipo {rt} nao suportada")
            if l.get("layers"):
                warn(f"room {rn}: layer '{l['name']}' tem sublayers (ignoradas)")
            room["layers"].append((l["name"], int(l["depth"]), kind, 1 if l.get("visible", True) else 0))
            if kind == 0:
                for inst in l["instances"]:
                    byname[inst["name"]] = (li, inst)
            elif kind == 1:
                for a in l["assets"]:
                    if a["resourceType"] != "GMRSpriteGraphic":
                        warn(f"room {rn}: asset {a['resourceType']} ignorado")
                        continue
                    blend, alpha = colour_split(a.get("colour", 0xFFFFFFFF))
                    room["assets"].append(dict(sprite=spr_idx[a["spriteId"]["name"]], x=a["x"], y=a["y"],
                                               sx=a["scaleX"], sy=a["scaleY"], rot=a["rotation"],
                                               idx=int(a.get("headPosition", 0)), speed=a.get("animationSpeed", 1.0),
                                               blend=blend, alpha=alpha, layer=li))
            elif kind == 2:
                sp = l.get("spriteId")
                col = int(l.get("colour", 0)) & 0xFFFFFFFF
                blend, a_ = colour_split(col)
                room["bgs"].append(dict(layer=li, sprite=spr_idx[sp["name"]] if sp else -1, colour=blend,
                                        show=1 if ((col >> 24) & 0xFF) else 0, h=int(bool(l["htiled"])),
                                        v=int(bool(l["vtiled"])), stretch=int(bool(l["stretch"])),
                                        x=l["x"], y=l["y"], hsp=l["hspeed"], vsp=l["vspeed"], alpha=1.0))
        order = [i["name"] for i in ry.get("instanceCreationOrder", [])]
        seen = set()
        for nm in order:
            if nm in byname:
                seen.add(nm)
        for nm in byname:
            if nm not in seen:
                warn(f"room {rn}: instancia {nm} fora do instanceCreationOrder")
        for nm in [n for n in order if n in byname] + [n for n in byname if n not in seen]:
            li, inst = byname[nm]
            on = inst["objectId"]["name"]
            if on not in obj_idx:
                warn(f"room {rn}: instancia {nm} de objeto inexistente {on}: ignorada")
                continue
            blend, alpha = colour_split(inst.get("colour", 0xFFFFFFFF))
            cc = None
            if inst.get("hasCreationCode") and inst.get("creationCodeFile"):
                cc = read_code(resolve_cc(proj, inst["creationCodeFile"]))
                warn(f"room {rn}: instancia {nm} tem creation code")
            room["inst"].append(dict(obj=obj_idx[on], x=inst["x"], y=inst["y"], sx=inst["scaleX"], sy=inst["scaleY"],
                                     rot=inst["rotation"], idx=int(inst.get("imageIndex", 0)),
                                     speed=inst.get("imageSpeed", 1.0), blend=blend, alpha=alpha, layer=li, cc=cc))
        rooms.append(room)

    # ---- escreve game.bin
    o = Out()
    start_room = 0
    gui_w, gui_h = rooms[0]["view"][4], rooms[0]["view"][5]
    for v in (len(sprites), len(objects), len(rooms), len(fonts), len(scripts), len(sound_names),
              start_room, gui_w, gui_h, yyp_speed()):
        o.i32(v)
    for s in sprites:
        o.u32(st.ref(s.name))
        for v in (s.w, s.h, s.xo, s.yo, s.bl, s.bt, s.br, s.bb, s.nframes):
            o.i32(v)
        o.f32(s.speed)
        o.i32(s.speed_type)
        o.i32(s.grid_cell); o.i32(s.grid_w); o.i32(s.grid_h); o.u32(s.grid_off)
        for (tx, ty, tw, th, po, pl, nc) in s.frames:
            o.i16(tx); o.i16(ty); o.i16(tw); o.i16(th); o.u32(po); o.u32(pl); o.u16(nc)
    for ob in objects:
        o.u32(st.ref(ob["name"]))
        for v in (ob["sprite"], ob["mask"], ob["parent"], ob["depth"]):
            o.i32(v)
        o.u8(ob["visible"]); o.u8(ob["solid"]); o.u8(ob["persistent"])
        o.i32(len(ob["events"]))
        for e in ob["events"]:
            o.i32(e["type"]); o.i32(e["num"]); o.i32(e["coll"])
            o.u32(st.ref(e["code"])); o.u32(st.ref(e["src"]))
    for r in rooms:
        o.u32(st.ref(r["name"]))
        for v in (r["w"], r["h"], r["speed"], r["persistent"], r["view_enabled"], *r["view"]):
            o.i32(v)
        o.u32(st.ref(r["ccode"]))
        o.i32(len(r["layers"]))
        for (n, d, k, vis) in r["layers"]:
            o.u32(st.ref(n)); o.i32(d); o.i32(k); o.i32(vis)
        o.i32(len(r["inst"]))
        for i in r["inst"]:
            o.i32(i["obj"])
            for v in (i["x"], i["y"], i["sx"], i["sy"], i["rot"]):
                o.f32(v)
            o.i32(i["idx"]); o.f32(i["speed"]); o.u32(i["blend"]); o.f32(i["alpha"]); o.i32(i["layer"])
            o.u32(st.ref(i["cc"]))
        o.i32(len(r["assets"]))
        for a in r["assets"]:
            o.i32(a["sprite"])
            for v in (a["x"], a["y"], a["sx"], a["sy"], a["rot"]):
                o.f32(v)
            o.i32(a["idx"]); o.f32(a["speed"]); o.u32(a["blend"]); o.f32(a["alpha"]); o.i32(a["layer"])
        o.i32(len(r["bgs"]))
        for b in r["bgs"]:
            o.i32(b["layer"]); o.i32(b["sprite"]); o.u32(b["colour"]); o.i32(b["show"])
            o.i32(b["h"]); o.i32(b["v"]); o.i32(b["stretch"])
            for v in (b["x"], b["y"], b["hsp"], b["vsp"], b["alpha"]):
                o.f32(v)
    for f in fonts:
        o.u32(st.ref(f["name"]))
        o.i32(f["size"]); o.i32(f["lineh"]); o.i32(f["ascender"]); o.i32(f["atlas"])
        o.i32(len(f["glyphs"]))
        for (ch, x, y, w, h, shift, off) in f["glyphs"]:
            o.u16(ch); o.i16(x); o.i16(y); o.i16(w); o.i16(h); o.i16(shift); o.i16(off)
    for (n, code) in scripts:
        o.u32(st.ref(n)); o.u32(st.ref(code))
    for n in sound_names:
        o.u32(st.ref(n))

    head = struct.pack("<4sII", b"GMP2", 1, len(st.data))
    with open(f"{outdir}/game.bin", "wb") as f:
        f.write(head + bytes(st.data) + bytes(o.b))
    with open(f"{outdir}/tex.bin", "wb") as f:
        f.write(bytes(tex.b))

    # ---- relatorio
    nfr = sum(len(s.frames) for s in sprites)
    uniq_pix = len({fr[4] for s in sprites for fr in s.frames if fr[4] != NULLREF})
    print(f"game.bin  {os.path.getsize(outdir + '/game.bin')} bytes (strtab {len(st.data)})")
    print(f"tex.bin   {os.path.getsize(outdir + '/tex.bin')} bytes (pix {tex.pix_bytes}, pal {tex.pal_bytes}, grid {tex.grid_bytes})")
    print(f"sprites {len(sprites)} (incl. {len(fonts)} atlas de fonte), frames {nfr}, frames unicos (pix) {uniq_pix}")
    lossy = [s.name for s in sprites if s.lossy]
    print(f"sprites com quantizacao com perda: {len(lossy)}: {lossy}")
    print("15 maiores sprites (bytes em tex.bin, antes de dedup entre sprites):")
    for s in sorted(sprites, key=lambda s: -s.bytes)[:15]:
        print(f"   {s.bytes:9d}  {s.name}  {s.w}x{s.h}x{s.nframes}{'  [LOSSY]' if s.lossy else ''}")
    print(f"objetos {len(objects)}, eventos {sum(len(o_['events']) for o_ in objects)}, rooms {len(rooms)}, "
          f"fontes {len(fonts)}, scripts {len(scripts)}, sons {len(sound_names)}")
    print(f"{len(WARN)} avisos")


_speed = [60]


def yyp_speed():
    return _speed[0]


def resolve_cc(proj, cc):
    cc = cc.replace("${project_dir}/", "").replace("${project_dir}\\", "")
    return os.path.join(proj, cc)


if __name__ == "__main__":
    # velocidade do jogo (options/main)
    try:
        p = sys.argv[1] + "/options/main/options_main.yy"
        m = re.search(r'"option_game_speed"\s*:\s*(\d+)', open(p, encoding="utf-8").read())
        if m:
            _speed[0] = int(m.group(1))
    except Exception:
        pass
    main()
