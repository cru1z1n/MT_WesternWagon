"""Render the editable wagon in Blender without changing the saved art source."""

from pathlib import Path

import bpy
from mathutils import Vector


ART=Path(__file__).resolve().parent


def look_at(obj, point):
    obj.rotation_euler=(Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()


def add_area(name, position, power, diameter, color):
    lamp=bpy.data.lights.new(name,"AREA")
    lamp.energy=power
    lamp.shape="DISK"
    lamp.size=diameter
    lamp.color=color
    obj=bpy.data.objects.new(name,lamp)
    bpy.context.collection.objects.link(obj)
    obj.location=position
    look_at(obj,(0,-.4,.7))


def add_preview_surface(material):
    """Approximate the engine material finishes for inspection in Blender."""
    nodes=material.node_tree.nodes
    links=material.node_tree.links
    base=material.diffuse_color[:3]
    coord=nodes.new("ShaderNodeTexCoord")
    noise=nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value=6
    noise.inputs["Detail"].default_value=3
    multiply=nodes.new("ShaderNodeVectorMath")
    multiply.operation="MULTIPLY"
    grain=material.name in ("oak","ash","paint")
    multiply.inputs[1].default_value=(43,6,38) if grain else (16,16,16)
    links.new(coord.outputs["Object"],multiply.inputs[0])
    links.new(multiply.outputs["Vector"],noise.inputs["Vector"])
    ramp=nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position=.17
    ramp.color_ramp.elements[0].color=(*(value*.41 for value in base),1)
    ramp.color_ramp.elements[1].position=.80
    ramp.color_ramp.elements[1].color=(*(value*1.36 for value in base),1)
    links.new(noise.outputs["Fac"],ramp.inputs["Fac"])
    shader=nodes.get("Principled BSDF")
    links.new(ramp.outputs["Color"],shader.inputs["Base Color"])
    bump=nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value=.22
    bump.inputs["Distance"].default_value=.010
    links.new(noise.outputs["Fac"],bump.inputs["Height"])
    links.new(bump.outputs["Normal"],shader.inputs["Normal"])


def main():
    bpy.ops.wm.open_mainfile(filepath=str(ART/"Western wagon.blend"))
    for mat in bpy.data.materials:
        add_preview_surface(mat)
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0,0,-.013))
    ground=bpy.context.object
    mat=bpy.data.materials.new("Studio ground")
    mat.diffuse_color=(.075,.067,.05,1)
    ground.data.materials.append(mat)
    add_area("Key",(-3,-4,7.5),1950,5,(1,.78,.57))
    add_area("Soft fill",(4,-1,4),810,4,(.64,.77,1))
    add_area("Rear rim",(-2,4,3.5),1850,2,(1,.91,.76))
    scene=bpy.context.scene
    scene.world=bpy.data.worlds.new("Studio")
    scene.world.use_nodes=True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value=(.22,.21,.19,1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value=.55
    camera=bpy.data.objects.new("Wagon camera",bpy.data.cameras.new("Wagon camera"))
    scene.collection.objects.link(camera)
    scene.camera=camera
    camera.location=(6,-5.7,4.3)
    look_at(camera,(-.08,-.91,.76))
    camera.data.type="ORTHO"
    camera.data.ortho_scale=6.25
    scene.render.engine="CYCLES"
    scene.cycles.samples=24
    scene.cycles.use_denoising=True
    scene.render.resolution_x=1200
    scene.render.resolution_y=800
    scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"
    scene.render.filepath=str(ART/"Western wagon preview.png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
