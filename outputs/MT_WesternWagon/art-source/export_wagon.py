"""Export the Blender wagon mesh to DayZ MLOD and native surface textures."""

from __future__ import annotations

import argparse
import json
from math import atan2, tau
from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image


ART = Path(__file__).resolve().parent
ROOT = ART.parents[2]
DATA = ROOT / "MT_WesternWagon" / "data"
TOOLS = Path(r"D:\games\steamapps\common\DayZ Tools")
sys.path.insert(0,str(ROOT / "outputs/MT_ShoppingTrolley/art-source"))
from build_trolley import Lod, write_model


PREFIX = r"AMTMods\MT_WesternWagon\data"
TILE = 256
SIZE = TILE*4, TILE*2
PALETTE = {
    "oak": ((95,62,36), (148,108,74), .55),
    "ash": ((123,88,51), (175,138,91), .36),
    "paint": ((60,66,38), (87,93,55), .45),
    "iron": ((47,45,40), (114,76,47), .70),
    "leather": ((76,43,25), (127,77,42), .33),
    "brass": ((116,88,46), (182,138,71), .65),
    "line": ((53,32,20), (113,71,39), .31),
}
TACK_PALETTE = {
    "tack_body": ((50,31,23), (91,57,39), .29),
    "tack_edge": ((34,21,17), (59,36,26), .25),
    "tack_liner": ((84,55,32), (132,88,57), .33),
    "tack_thread": ((116,85,45), (166,126,75), .23),
    "tack_brass": ((102,75,36), (165,124,65), .54),
    "tack_steel": ((49,46,43), (108,98,82), .48),
    "tack_rein": ((36,23,17), (69,43,31), .26),
    "tack_trace": ((44,29,22), (84,53,35), .27),
}

WAGON_MEMORY = {
    "driver_seat": [(0,1.74,.79)],
    "driver_exit": [(.97,0,.68)],
    "hitch_origin": [(0,0,3.05)],
    "shaft_tip_l": [(-.46,.96,3.66)],
    "shaft_tip_r": [(.46,.96,3.66)],
    "trace_bar_l": [(-.60,.868,1.52)],
    "trace_bar_r": [(.60,.868,1.52)],
    "reins_grip_l": [(-.18,1.93,1.05)],
    "reins_grip_r": [(.18,1.93,1.05)],
    "reins_park_l": [(-.612,1.878,.744)],
    "reins_park_r": [(.612,1.878,.744)],
    "front_turn_axis": [(0,.526,.97),(0,.726,.97)],
    "wheel_fl_axis": [(-1.01,.52,.97),(-.85,.52,.97)],
    "wheel_fr_axis": [(.85,.52,.97),(1.01,.52,.97)],
    "wheel_rl_axis": [(-1.01,.60,-1.03),(-.85,.60,-1.03)],
    "wheel_rr_axis": [(.85,.60,-1.03),(1.01,.60,-1.03)],
}
HARNESS_MEMORY = {
    "harness_trace_l": [(-.308,1.210,.398)],
    "harness_trace_r": [(.308,1.210,.398)],
    "harness_shaft_l": [(-.452,.971,.61)],
    "harness_shaft_r": [(.452,.971,.61)],
    "harness_guide_l": [(-.15,1.496,.067)],
    "harness_guide_r": [(.15,1.496,.067)],
}
HARNESS_ORIGIN = (0,1.19,.38)
LINE_ORIGIN = (0,0,.5)
RUNNING_GEAR_PIVOTS = {
    "front_truck": (0, .526, .97),
    "wheel_fl": (-.93, .52, .97),
    "wheel_fr": (.93, .52, .97),
    "wheel_rl": (-.93, .60, -1.03),
    "wheel_rr": (.93, .60, -1.03),
}


class WagonLod(Lod):
    def surface_files(self, finish):
        if finish in TACK_PALETTE:
            return PREFIX+r"\tack_co.paa", PREFIX+r"\tack.rvmat"
        return PREFIX+r"\wagon_co.paa", PREFIX+r"\wagon.rvmat"

    def surface_uvs(self, finish):
        return 0,0,1,1


def fractal(rng, base, x_size, y_size):
    raw=Image.fromarray(rng.integers(0,255,(y_size,x_size),dtype=np.uint8))
    source=raw.resize((base,base),Image.Resampling.BICUBIC)
    return np.asarray(source).astype(np.float64)/255-.5


def surface(finish, rng, palette):
    low, light, shine=palette[finish]
    broad=fractal(rng,TILE,9,8)
    grain=fractal(rng,TILE,17,85)
    marks=fractal(rng,TILE,14,31)
    grit=rng.random((TILE,TILE))-.5
    y,x=np.mgrid[0:TILE,0:TILE]/(TILE-1)
    if finish in ("oak","ash","paint"):
        warped=y+.035*fractal(rng,TILE,6,21)+.035*np.sin(x*11+y*4)
        for cx,cy in ((.28,.39),(.73,.67)):
            warped+=.041*np.exp(-((x-cx)*5)**2-((y-cy)*10)**2)
        streak=np.sin(warped*tau*43)+.27*np.sin(warped*tau*215)
        pits=np.maximum(0,.62*np.sin(warped*tau*30)-.28)*grain
        weight=np.clip(.38+.32*streak+.41*grain+.28*broad+.09*grit+pits,0,1)
        height=.07*weight+.018*streak+.014*grit
        if finish=="paint":
            # Wear opens thin grain-following nicks in the olive paint.
            exposed=np.maximum(0, marks+.16*streak-.15)*1.35
            ash=np.array(PALETTE["ash"][0])
        else:
            exposed=np.zeros_like(weight)
            ash=np.array(low)
    elif finish in ("tack_brass","tack_steel"):
        burnish=fractal(rng,TILE,31,9)
        patina=np.maximum(0,broad-0.13)*.42
        weight=np.clip(.38+.42*broad+.22*marks+.12*burnish+.15*grit-patina,0,1)
        height=.038*weight+.011*burnish+.008*grit
        exposed=np.zeros_like(weight)
        ash=np.array(low)
    elif finish in ("iron","brass"):
        weight=np.clip(.28+.63*broad+.28*marks+.23*grit,0,1)
        height=.05*weight+.016*grit
        exposed=np.zeros_like(weight)
        ash=np.array(low)
    elif finish in TACK_PALETTE:
        pebbles=fractal(rng,TILE,102,126)
        folds=fractal(rng,TILE,12,22)
        edge=np.minimum(y,1-y)
        burnish=np.clip((.16-edge)/.16,0,1)**2
        rub=np.maximum(0,fractal(rng,TILE,27,8)+.10)*burnish
        weave=.04*np.sin((x+.007*grain)*tau*61)*np.sin(y*tau*38) if finish=="tack_thread" else 0
        weight=np.clip(.37+.38*folds+.18*marks+.15*pebbles+.08*grit-.20*burnish+.24*rub+weave,0,1)
        height=.030*weight+.013*pebbles+.006*grit
        exposed=np.zeros_like(weight)
        ash=np.array(low)
    else:
        folds=fractal(rng,TILE,12,22)
        weight=np.clip(.40+.63*folds+.17*grit+.14*marks,0,1)
        height=.035*weight+.018*grit
        exposed=np.zeros_like(weight)
        ash=np.array(low)
    color=np.array(low)+(np.array(light)-low)*weight[:,:,None]
    color=color*(1-exposed[:,:,None])+ash*exposed[:,:,None]
    dy,dx=np.gradient(height)
    normals=np.stack((-dx*3,dy*3,np.ones_like(dx)),axis=2)
    normals/=np.linalg.norm(normals,axis=2,keepdims=True)
    if finish in TACK_PALETTE:
        spec=np.stack((np.ones_like(weight),shine*(.33+.44*weight),.16+.32*weight),axis=2)*255
    else:
        spec=np.stack((np.ones_like(weight),shine*(.36+.51*weight),.17+.39*weight),axis=2)*255
    return (color,np.clip(normals*127+128,0,255),spec)


def textures(stem,palette):
    source=ART/"Textures"
    source.mkdir(exist_ok=True)
    atlas=[Image.new("RGB",SIZE,color) for color in ((75,55,40),(128,128,255),(255,20,40))]
    for index, finish in enumerate(palette):
        rng=np.random.default_rng(718+index)
        origin=(index%4*TILE,index//4*TILE)
        for sheet,tile in zip(atlas,surface(finish,rng,palette)):
            sheet.paste(Image.fromarray(tile.astype(np.uint8)),origin)
    converter=TOOLS/"Bin/ImageToPAA/ImageToPAA.exe"
    for suffix,img in zip(("co","nohq","smdi"),atlas):
        name=f"{stem}_{suffix}"
        image=source/f"{name}.png"
        target=DATA/f"{name}.paa"
        img.save(image)
        subprocess.run([str(converter),str(image),str(target)],check=True)
        if target.stat().st_size < 1024:
            raise RuntimeError(f"DayZ texture conversion did not produce {target}")


def face_uvs(local, faces, finish, axis, wheel, ribbon=None):
    palette=TACK_PALETTE if finish in TACK_PALETTE else PALETTE
    tile=list(palette).index(finish)
    tile_origin=np.array((tile%4*TILE,tile//4*TILE))
    points=np.asarray(local)
    mins,maxs=points.min(axis=0),points.max(axis=0)
    major=maxs-mins
    for indices in faces:
        face=points[list(indices)]
        seam=np.asarray([ribbon[i] for i in indices]) if ribbon is not None else None
        if seam is not None and np.ptp(seam[:,0])>1e-6 and np.ptp(seam[:,1])>1e-6:
            normalized=seam
        elif wheel is None:
            normal=np.abs(np.cross(face[1]-face[0],face[2]-face[0]))
            remaining=[i for i in range(3) if i!=int(np.argmax(normal))]
            first=axis if axis in remaining else max(remaining,key=lambda i:major[i])
            second=next(i for i in remaining if i!=first)
            normalized=(face[:,[first,second]]-mins[[first,second]])/np.maximum(.0001,major[[first,second]])
        else:
            wheel_face=face-np.array(wheel)
            radial=np.array([atan2(p[2],p[1])/tau for p in wheel_face])
            if np.ptp(radial)>.5:
                radial=np.where(radial<0,radial+1,radial)
            rim=np.linalg.norm(wheel_face[:,1:],axis=1)
            rim=4*(rim-np.linalg.norm(points[:,1:]-np.asarray(wheel)[1:],axis=1).min())
            normalized=np.column_stack((.04+radial*.82+.43,rim+.22))
        uv=(tile_origin+5+np.clip(normalized,0,1)*(TILE-10))/SIZE
        yield [(float(a),float(b)) for a,b in uv]


def visual(resolution, parts):
    lod=WagonLod(resolution)
    for part in parts:
        faces=[tuple(face) for face in part["faces"]]
        finish=part["finish"]
        start=len(lod.faces)
        lod.geometry(part["points"],faces,finish,part["selection"])
        for index,coords in enumerate(face_uvs(part["local"],faces,finish,part["wood_axis"],part["wheel_center"],
                                               part.get("ribbon_uv")),start):
            lod.corner_uvs[index]=coords
        if normals:=part.get("corner_normals"):
            points=np.asarray(part["points"])
            for index,(face,corners) in enumerate(zip(faces,normals),start):
                a,b,c=points[list(face[:3])]
                direct=np.cross(b-a,c-a)
                direct/=np.linalg.norm(direct)
                # At a tight return in a stitched tab, a fully interpolated
                # vertex can point through the adjacent face.
                lod.corner_normals[index]=[tuple(n) if np.dot(n,direct)>.15 else tuple(direct)
                                           for n in corners]
    return lod


def memory(points):
    lod=WagonLod(1e15)
    for name,coords in points.items():
        lod.geometry(coords,[],group=name)
    return lod


def collision(resolution):
    lod=WagonLod(resolution)
    parts=[((-.643,.819,-1.431),(.643,1.028,1.323)),
           ((-.64,1.02,-1.397),(-.603,1.43,.45)),
           ((.603,1.02,-1.397),(.64,1.43,.45)),
           ((-.603,1.02,-1.455),(.603,1.43,-1.397))]
    if resolution!=1e13:
        parts.extend([((-.598,1.73,.548),(.598,1.80,.820)),
                      ((-.574,1.79,.507),(.574,2.052,.562))])
    for x in (-.93,.93):
        parts.extend([((x-.045,0,-1.48),(x+.045,1.02,-.59)),
                      ((x-.040,0,.58),(x+.040,.90,1.36))])
    for index,(start,end) in enumerate(parts,1):
        lod.box(start,end,group=f"Component{index:02}")
    if resolution==1e13:
        lod.mass=180
    return lod


def move_origin(point, origin):
    return tuple(value-offset for value,offset in zip(point,origin))


def centered(parts, origin):
    # Keep each mesh's pre-translation local coordinates for texture projection.
    return [dict(part,points=[move_origin(point,origin) for point in part["points"]])
            for part in parts]


def wagon_models(data, base_only):
    resolutions = ((1, "Wagon"), (4, "Wagon Low"))
    wagon = [visual(level, [part for part in data[key] if not part["selection"]]) for level, key in resolutions]
    wagon.extend(collision(level) for level in (1e13, 6e15, 7e15))
    wagon.append(memory(WAGON_MEMORY))
    write_model(DATA/"western_wagon.p3d",wagon)
    if base_only:
        return
    for name, pivot in RUNNING_GEAR_PIVOTS.items():
        lods = []
        for level, key in resolutions:
            pieces = []
            for part in data[key]:
                if part["selection"] != name:
                    continue
                points = [move_origin(point,pivot) for point in part["points"]]
                pieces.append(dict(part, points=points, selection=""))
            lods.append(visual(level, pieces))
        if name == "front_truck":
            points={anchor: [move_origin(p,pivot) for p in WAGON_MEMORY[anchor]]
                    for anchor in ("trace_bar_l","trace_bar_r","shaft_tip_l","shaft_tip_r")}
            lods.append(memory(points))
        write_model(DATA/f"western_{name}.p3d", lods)


def tack_models(data):
    harness=centered(data["Harness"],HARNESS_ORIGIN)
    harness_points={name:[move_origin(point,HARNESS_ORIGIN) for point in points]
                    for name,points in HARNESS_MEMORY.items()}
    low_harness=centered(data["Harness Low"],HARNESS_ORIGIN)
    write_model(DATA/"western_harness.p3d",[visual(1,harness),visual(4,low_harness),memory(harness_points)])
    endpoints={"line_start": [(0,0,-.5)], "line_end": [(0,0,.5)]}
    for key,name in (("Line","western_line"),("Trace","western_trace")):
        parts=centered(data[key],LINE_ORIGIN)
        write_model(DATA/(name+".p3d"),[visual(1,parts),visual(4,parts),memory(endpoints)])


def part_models(data, wagon_only, tack_only, base_only):
    if not tack_only:
        wagon_models(data,base_only)
    if not wagon_only and not base_only:
        tack_models(data)
    summary={name:{"points":sum(len(p["points"]) for p in parts),
                   "faces":sum(len(p["faces"]) for p in parts)} for name,parts in data.items()}
    print(json.dumps(summary,indent=2))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--textures",action="store_true")
    model_choice=parser.add_mutually_exclusive_group()
    model_choice.add_argument("--wagon-only",action="store_true")
    model_choice.add_argument("--tack-only",action="store_true")
    model_choice.add_argument("--base-only",action="store_true")
    args=parser.parse_args()
    DATA.mkdir(parents=True,exist_ok=True)
    if args.textures:
        if not args.tack_only:
            textures("wagon",PALETTE)
        if not args.wagon_only and not args.base_only:
            textures("tack",TACK_PALETTE)
    part_models(json.loads((ART/"wagon_meshes.json").read_text()),args.wagon_only,args.tack_only,args.base_only)


if __name__=="__main__":
    main()
