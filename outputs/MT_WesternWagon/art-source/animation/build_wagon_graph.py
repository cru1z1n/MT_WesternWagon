"""Add the wagon's bench pose to the locally installed Survivor Animations graph.

The generated, local test overlay shares the original graph resource prefix.
The generator and its additions are the reproducible source. It does not copy
Workshop graphs into the distributed wagon package or patch the installed PBO.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
WORKSHOP = Path(r"D:/games/steamapps/workshop/content/221100/2918418331/Addons/player_main.pbo")
PREFIX = r"DZ\anims\workspaces\player\player_main"
FILES = ("player_main.agr", "player_main.ast", "player_main.asi", "Vehicles.agf")
STEER_TYPE = 27
WAGON = "MTWW_Wagon"
SENTINEL = "MTWW_WagonReinGraph"
VANILLA_COLUMN = "Truck_01_cargo"
REQUIRED_VARIABLES = ("FacialState", "HorseCrouch", "ItemInHandsType", "VehiclePedals")
HEADER = struct.Struct("<5I")


def read_bank(path):
    buffer = path.read_bytes()
    cursor = 0

    def string():
        nonlocal cursor
        end = buffer.index(0, cursor)
        value = buffer[cursor:end].decode("ascii")
        cursor = end + 1
        return value

    def record():
        nonlocal cursor
        values = HEADER.unpack_from(buffer, cursor)
        cursor += HEADER.size
        return values

    if len(buffer) < 21 or buffer[-21] != 0 or hashlib.sha1(buffer[:-21]).digest() != buffer[-20:]:
        raise ValueError(f"PBO checksum mismatch in {path}")
    if string() != "" or record()[0] != int.from_bytes(b"sreV", "little"):
        raise ValueError("Expected a DayZ PBO property header")
    properties = {}
    while name := string():
        properties[name.lower()] = string()
    if properties.get("prefix", "").lower() != PREFIX.lower():
        raise ValueError(f"Installed graph has an unexpected prefix: {properties}")
    rows = []
    while name := string():
        storage, _, _, _, size = record()
        rows.append((name.lower(), storage, size))
    if record() != (0, 0, 0, 0, 0):
        raise ValueError("Could not read PBO entry terminator")
    sources = {}
    wanted = {name.lower(): name for name in FILES}
    for name, storage, size in rows:
        if name in wanted:
            if storage or wanted[name] in sources:
                raise ValueError(f"Unsupported or duplicate graph entry {name}")
            sources[wanted[name]] = buffer[cursor:cursor+size]
        cursor += size
    if cursor != len(buffer)-21 or set(sources) != set(FILES):
        raise ValueError("The installed graph bank is missing required resources")
    return sources, hashlib.sha256(buffer).hexdigest()


def edit(text, pattern, transform, label):
    matches = list(re.finditer(pattern, text, re.MULTILINE))
    if len(matches) != 1:
        raise ValueError(f"Expected one {label}, found {len(matches)}")
    original = matches[0]
    return text[:original.start()] + transform(original[0]) + text[original.end():]


def add_variable(main):
    for name in REQUIRED_VARIABLES:
        if not re.search(rf'^   AnimSrcGCTVar\w+ {name} \{{$', main, re.MULTILINE):
            raise ValueError(f"The modern Survivor Animations graph does not define {name}")
    vehicle = re.search(r'^   AnimSrcGCTVarInt VehicleType \{\n[^}]+\}',main,re.MULTILINE)
    limit = re.search(r'MaxValue (\d+)',vehicle[0]) if vehicle else None
    if not limit or int(limit[1]) < STEER_TYPE:
        raise ValueError(f"VehicleType {STEER_TYPE} is outside the graph range")
    variable = f'   AnimSrcGCTVarBool {SENTINEL} {{\n   }}\n'
    return edit(main,r'^   AnimSrcGCTVarBool HorseCrouch \{\n[^}]*\}\n',
                lambda old:old+variable,"HorseCrouch declaration")


def add_columns(template):
    for group in ("Vehicle", "VehicleActions"):
        pattern=rf'^  AnimSetTemplateSource_AnimationGroup "[^\n]+\n   Name "{group}"\n[\s\S]*?^  \}}'

        def column(block):
            def ordered_columns(previous):
                names = re.findall(r'^    "([^"]+)"$', previous, re.MULTILINE)
                if VANILLA_COLUMN not in names:
                    raise ValueError(f"{group} is missing the stock truck column")
                # DayZ searches the template's columns in ordinal order.
                return "   Columns {\n" + "".join(f'    "{name}"\n' for name in sorted(set(names + [WAGON]))) + "   }"

            return edit(block, r'^   Columns \{\n(?:    "[^"]+"\n)+   \}', ordered_columns, group+" vehicle columns")

        template=edit(template,pattern,column,group+" group")
    return template


def clip_reference(name):
    directory = ROOT/"MT_WesternWagon/anims/clips"
    metadata=(directory/(name+".anm.meta")).read_text(encoding="ascii")
    reference=re.search(r'\bName "(\{[A-F0-9]{16}\}[^\"]+\.anm)"',metadata)
    if not reference or not (directory/(name+".anm")).is_file():
        raise ValueError(f"Missing native clip or GUID: {name}")
    return reference[1]


def add_instances(asi):
    idle=clip_reference("mt_wagon_rein_idle")
    steer=clip_reference("mt_wagon_rein_steer")
    override={"DriverIdle":idle,"DriverAimIdle":idle,"DriverSteeringMain":steer,
              "DriverSteeringExtreme":steer}
    copied=set()
    selector=re.compile(r'^  AnimSetInstanceSource_Line "(Vehicle|VehicleActions)\.'
                        rf'{VANILLA_COLUMN}\.([^"\n]+)" \{{\n(?:   [^\n]+\n)+^  \}}\n',re.MULTILINE)

    def copy(match):
        group,slot=match[1],match[2]
        result=match[0].replace(f"{group}.{VANILLA_COLUMN}.",f"{group}.{WAGON}.",1)
        if group=="Vehicle" and slot in override:
            result=edit(result,r'^   Resource "[^"\n]+"$',
                        lambda _:f'   Resource "{override[slot]}"',slot+" source")
            copied.add(slot)
        return match[0]+result

    patched,count=selector.subn(copy,asi)
    if count<30 or copied!=set(override):
        raise ValueError(f"Stock driver animation slots appear incomplete: {count}, {copied}")
    return patched,count


def scoped_blend(name, disabled, enabled):
    return f'''    AnimSrcNodeBlendT {name} {{
     EditorPos -9.6 6.1
     BlendTime "0.0"
     BlendFn S
     TriggerOn ""
     TriggerOff ""
     Condition "VehicleType == {STEER_TYPE}"
     Child0 "{disabled}"
     Child1 "{enabled}"
     OptimizeMin 1
     OptimizeMax 1
     SelectMainPath 0
    }}
'''


def add_vehicle(vehicles):
    if re.search(rf'VehicleType\s*==\s*{STEER_TYPE}\b',vehicles) or WAGON in vehicles:
        raise ValueError(f"VehicleType {STEER_TYPE} is already assigned")
    truck_state=(rf'^      AnimSrcNodeState {VANILLA_COLUMN} \{{\n(?:       [^\n]+\n)+      \}}\n')
    vehicles=edit(vehicles,truck_state,lambda old:old+old.replace(VANILLA_COLUMN,WAGON)
                  .replace('StartCondition "VehicleType == 1"',f'StartCondition "VehicleType == {STEER_TYPE}"'),
                  "stock truck state")
    for pair in ("G","_ActionG"):
        group=rf'^    AnimSrcNodeGroupSelect {VANILLA_COLUMN}{pair} \{{\n(?:     [^\n]+\n)+    \}}\n'
        vehicles=edit(vehicles,group,lambda old:old+old.replace(VANILLA_COLUMN,WAGON),
                      "stock truck animation selector "+pair)

    idle=scoped_blend("MTWW_BenchPoseBlend","DriverIdleBlend","MTWW_WagonSteering")
    steer='''    AnimSrcNodePose MTWW_WagonSteering {
     EditorPos -8.0 7.1
     Source "Vehicle.DriverSteeringMain"
     Time "clamp((VehicleSteering*0.5)+0.5, 0.0, 1.0)"
    }
'''
    driver=r'^    AnimSrcNodeBlendTAdd DriverFacialT \{\n(?:     [^\n]+\n)+    \}\n'
    vehicles=edit(vehicles,driver,lambda old:old.replace('Child0 "DriverIdleBlend"','Child0 "MTWW_BenchPoseBlend"')+idle+steer,
                  "driver idle and facial layer")

    # The wood bench uses the same entry/exit, facial layers and driver
    # state machine. During a wagon ride, keep the authored arm and finger
    # rotations instead of resolving the generic steering-wheel IK targets.
    native_ik=r'^    AnimSrcNodeWeaponIk VehicleWeaponIK \{\n     EditorPos [^\n]+\n     Child "VehicleIK"\n'
    bypass=scoped_blend("MTWW_WagonVehiclePose","VehicleIK","MotoSuspensionB")
    vehicles=edit(vehicles,native_ik,lambda old:bypass+old.replace('Child "VehicleIK"','Child "MTWW_WagonVehiclePose"'),
                  "vehicle final IK output")
    for name in ("TagVehicleIdle","TagVehicleGetIn","TagVehicleGetOut"):
        if name not in vehicles:
            raise ValueError(f"Vehicle state tag lost: {name}")
    return vehicles


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bank",type=Path,default=WORKSHOP)
    parser.add_argument("--output",type=Path,required=True)
    options=parser.parse_args()
    original,bank_hash=read_bank(options.bank)
    graphs={name:blob.decode("utf-8").replace("\r\n","\n") for name,blob in original.items()}
    graphs["player_main.agr"]=add_variable(graphs["player_main.agr"])
    graphs["player_main.ast"]=add_columns(graphs["player_main.ast"])
    graphs["player_main.asi"],rows=add_instances(graphs["player_main.asi"])
    graphs["Vehicles.agf"]=add_vehicle(graphs["Vehicles.agf"])
    options.output.mkdir(parents=True,exist_ok=True)
    outputs={}
    for name,text in graphs.items():
        newlines=b"\r\n" if b"\r\n" in original[name] else b"\n"
        value=text.encode("utf-8").replace(b"\n",newlines)
        (options.output/name).write_bytes(value)
        outputs[name]=hashlib.sha256(value).hexdigest()
    receipt={"base": str(options.bank),"base_sha256": bank_hash,"prefix": PREFIX,
             "vehicle_type": STEER_TYPE,"sentinel": SENTINEL,"copied_vehicle_entries": rows,
             "original_file_hashes": {name:hashlib.sha256(value).hexdigest() for name,value in original.items()},
             "output_file_hashes": outputs}
    print(json.dumps(receipt,indent=2))


if __name__=="__main__":
    main()
