"""Render the left, neutral and right TXA poses on the skinned survivor."""

from pathlib import Path
import sys
from types import SimpleNamespace

import bpy
from mathutils import Matrix, Vector


HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[3]
OUT=Path(sys.argv[sys.argv.index("--")+1]) if "--" in sys.argv else HERE
OUT.mkdir(exist_ok=True,parents=True)
sys.path.insert(0,str(ROOT/"outputs/MT_ShoppingTrolley/art-source"))
from preview_trolley import aim, load_mesh

sys.path.append(str(Path.home()/"AppData/Roaming/Blender Foundation/Blender/4.2/scripts/addons"))
import DayzAnimationTools.Import.ImportTxa as importer
import DayzAnimationTools.Types.Txa as txa


def material(name,color,roughness):
    mat=bpy.data.materials.new(name)
    mat.use_nodes=True
    bsdf=mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value=(*color,1)
    bsdf.inputs["Roughness"].default_value=roughness
    return mat


def study_strap(start,end,finish):
    # Short rein lead only. This studio view shows hand geometry.
    direction=(end-start).normalized()
    bpy.ops.mesh.primitive_cube_add(size=1,location=(start+end)*.5)
    ribbon=bpy.context.object
    ribbon.dimensions=(.006,(end-start).length,.022)
    ribbon.rotation_euler=direction.to_track_quat("Y","Z").to_euler()
    ribbon.data.materials.append(finish)
    return ribbon


def main():
    importer.SURVIVOR_IK_ANIM_BONES=txa.SURVIVOR_IK_ANIM_BONES_L+txa.SURVIVOR_IK_ANIM_BONES_R
    rig=next(o for o in bpy.data.objects if o.type=="ARMATURE" and o.pose.bones.get("Pelvis"))
    rig.name="_DayZ_Character"
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    for bone in rig.pose.bones:
        for constraint in bone.constraints:
            constraint.mute=True
        bone.matrix_basis=Matrix.Identity(4)
    source=HERE/"mt_wagon_rein_steer.txa"
    importer.load(SimpleNamespace(filepath=str(source),files=[SimpleNamespace(name=source.name)]),
                  bpy.context,txa.TxaImportSettings())
    takes=[]
    for label,frame in (("Left",0),("Neutral",15),("Right",30)):
        bpy.context.scene.frame_set(frame)
        bpy.context.view_layer.update()
        actor=bpy.data.objects["Male_body"].evaluated_get(bpy.context.evaluated_depsgraph_get())
        skin=actor.to_mesh()
        points=[actor.matrix_world@v.co for v in skin.vertices]
        faces=[tuple(p.vertices) for p in skin.polygons]
        actor.to_mesh_clear()
        palms=[]
        for side in ("Left","Right"):
            wrist=rig.pose.bones[side+"Hand"].head
            knuckle=rig.pose.bones[side+"HandMiddle1"].head
            palms.append(rig.matrix_world@(wrist+(knuckle-wrist)*.68))
        takes.append((label,points,faces,palms))

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    body_finish=material("Survivor study",(.17,.255,.28),.7)
    rein_finish=material("Leather",(.072,.030,.016),.71)
    atlas=HERE.parent/"Textures/wagon_co.png"
    load_mesh(ROOT/"MT_WesternWagon/data/western_wagon.p3d",atlas)
    neutral_root=Vector((0,.79,1.69))
    visible=[]
    for label,points,faces,palms in takes:
        skin=bpy.data.meshes.new(label)
        skin.from_pydata(points,[],faces)
        skin.update()
        actor=bpy.data.objects.new(label,skin)
        scene.collection.objects.link(actor)
        actor.location=neutral_root
        actor.data.materials.append(body_finish)
        for poly in skin.polygons:
            poly.use_smooth=True
        straps=[]
        for side,palm in zip((-1,1),palms):
            start=palm+neutral_root
            straps.append(study_strap(start,Vector((side*.14,1.86,1.81)),rein_finish))
        visible.append((label,[actor,*straps]))
    scene.world=bpy.data.worlds.new("Soft daylight")
    scene.world.use_nodes=True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value=(.78,.80,.83,1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value=.46
    for name,pos,power in (("Main",(2.,4.5,5.6),475),("Fill",(-2.2,2.5,3.6),285)):
        light=bpy.data.lights.new(name,"AREA")
        light.energy=power
        light.size=3.
        ob=bpy.data.objects.new(name,light)
        scene.collection.objects.link(ob)
        ob.location=pos
        aim(ob,(0,1.,1.9))
    camera=bpy.data.objects.new("Seat study",bpy.data.cameras.new("Seat study"))
    scene.collection.objects.link(camera)
    scene.camera=camera
    camera.location=(2.55,3.68,2.59)
    aim(camera,(0,1.00,1.87))
    camera.data.type="ORTHO"
    camera.data.ortho_scale=1.98
    scene.render.engine="CYCLES"
    scene.cycles.samples=14
    scene.cycles.use_denoising=True
    scene.render.resolution_x=700
    scene.render.resolution_y=770
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"
    for i,(label,_) in enumerate(visible):
        for j,(_,actors) in enumerate(visible):
            for obj in actors:
                obj.hide_render=(j!=i)
        scene.render.filepath=str(OUT/(label+".png"))
        bpy.ops.render.render(write_still=True)

    camera.location=(2.1,3.4,2.48)
    aim(camera,(.025,1.12,1.985))
    camera.data.ortho_scale=.86
    scene.render.resolution_x=950
    scene.render.resolution_y=660
    for i,(label,_) in enumerate(visible):
        for j,(_,actors) in enumerate(visible):
            for obj in actors:
                obj.hide_render=(j!=i)
        scene.render.filepath=str(OUT/(label+" grip.png"))
        bpy.ops.render.render(write_still=True)


if __name__=="__main__":
    main()
