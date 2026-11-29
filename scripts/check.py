#!/usr/bin/env python3
"""Gate do Riscplay: orçamento, compatibilidade com o Studio, corrida completa nas
4 pistas no emulador DRV32 (core.js) e comparação de cenas fixas pixel a pixel.

  python3 scripts/check.py                       # gate completo
  python3 scripts/check.py --save-scenes DIR     # grava as cenas de referência
  python3 scripts/check.py --compare-scenes DIR  # compara com a referência
  python3 scripts/check.py --no-bench            # pula as corridas

Usa o Riscplay Studio versionado em riscplay-studio/ e requer o Google Chrome ou
Chromium (apenas como motor JavaScript, em modo headless).
"""
from __future__ import annotations

import argparse
import base64
import html as html_lib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build  # noqa: E402

ROOT = build.ROOT
STUDIO = ROOT / "riscplay-studio"
MAX_ASSETS = 128
TRACKS = ("USA", "Brasil", "Japao", "Italia")

G_FIELDS = (
    "state sel_car sel_track frame player_z player_x speed steer horizon_fp "
    "gear nitros nitro_timer fuel lap pos finish_pos count_timer bubble_timer in_pit rivals "
    "menu_row total_laps num_rivals race_time_cs best_lap_cs menu_sel result_order"
).split()
RIVAL_FIELDS = "z x speed car_id finish_cs".split()


def probe_offsets(prefix: str) -> dict:
    """Descobre os offsets das structs com o próprio compilador alvo."""
    lines = ['#include <stddef.h>', '#include "game.h"']
    for f in G_FIELDS:
        lines.append(f"char O_g_{f}[offsetof(GameCtx, {f}) + 1];")
    for f in RIVAL_FIELDS:
        lines.append(f"char O_r_{f}[offsetof(Rival, {f}) + 1];")
    lines.append("char O_r_size[sizeof(Rival)];")
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / "probe.c").write_text("\n".join(lines) + "\n")
        subprocess.run(
            [prefix + "gcc", "-march=rv32i", "-mabi=ilp32", "-fno-common", "-ffreestanding",
             "-I", str(build.SRC_DIR), "-c", "probe.c", "-o", "probe.o"],
            cwd=tmp, check=True)
        out = subprocess.run([prefix + "nm", "-S", "probe.o"], cwd=tmp,
                             capture_output=True, text=True, check=True).stdout
    off = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3].startswith("O_"):
            off[parts[3][2:]] = int(parts[1], 16) - (0 if parts[3] == "O_r_size" else 1)
    return off


HARNESS_JS = r"""
const RAM=0x80000000, PKG=__PKG__, OFF=__OFF__, GADDR=__GADDR__, JOB=__JOB__;
const BTN={UP:16,RIGHT:32,DOWN:64,LEFT:128,L2:256,TRI:4096,X:16384};
function make(){
  const vm=new Riscplay(decodePackage(PKG));
  vm.ppuTotal=0;
  const submit=vm.submit.bind(vm);
  vm.submit=(a,b)=>{const before=Math.max(vm.cycles,vm.ppuEnd);submit(a,b);
    vm.ppuTotal+=vm.ppuEnd-Math.max(before,0);};
  return vm;
}
const base=GADDR-RAM;
const A=(f)=>base+OFF['g_'+f];
const rd8=(vm,f)=>vm.ramView.getUint8(A(f));
const rd16=(vm,f)=>vm.ramView.getInt16(A(f),true);
const rd32=(vm,f)=>vm.ramView.getInt32(A(f),true);
const wr8=(vm,f,v)=>vm.ramView.setUint8(A(f),v);
const wr16=(vm,f,v)=>vm.ramView.setInt16(A(f),v,true);
const wr32=(vm,f,v)=>vm.ramView.setInt32(A(f),v,true);
function run(vm,done){
  let guard=0;
  while(!done()){
    vm.runUntil(vm.cycles+CPU_HZ/10,4000000);
    if(++guard>6000) throw Error('timeout do emulador');
  }
}
/* Corrida completa com piloto automático: 3 voltas, 5 rivais, pit na 2a volta, nitro. */
function bench(track){
  const vm=make(), samples=[]; let n=0, li=0, lp=0, lc=0, stop=false, raceFrames=0;
  let pitted=false, maxLap=0, menu=[], pauseFrames=0, pausedSeen=0, afterFlag=0;
  menu.push(0,0,0,0,0,0,0,0,BTN.X,BTN.X,BTN.X,0);
  vm.onFrame=()=>{
    n++;
    const st=rd8(vm,'state');
    const di=vm.instructions-li, dp=vm.ppuTotal-lp, dv=(vm.cycles-lc)/(CPU_HZ/60);
    const prevPresent=lc;
    li=vm.instructions; lp=vm.ppuTotal; lc=vm.cycles;
    if(menu.length){
      if(st===0&&n>2){wr8(vm,'sel_track',track);wr8(vm,'num_rivals',5);wr8(vm,'total_laps',3);}
      vm.buttons=menu.shift();return;}
    if(st===4){                       /* pausa: 60 quadros e CONTINUE */
      pausedSeen++; samples.push([di,dp/CPU_HZ*1000,Math.round(dv),0,0,(vm.lastSend-prevPresent)/CPU_HZ*1000]);
      vm.buttons=(pausedSeen>60&&pausedSeen%8<4)?BTN.X:0; return;
    }
    if(st===1||st===2){
      let m=BTN.UP;
      const z=rd32(vm,'player_z')>>4, lapu=z%9600, lap=rd8(vm,'lap'), x=rd16(vm,'player_x');
      maxLap=Math.max(maxLap,lap);
      const target=(lap===2&&lapu>8980&&lapu<9520)?170:0;
      if(x>target+12)m|=BTN.LEFT; else if(x<target-12)m|=BTN.RIGHT;
      if(rd8(vm,'in_pit'))pitted=true;
      if(st===2){raceFrames++; if(raceFrames%300>=150&&raceFrames%300<156)m|=BTN.TRI;
        if(raceFrames>2) samples.push([di,dp/CPU_HZ*1000,Math.round(dv),lap,lapu,(vm.lastSend-prevPresent)/CPU_HZ*1000]);}
      if(st===2&&!pausedSeen&&raceFrames>=400&&pauseFrames++<4)m|=BTN.L2;
      vm.buttons=m;
    } else if(st===3){                /* chegada e tela de resultado */
      vm.buttons=0; samples.push([di,dp/CPU_HZ*1000,Math.round(dv),0,0,(vm.lastSend-prevPresent)/CPU_HZ*1000]);
      if(++afterFlag>150)stop=true;
    }
    if(n>14000)stop=true;
  };
  run(vm,()=>stop);
  const col=(i)=>samples.map(s=>s[i]).sort((a,b)=>a-b);
  const pct=(a,p)=>a[Math.min(a.length-1,Math.floor(a.length*p))];
  const I=col(0), P=col(1), W=col(5);
  const slow=samples.filter(s=>s[2]>2);
  const worst=samples.reduce((w,s)=>s[5]>w[5]?s:w,samples[0]);
  return {track,finished:rd8(vm,'state')===3,fault:vm.fault,frames:samples.length,pitted,maxLap,
    paused:pausedSeen,afterFlag,
    pos:rd8(vm,'finish_pos'),
    fps:samples.length*60/samples.reduce((a,s)=>a+s[2],0),
    slow:slow.length, slowPct:100*slow.length/samples.length,
    instr:{p50:pct(I,.5),p99:pct(I,.99),max:I[I.length-1]},
    ppu:{p50:pct(P,.5),p99:pct(P,.99),max:P[P.length-1]},
    busy:{p50:pct(W,.5),p99:pct(W,.99),max:W[W.length-1]},
    worstAt:{lap:worst[3],z:worst[4]}};
}
/* Cenas fixas: o estado é reescrito a cada quadro e o framebuffer capturado. */
function scene(sc){
  const vm=make(); let n=0, shot=null;
  vm.onFrame=()=>{
    n++;
    if(n<4)return;
    if(n>=10){const f=vm.framebuffer(); let s='';
      for(let i=0;i<f.length;i+=4)s+=String.fromCharCode(f[i],f[i+1],f[i+2]);
      shot=btoa(s);return;}
    for(const [k,v] of Object.entries(sc.g)){
      if(['state','sel_car','sel_track','menu_row','total_laps','num_rivals','gear','nitros','lap','pos','finish_pos','in_pit','menu_sel'].includes(k))wr8(vm,k,v);
      else if(['player_z','horizon_fp','frame','race_time_cs','best_lap_cs'].includes(k))wr32(vm,k,v);
      else wr16(vm,k,v);
    }
    (sc.rivals||[]).forEach((r,i)=>{const p=A('rivals')+i*OFF['r_size'];
      vm.ramView.setInt32(p+OFF['r_z'],r.z,true); vm.ramView.setInt16(p+OFF['r_x'],r.x,true);
      vm.ramView.setUint8(p+OFF['r_car_id'],r.car);
      if(r.finish!==undefined)vm.ramView.setInt32(p+OFF['r_finish_cs'],r.finish,true);});
    (sc.order||[]).forEach((id,i)=>vm.ramView.setUint8(A('result_order')+i,id));
  };
  run(vm,()=>shot!==null);
  return {name:sc.name,rgb:shot,fault:vm.fault};
}
let out;
try{ out=JOB.type==='bench'?bench(JOB.track):JOB.scenes.map(scene); }
catch(e){ out={error:String(e&&e.stack||e)}; }
document.getElementById('out').textContent=JSON.stringify(out);
"""


def make_scenes() -> list[dict]:
    def race(name, track, z, x=0, steer=0, horizon=0, car=0, rivals=(), **extra):
        g = dict(state=1, frame=0, count_timer=1000, sel_track=track, sel_car=car,
                 player_z=z << 4, player_x=x, steer=steer, speed=0,
                 horizon_fp=horizon, gear=4, nitros=2, nitro_timer=0, fuel=730, lap=2,
                 pos=3, bubble_timer=0, in_pit=0, num_rivals=3, total_laps=3)
        g.update(extra)
        riv = [{"z": (z + dz) << 4, "x": rx, "car": c} for dz, rx, c in rivals]
        far = [{"z": 0, "x": 0, "car": 1}] * (5 - len(riv))
        return {"name": name, "g": g, "rivals": riv + far}

    return [
        {"name": "titulo_usa_red", "g": dict(state=0, frame=0, sel_car=0, sel_track=0,
                                             menu_row=0, total_laps=3, num_rivals=3)},
        {"name": "titulo_ita_blue", "g": dict(state=0, frame=0, sel_car=3, sel_track=3,
                                              menu_row=3, total_laps=5, num_rivals=5)},
        race("largada", 0, 1, x=-48, rivals=((44, 56, 1), (104, -56, 2), (164, 56, 3)),
             count_timer=20),
        race("curva_brasil", 1, 620, x=40, steer=-12, horizon=900, car=1,
             rivals=((12, -64, 0), (260, 0, 2), (900, 64, 3)), bubble_timer=40),
        race("japao_longe", 2, 1100, x=-90, steer=7, horizon=2400, car=2,
             rivals=((70, 0, 0), (480, 64, 1), (1500, -64, 3)), nitro_timer=50, fuel=120),
        race("pit_italia", 3, 9150, x=140, car=3, rivals=((-30, -64, 0), (140, 0, 2)),
             in_pit=1, fuel=200),
        race("pit_mureta", 1, 9215, x=60, rivals=((150, 170, 0), (60, 0, 2))),
        race("pausa", 0, 700, rivals=((90, 56, 1),), state=4, menu_sel=1),
        {"name": "chegada", "g": dict(state=3, frame=0, speed=0, steer=0, sel_track=2,
                                      sel_car=1, player_z=40 << 4, player_x=0,
                                      horizon_fp=0, gear=1, nitros=0, nitro_timer=0, fuel=500,
                                      lap=3, pos=2, finish_pos=2, bubble_timer=0, in_pit=0,
                                      num_rivals=3, total_laps=3, count_timer=50)},
        {"name": "resultado", "g": dict(state=3, frame=0, sel_car=1, count_timer=0,
                                        num_rivals=5, race_time_cs=10473, best_lap_cs=3391,
                                        menu_sel=1),
         "rivals": [{"z": 0, "x": 0, "car": c, "finish": t} for c, t in
                    ((0, 10311), (2, 10650), (3, 10702), (0, 10988), (2, 11204))],
         "order": [0, 5, 1, 2, 3, 4]},
    ]


def find_chrome() -> str:
    for name in ("google-chrome", "google-chrome-stable", "chromium", "chrome"):
        if shutil.which(name):
            return name
    for win in (r"C:\Program Files\Google\Chrome\Application\chrome.exe",
                r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe"):
        if os.path.isfile(win):
            return win
    raise RuntimeError("Google Chrome/Chromium não encontrado")


def run_js(job: dict, package: list, offsets: dict, gaddr: int):
    core = (STUDIO / "dist/core.js").read_text(encoding="utf-8")
    core = re.sub(r"^export ", "", core, flags=re.M)
    # Marca o instante em que o quadro fica pronto (antes de esperar o vsync):
    # é a medida direta da folga dentro dos 33,3 ms.
    marker = "const send=this.busAck(this.cycles,1);"
    if marker not in core:
        raise RuntimeError("core.js mudou: não encontrei o ponto de medição")
    core = core.replace(marker, marker + "this.lastSend=send;")
    js = (HARNESS_JS.replace("__PKG__", json.dumps(package, separators=(",", ":")))
          .replace("__OFF__", json.dumps(offsets))
          .replace("__GADDR__", str(gaddr))
          .replace("__JOB__", json.dumps(job)))
    page = f'<!doctype html><meta charset="utf-8"><pre id="out"></pre><script>{core}\n{js}</script>'
    with tempfile.TemporaryDirectory(prefix="tg-check-") as tmp:
        path = Path(tmp) / "run.html"
        path.write_text(page, encoding="utf-8")
        res = subprocess.run(
            [find_chrome(), "--headless=new", "--disable-gpu", f"--user-data-dir={tmp}/profile",
             "--dump-dom", path.as_uri()],
            capture_output=True, text=True, timeout=900)
    m = re.search(r'<pre id="out">(.*?)</pre>', res.stdout, re.S)
    if not m or not m.group(1):
        raise RuntimeError("Emulador não retornou resultado:\n" + res.stderr[-2000:])
    out = json.loads(html_lib.unescape(m.group(1)))
    if isinstance(out, dict) and "error" in out:
        raise RuntimeError(out["error"])
    return out


def studio_call(payload: dict, prefix: str) -> dict:
    # O server.py do Studio não conhece todo prefixo (ex.: riscv64-elf- do Arch).
    res = subprocess.run([sys.executable, str(STUDIO / "tests/compile_stdin.py")],
                         input=json.dumps(payload), capture_output=True, text=True, cwd=STUDIO,
                         env={**os.environ, "CROSS_COMPILE": prefix})
    return json.loads(res.stdout)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--save-scenes", type=Path)
    ap.add_argument("--compare-scenes", type=Path)
    ap.add_argument("--no-bench", action="store_true")
    ap.add_argument("--json", type=Path, help="grava o relatório em JSON")
    args = ap.parse_args()
    fails: list[str] = []
    report: dict = {}

    res = subprocess.run([sys.executable, str(ROOT / "scripts/build.py")],
                         capture_output=True, text=True)
    if res.returncode:
        print(res.stdout + res.stderr)
        return 1
    project = json.loads((ROOT / "dist/topgear.riscplay.json").read_text())
    prefix = build.find_compiler()
    fw = build.compile_firmware(prefix)
    sym = dict(build.LAST_SYMBOLS)
    ram = sym["_ebss"] - build.RAM_BASE
    assets = len(project["images"])
    report.update(ram=ram, ram_free=build.RAM_LIMIT - ram, firmware=len(fw), assets=assets)
    print(f"RAM      {ram} / {build.RAM_LIMIT} B  (livre {build.RAM_LIMIT - ram})")
    print(f"Assets   {assets} / {MAX_ASSETS}  (livre {MAX_ASSETS - assets})")
    if ram > build.RAM_LIMIT:
        fails.append("RAM acima do limite")
    if assets > MAX_ASSETS:
        fails.append("assets acima do limite")
    if fw != bytes.fromhex(project["package"][0]["value"]):
        fails.append("dist/ não corresponde às fontes")

    html_path = ROOT / "dist/topgear.html"
    if project["package"][0]["value"] not in html_path.read_text(encoding="utf-8"):
        fails.append("dist/topgear.html desatualizado (não contém o firmware atual)")

    comp = studio_call({"files": project["files"]}, prefix)
    same = comp.get("ok") and bytes.fromhex(comp["hex"]) == fw
    print(f"Studio   compilação {'idêntica' if same else 'DIFERENTE/ERRO'}")
    if not same:
        fails.append("compilação do Studio: " + str(comp.get("error", "firmware diferente"))[:500])
    conv = studio_call({"images": project["images"]}, prefix)
    key = lambda blocks: [(b["addr"], b["value"]) for b in blocks]
    same = conv.get("ok") and key(conv["blocks"]) == key(project["assetBlocks"])
    print(f"Studio   conversão de assets {'idêntica (endereços e pixels)' if same else 'DIFERENTE/ERRO'}")
    if not same:
        fails.append("assets do Studio: " + str(conv.get("error", "blocos diferentes"))[:500])

    offsets = probe_offsets(prefix)
    package, gaddr = project["package"], sym["g"]

    if args.save_scenes or args.compare_scenes:
        shots = run_js({"type": "scenes", "scenes": make_scenes()}, package, offsets, gaddr)
        total = 0
        for s in shots:
            im = Image.frombytes("RGB", (320, 180), base64.b64decode(s["rgb"]))
            # O contador de FPS depende do tempo e fica fora da comparação.
            top_fps = s["name"].startswith("titulo") or s["name"] == "resultado"
            im.paste((0, 0, 0), (294, 4, 316, 17) if top_fps else (294, 164, 316, 177))
            if s["fault"]:
                fails.append(f"cena {s['name']}: {s['fault']}")
            if args.save_scenes:
                args.save_scenes.mkdir(parents=True, exist_ok=True)
                im.save(args.save_scenes / f"{s['name']}.png")
            if args.compare_scenes:
                ref = Image.open(args.compare_scenes / f"{s['name']}.png").convert("RGB")
                diff = sum(1 for a, b in zip(ref.getdata(), im.getdata()) if a != b)
                total += diff
                print(f"Cena     {s['name']:<16} pixels diferentes: {diff}")
                if diff:
                    out = args.compare_scenes.parent / "diff"
                    out.mkdir(exist_ok=True)
                    im.save(out / f"{s['name']}.png")
        if args.compare_scenes:
            report["scene_diff_pixels"] = total

    if not args.no_bench:
        with ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
            results = list(pool.map(
                lambda t: run_js({"type": "bench", "track": t}, package, offsets, gaddr), range(4)))
        report["bench"] = results
        print("Pista    fim pit  quadros  FPS  lentos  quadro ocupado ms (de 33,3)  instr p50/max   PPU ms p50/max")
        for r in results:
            i, p, w = r["instr"], r["ppu"], r["busy"]
            print(f"{TRACKS[r['track']]:<8} {'sim' if r['finished'] else 'NAO':<3} "
                  f"{'sim' if r['pitted'] else 'nao':<4} {r['frames']:>6}  {r['fps']:4.1f} "
                  f"{r['slowPct']:5.1f}%   p50 {w['p50']:4.1f} p99 {w['p99']:4.1f} max {w['max']:4.1f}   "
                  f"{i['p50']:>6}/{i['max']:>6}   {p['p50']:4.1f}/{p['max']:4.1f}")
            if r["slow"]:
                fails.append(f"{TRACKS[r['track']]}: {r['slow']} quadros abaixo de 30 FPS")
            if not r["paused"] or r["afterFlag"] <= 150:
                fails.append(f"{TRACKS[r['track']]}: pausa ou tela de resultado não exercitada")
            if r["fault"] or not r["finished"]:
                fails.append(f"{TRACKS[r['track']]}: fault={r['fault']} finished={r['finished']}")

    if args.json:
        args.json.write_text(json.dumps(report, indent=1))
    print("RESULTADO:", "OK" if not fails else "FALHOU\n  - " + "\n  - ".join(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
