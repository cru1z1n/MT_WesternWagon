"""Author the wagon's seated rein poses on the original DayZ survivor rig.

The steering clip is a pose sweep rather than a timed action. The stock
Truck_01_cargo nodes read it from -1 to +1 using VehicleSteering.
"""

import argparse
import hashlib
from pathlib import Path
import sys

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "outputs/MT_ShoppingTrolley/art-source/animation"))
import author_gait as gait
from author_gait import Pose, Rig, SIDES, angles, basis, normalized, shortest


RUNTIME = ROOT / "MT_WesternWagon/anims"
SCOPE = "AMTMods/MT_WesternWagon/anims"
IDLE = "mt_wagon_rein_idle"
STEER = "mt_wagon_rein_steer"
# The same root reported by the settled native V3S bench pose.
SEAT_ROOT = np.array((0., 1.69, .79))
FEET = (np.array((.184, 1.105, 1.115)), np.array((-.155, 1.103, 1.079)))


def palm_target(sign, steer):
    # The FBX left hand is +X while the wagon runtime left side is −X.
    draw = max(0., -sign*steer)
    give = max(0., sign*steer)
    return np.array((sign*(.215 + .026*draw - .013*give),
                     1.979 + .016*draw - .007*give,
                     1.139 - .063*draw + .046*give)) - SEAT_ROOT


def fit_hand(pose, side, sign, steer):
    medial = max(0., -sign*steer)
    forward = normalized(np.array((-sign*(.12 + .09*medial), -.18 + .08*medial, .98)))
    across = normalized(np.array((sign*.10, .970, .11)))
    rest = pose.rig.rest
    hand = side+"Hand"
    wrist_to_knuckle = rest[hand+"Middle1"][:3,3]-rest[hand][:3,3]
    breadth = rest[hand+"Index1"][:3,3]-rest[hand+"Pinky1"][:3,3]
    orient = basis(forward,across) @ basis(wrist_to_knuckle,breadth).T
    grip = palm_target(sign, steer)
    wrist = grip - .68 * (orient @ wrist_to_knuckle)
    pose.limb(side+"Arm", side+"ForeArm", hand, wrist, np.array((sign*.28,-.94,-.18)))
    pose.orient(hand,orient @ rest[hand][:3,:3])

    # The vertical strap runs beneath the thumb and is retained by curled
    # fingers rather than by a flat steering-wheel grip.
    inward = sign * normalized(np.cross(forward,across))
    for finger, curl in (("Index",.91),("Middle",1.0),("Ring",1.08),("Pinky",1.15)):
        bones = [hand+finger+str(i) for i in (1,2,3)]
        turn1,turn2,turn3 = np.radians(np.array((52.,109.,149.))*curl)
        first = forward*np.cos(turn1) + inward*np.sin(turn1)
        second = forward*np.cos(turn2) + inward*np.sin(turn2)
        third = forward*np.cos(turn3) + inward*np.sin(turn3)
        pose.aim(bones[0],bones[1],first)
        pose.aim(bones[1],bones[2],second)
        pose.turn(bones[2],shortest(second,third))
    thumb = [hand+"Thumb"+str(i) for i in (1,2,3)]
    first = normalized(.78*forward-.16*across+.62*inward)
    second = normalized(.53*forward-.66*across+.51*inward)
    pose.aim(thumb[0],thumb[1],first)
    pose.aim(thumb[1],thumb[2],second)

    palm = pose.pos(hand)+.68*(pose.pos(hand+"Middle1")-pose.pos(hand))
    assert np.linalg.norm(palm-grip) < .002, (side,steer,palm,grip)
    thumb_contact = np.linalg.norm(pose.pos(thumb[2])-pose.pos(hand+"Middle3"))
    assert thumb_contact < .036, (side,steer,thumb_contact)
    elbow = pose.pos(side+"ForeArm")
    bend = np.degrees(np.arccos(np.dot(normalized(pose.pos(side+"Arm")-elbow),
                                      normalized(pose.pos(hand)-elbow))))
    assert 75. < bend < 150., (side,steer,bend)
    return palm + SEAT_ROOT, bend


def seated(rig, steer, inhale=0.):
    pose = Pose(rig)
    pose.local["Pelvis"][:3,3] = (0.,.209,.019)
    pose.turn("Pelvis",angles(-7.))
    pose.turn("Spine1",angles(7.+.7*inhale,-3.6*steer,1.45*steer))
    pose.turn("Spine2",angles(2.,-1.2*steer))
    pose.turn("Neck",angles(-2.,1.1*steer))
    hands=[]
    for (side,sign),foot in zip(SIDES,FEET):
        pose.limb(side+"UpLeg",side+"Leg",side+"Foot",foot-SEAT_ROOT,
                  np.array((sign*.25,.70,.75)))
        pose.orient(side+"Foot",angles(-3.,sign*7.) @ rig.rest[side+"Foot"][:3,:3])
        assert np.linalg.norm(pose.pos(side+"Foot")-(foot-SEAT_ROOT)) < .001
        hands.append(fit_hand(pose,side,sign,steer))
    return pose, hands


def write_native_sources():
    clips=RUNTIME/"clips"
    clips.mkdir(parents=True,exist_ok=True)
    names=(IDLE,STEER)
    for name in names:
        guid=hashlib.sha256(f"MT_WesternWagon:{name}".encode()).hexdigest()[:16].upper()
        resource=f"{{{guid}}}{SCOPE}/clips/{name}.anm"
        metadata=f'''MetaFileClass {{
 Name "{resource}"
 Configurations {{
  TXAResourceClass PC {{
   SourceFile "{name}.txa"
  }}
  TXAResourceClass XBOX_ONE : PC {{
  }}
  TXAResourceClass PS4 : PC {{
  }}
  TXAResourceClass LINUX : PC {{
  }}
 }}
}}
'''
        (clips/(name+".anm.meta")).write_text(metadata,encoding="ascii")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pipeline",type=Path,default=Path.home()/"Downloads/DayZ_Anim_Pipeline.zip")
    args=parser.parse_args()
    rig=Rig(args.pipeline)
    gait.HERE=HERE
    idle=[seated(rig,0.,v)[0] for v in np.sin(np.linspace(0.,2*np.pi,61))]
    assert max(np.linalg.norm(idle[0].local[b]-idle[-1].local[b]) for b in rig.order) < 1e-6
    poses, tests=zip(*(seated(rig,s) for s in np.linspace(-1.,1.,31)))
    assert all(np.linalg.norm(poses[0].pos(side+"Foot")-p.pos(side+"Foot")) < 1e-6
               for p in poses for side,_ in SIDES)
    gait.write_clip(IDLE,rig,idle)
    gait.write_clip(STEER,rig,poses)
    write_native_sources()
    for label,sample in (("left input",0),("center",15),("right input",30)):
        print(label,[(tuple(round(float(x)*a,3) for x,a in zip(palm,(-1,1,1))),round(bend,2))
                     for palm,bend in tests[sample]],flush=True)


if __name__=="__main__":
    main()
