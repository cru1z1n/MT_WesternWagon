"""Build the original wagon, harness, and straight line in Blender 4.2.

Run with Blender --background --factory-startup --python author_wagon.py.
The interchange JSON uses DayZ's X/right, Y/up, Z/forward convention.
"""

import json
from math import cos, sin, tau
from pathlib import Path

import bpy
from mathutils import Vector


ART = Path(__file__).resolve().parent
MATERIALS = {
    "oak": (0.27, 0.151, 0.076, 1.0),
    "ash": (0.38, 0.244, 0.139, 1.0),
    "paint": (0.145, 0.188, 0.105, 1.0),
    "iron": (0.082, 0.085, 0.079, 1.0),
    "leather": (0.145, 0.075, 0.037, 1.0),
    "brass": (0.40, 0.255, 0.104, 1.0),
    "line": (0.105, 0.052, 0.023, 1.0),
    "tack_body": (.090, .038, .020, 1.0),
    "tack_edge": (.037, .015, .009, 1.0),
    "tack_liner": (.145, .060, .028, 1.0),
    "tack_thread": (.312, .217, .105, 1.0),
    "tack_brass": (.29, .174, .071, 1.0),
    "tack_steel": (.094, .081, .064, 1.0),
    "tack_rein": (.067, .028, .016, 1.0),
    "tack_trace": (.083, .036, .020, 1.0),
}


def blender_point(p):
    return Vector((p[0], -p[2], p[1]))


def dayz_point(p):
    return (p.x, p.z, -p.y)


def link(obj, collection, finish, selection):
    for old in list(obj.users_collection):
        old.objects.unlink(obj)
    collection.objects.link(obj)
    obj.data.materials.append(bpy.data.materials[finish])
    obj["finish"] = finish
    obj["selection"] = selection
    return obj


def mesh(collection, name, points, faces, finish, selection=""):
    data = bpy.data.meshes.new(name)
    data.from_pydata([blender_point(p) for p in points], [], faces)
    data.update()
    obj = bpy.data.objects.new(name, data)
    return link(obj, collection, finish, selection)


def curve_normals(obj, sharp_edge=None):
    for poly in obj.data.polygons:
        poly.use_smooth=len(poly.vertices)==4
    if sharp_edge is not None:
        for edge in obj.data.edges:
            edge.use_edge_sharp=sharp_edge(*edge.vertices)
    obj["native_smooth_normals"]=True
    return obj


def box(collection, name, center, size, finish, selection="", bevel=0.006, angle=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=blender_point(center))
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = (size[0], size[2], size[1])
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.rotation_euler.z = angle
    if bevel:
        modifier = obj.modifiers.new("Rounded timber edges", "BEVEL")
        modifier.width = bevel
        modifier.segments = 1
    obj["wood_axis"] = max(range(3), key=lambda i: size[i])
    return link(obj, collection, finish, selection)


def beam(collection, name, start, end, width, depth, finish, selection="", bevel=0.007):
    start, end = blender_point(start), blender_point(end)
    obj = box(collection, name, dayz_point((start + end) / 2),
              (width, depth, (end - start).length), finish, selection, bevel)
    obj.rotation_euler = (end - start).to_track_quat("-Y", "Z").to_euler()
    obj["wood_axis"] = 2
    return obj


def bolt(collection, name, start, end, radius, finish="iron", selection="", sides=10):
    a, b = blender_point(start), blender_point(end)
    bpy.ops.mesh.primitive_cylinder_add(vertices=sides, radius=radius, depth=(b-a).length,
                                      location=(a+b)/2)
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = (b - a).to_track_quat("Z", "X").to_euler()
    return link(obj, collection, finish, selection)


def ring(collection, name, center, width, inner, outer, segments, finish, selection,
         first=0.0, sweep=tau, faces_front=False):
    # Four rows form the inner/outer surfaces and the two flat cheeks.
    x, y, z = center
    closed = abs(sweep - tau) < 0.0001
    count = segments if closed else segments + 1
    rows = []
    for side, radius in ((-1,inner),(-1,outer),(1,outer),(1,inner)):
        for a in (first+sweep*i/segments for i in range(count)):
            if faces_front:
                rows.append((x+sin(a)*radius,y+cos(a)*radius,z+side*width/2))
            else:
                rows.append((x+side*width/2,y+cos(a)*radius,z+sin(a)*radius))
    faces = []
    for r in range(4):
        other = (r+1)%4
        for i in range(segments):
            following = (i+1)%count
            faces.append((r*count+i,r*count+following,other*count+following,other*count+i))
    if not closed:
        faces.extend(((0,count,count*2,count*3),
                      (count-1,count*4-1,count*3-1,count*2-1)))
    obj = mesh(collection, name, rows, faces, finish, selection)
    obj["wheel_center"] = center
    return obj


def forged_eye(collection,name,center,width,inner,outer,sides,finish,selection="",faces_front=False):
    """Beveled forged ring without narrowing the usable opening."""
    half=width/2
    radial=(outer-inner)*.24
    profile=((inner,-half*.55),(inner+radial,-half),(outer-radial,-half),(outer,-half*.55),
             (outer,half*.55),(outer-radial,half),(inner+radial,half),(inner,half*.55))
    x,y,z=center
    points,faces=[],[]
    for radius,depth in profile:
        for k in range(sides):
            angle=tau*k/sides
            right=sin(angle)*radius
            up=cos(angle)*radius
            pos=(x+right,y+up,z+depth) if faces_front else (x+depth,y+up,z+right)
            points.append(pos)
    for j in range(len(profile)):
        next_row=(j+1)%len(profile)
        for k in range(sides):
            k1=(k+1)%sides
            faces.append((j*sides+k,j*sides+k1,next_row*sides+k1,next_row*sides+k))
    obj=mesh(collection,name,points,faces,finish,selection)
    return curve_normals(obj,lambda i,j:i//sides==j//sides)


def round_path(path,steps):
    """Soften elbows while keeping designed end points and fitted bounds."""
    controls=[Vector(p) for p in path]
    points=[]
    for i in range(len(controls)-1):
        a=controls[max(0,i-1)]
        b,c=controls[i:i+2]
        d=controls[min(len(controls)-1,i+2)]
        for j in range(steps):
            t=j/steps
            value=b+((c-a)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t)/2
            points.append(Vector([min(max(v,min(p,q)),max(p,q)) for v,p,q in zip(value,b,c)]))
    return points+[controls[-1]]


def bend_rail(collection,name,path,radius,high):
    sides=12 if high else 6
    points,faces=[],[]
    path=round_path(path,5 if high else 2)
    for i,p in enumerate(path):
        tangent=(path[min(len(path)-1,i+1)]-path[max(0,i-1)]).normalized()
        across=Vector((1,0,0))
        across=(across-tangent*across.dot(tangent)).normalized()
        normal=tangent.cross(across).normalized()
        for j in range(sides):
            a=tau*j/sides
            points.append(p+radius*(cos(a)*across+sin(a)*normal))
    faces.append(tuple(reversed(range(sides))))
    for i in range(len(path)-1):
        for j in range(sides):
            next_corner=(j+1)%sides
            faces.append((i*sides+j,i*sides+next_corner,(i+1)*sides+next_corner,(i+1)*sides+j))
    faces.append(tuple(range(len(points)-sides,len(points))))
    return curve_normals(mesh(collection,name,points,faces,"iron"))


def strap_frame(path, index, width_axis):
    a = Vector(path[max(0,index-1)])
    b = Vector(path[min(len(path)-1,index+1)])
    tangent=(b-a).normalized()
    across=Vector(width_axis)
    side=(across-tangent*across.dot(tangent)).normalized()
    return side,side.cross(tangent).normalized()


def strap(collection, name, path, width, finish="tack_body", thickness=.012, width_axis=(1,0,0), steps=1):
    """Solid strap with rolled edges and flat, thin faces."""
    if steps>1:
        path=round_path(path,steps)
    points = []
    profile=((-1,-.57),(-.87,-1),(.87,-1),(1,-.57),(1,.57),(.87,1),(-.87,1),(-1,.57))
    stride=len(profile)
    for index, pos in enumerate(path):
        side,normal=strap_frame(path,index,width_axis)
        p = Vector(pos)
        for w,h in profile:
            points.append(p+side*width*w/2+normal*thickness*h/2)
    faces=[tuple(reversed(range(stride)))]
    for row in range(len(path)-1):
        for i in range(stride):
            step=(i+1)%stride
            faces.append((stride*row+i,stride*row+step,stride*(row+1)+step,stride*(row+1)+i))
    end=stride*(len(path)-1)
    faces.append(tuple(end+i for i in range(stride)))
    obj=mesh(collection,name,points,faces,finish)
    if len(path)>2:
        curve_normals(obj,lambda i,j:i%stride==j%stride)
        distances=[0.]
        for a,b in zip(path,path[1:]):
            distances.append(distances[-1]+(Vector(b)-Vector(a)).length)
        obj["ribbon_u"]=[d/distances[-1] for d in distances for _ in profile]
        obj["ribbon_v"]=[(width_position+1)/2 for _ in path for width_position,_ in profile]
    return obj


def stitched_band(collection,name,path,width,thickness,width_axis,outside,high):
    """Undercut edge, inset leather face and two lines of hand stitching."""
    path=round_path(path,3) if high else path
    strap(collection,name+" edge",path,width,"tack_edge",thickness,width_axis)
    frames=[strap_frame(path,i,width_axis) for i in range(len(path))]
    face=[Vector(point)+normal*outside*(thickness*.36)
          for point,(_,normal) in zip(path,frames)]
    strap(collection,name,face,width*.85,"tack_body",thickness*.38,width_axis)
    if not high:
        return
    points,faces=[],[]
    distance_to_stitch=.018
    for index,(a,b) in enumerate(zip(face,face[1:])):
        length=(b-a).length
        tangent=(b-a).normalized()
        while distance_to_stitch<length:
            factor=distance_to_stitch/length
            side=frames[index][0].lerp(frames[index+1][0],factor).normalized()
            normal=frames[index][1].lerp(frames[index+1][1],factor).normalized()*outside
            surface=a.lerp(b,factor)+normal*(thickness*.194)
            for edge in (-1,1):
                middle=surface+side*(width*.341*edge)
                offset=len(points)
                for height in (0,.0016):
                    for fore,wide in ((-1,-1),(-1,1),(1,1),(1,-1)):
                        points.append(middle+tangent*(fore*.004)+side*(wide*.00078)+normal*height)
                faces.extend(tuple(offset+i for i in face) for face in
                             ((0,1,2,3),(7,6,5,4),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)))
            distance_to_stitch+=.036
        distance_to_stitch-=length
    mesh(collection,name+" linen stitches",points,faces,"tack_thread")


def ash_shaft(collection, anchors, selection, high):
    # The steam-bent timber spans the whole shaft. Close the cap on each end
    # so the native shadow and highlights never break at a curvature change.
    control=[Vector(p) for p in anchors]
    centers=[]
    subdivisions=5 if high else 2
    for i in range(len(control)-1):
        a=control[max(0,i-1)]
        b,c=control[i:i+2]
        d=control[min(len(control)-1,i+2)]
        for j in range(subdivisions):
            t=j/subdivisions
            delta=(c-a)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t
            centers.append(b+delta/2)
    centers.append(control[-1])
    chamfer=[(-1,-.79),(-.79,-1),(.79,-1),(1,-.79),
             (1,.79),(.79,1),(-.79,1),(-1,.79)] if high else [(-1,-1),(1,-1),(1,1),(-1,1)]
    length=len(chamfer)
    points=[]
    for i,centre in enumerate(centers):
        tangent=(centers[min(len(centers)-1,i+1)]-centers[max(0,i-1)]).normalized()
        across=Vector((0,1,0)).cross(tangent).normalized()
        up=tangent.cross(across).normalized()
        taper=i/(len(centers)-1)
        points.extend(centre+across*(x*(.037-.008*taper))+up*(y*(.038-.008*taper))
                      for x,y in chamfer)
    faces=[tuple(reversed(range(length)))]
    for row in range(len(centers)-1):
        for i in range(length):
            following=(i+1)%length
            faces.append((row*length+i,row*length+following,(row+1)*length+following,
                          (row+1)*length+i))
    faces.append(tuple(range(len(points)-length,len(points))))
    return mesh(collection,"Steam-bent ash shaft",points,faces,"ash",selection)


def make_wheel(collection, label, center, radius, high):
    x,y,z = center
    segments = 40 if high else 16
    spoke_count = 12 if radius > .55 else 10
    tire_width = .082 if radius > .55 else .074
    ring(collection, "Forged tire", center, tire_width, radius-.017, radius,
         segments, "iron", label)
    if high:
        for i in range(6):
            ring(collection, "Bent ash felloe", center, tire_width-.012, radius-.084, radius-.016,
                 7, "ash" if i%3 else "oak", label, i*tau/6+.008, tau/6-.016)
    else:
        ring(collection, "Bent ash felloe", center, tire_width-.012, radius-.084, radius-.016,
             segments, "ash", label)
    for i in range(spoke_count):
        a = i*tau/spoke_count
        inner, outer = .094, radius-.072
        beam(collection, "Hickory spoke", (x,y+inner*cos(a),z+inner*sin(a)),
             (x,y+outer*cos(a),z+outer*sin(a)), .039, .043, "ash", label, .005 if high else 0)
    bolt(collection, "Wheel hub", (x-.095,y,z),(x+.095,y,z), .114, "oak", label, segments//2)
    for side in (-1,1):
        start = x+side*.066
        bolt(collection, "Hub ferrule", (start,y,z),(start+side*.035,y,z),
             .107, "iron", label, segments//2)
    outside = 1 if x > 0 else -1
    bolt(collection, "Grease cap", (x+outside*.097,y,z),(x+outside*.122,y,z),
         .052, "iron", label, max(8,segments//2))
    if high:
        bolt(collection, "Axle pin", (x+outside*.123,y-.055,z),(x+outside*.123,y+.055,z),
             .008, "brass", label, 8)


def make_chassis(collection, high):
    finish = .008 if high else 0
    bench_lift = .25
    for i in range(8):
        box(collection, "Bed board", ((i-3.5)*.158, .994, -.065),
            (.154,.062,2.675), "ash" if i in (1,4,7) else "oak", bevel=finish)
    for side in (-1,1):
        box(collection, "Underbed sill", (side*.48,.850,-.069),(.135,.18,2.57),
            "oak", bevel=finish)
        for i in range(3):
            box(collection,"Sideboard",(side*.645,1.133+i*.115,-.484),
                (.055,.106,1.844), "paint" if i!=1 else "oak", bevel=finish)
        box(collection,"Side top cap",(side*.650,1.438,-.485),
            (.088,.045,1.925), "ash", bevel=finish)
        for z in (-1.37,-.97,-.36,.37):
            box(collection,"Stake",(side*.677,1.206,z),(.063,.505,.072),"oak",bevel=finish)
            box(collection,"Stake socket",(side*.704,1.03,z),(.024,.19,.098),"iron",bevel=finish*.4)
            if high:
                for y in (1.003,1.081,1.386):
                    bolt(collection,"Coach bolt",(side*.704,y,z),(side*.723,y,z),.013,"iron",sides=8)
        for z in (.56,.775):
            base = 1.041
            top = 1.780+bench_lift if z<.70 else 1.497+bench_lift
            box(collection,"Bench upright",(side*.485,(base+top)/2,z),
                (.076,top-base,.074),"oak",bevel=finish)
            if high:
                bolt(collection,"Bench bolt",(side*.516,1.435+bench_lift,z),
                     (side*.536,1.435+bench_lift,z),.014)
        box(collection,"Bench side rail",(side*.485,1.39+bench_lift,.670),
            (.062,.10,.274),"oak",bevel=finish)
        box(collection,"Step bracket",(side*.685,.790,.966),(.11,.045,.325),"iron",bevel=finish*.4)
        box(collection,"Step",(side*.77,.799,.98),(.25,.047,.250),"ash",bevel=finish)
        # Continuous bent iron with both feet fixed to the finished planks.
        bend_rail(collection,"Bent iron bench handrail",[
            (side*.571,1.782,.576),(side*.594,1.868,.606),(side*.600,1.896,.637),
            (side*.600,1.896,.766),(side*.590,1.868,.784),(side*.571,1.782,.793)],.015,high)
        for z in (.576,.793):
            box(collection,"Handrail footplate",(side*.565,1.790,z),(.049,.012,.043),
                "iron",bevel=finish*.43)
            if high:
                for x in (.551,.582):
                    bolt(collection,"Handrail footplate peen",(side*x,1.795,z),(side*x,1.800,z),
                         .0048,"brass",sides=8)
        bolt(collection,"Rein keeper shank",(side*.594,1.904,.744),(side*.625,1.904,.744),.0095,
             "iron",sides=10 if high else 6)
        bolt(collection,"Rein keeper sleeve",(side*.604,1.904,.744),(side*.612,1.904,.744),.0100,
             "brass",sides=12 if high else 6)
        forged_eye(collection,"Rein keeper",(side*.612,1.878,.744),.012,.017,.027,
                   18 if high else 10,"brass",faces_front=True)
        if high:
            # Short chassis reinforcement and brackets sit over the underframe.
            beam(collection,"Bed strap",(side*.624,.823,-1.315),(side*.626,1.038,-1.278),
                 .039,.015,"iron",bevel=finish*.35)
    for z in (-1.32,-.77,.17,.77,1.14):
        box(collection,"Underbed bearer",(0,.864,z),(1.37,.123,.108),"oak",bevel=finish)
    for i in range(3):
        box(collection,"Tail board",(0,1.13+i*.11,-1.434),(1.31,.103,.061),
            "paint" if i != 1 else "oak",bevel=finish)
    box(collection,"Tailgate cap",(0,1.441,-1.435),(1.356,.052,.086),"ash",bevel=finish)
    for side in (-1,1):
        box(collection,"Tailgate hinge",(side*.456,1.06,-1.468),(.137,.152,.019),"iron",bevel=finish*.45)
        bolt(collection,"Tailgate hinge barrel",(side*.456-.09,.998,-1.494),
             (side*.456+.09,.998,-1.494),.023)
        box(collection,"Tailgate latch strap",(side*.524,1.356,-1.472),(.103,.05,.023),"iron",bevel=finish*.4)
    box(collection,"Rear bench plank",(0,1.510+bench_lift,.625),
        (1.185,.060,.134),"ash",bevel=finish)
    box(collection,"Rounded front bench plank",(0,1.510+bench_lift,.7585),
        (1.185,.060,.119),"ash",bevel=finish*1.3)
    box(collection,"Bench back",(0,1.674+bench_lift,.535),(1.14,.194,.056),"paint",bevel=finish)
    box(collection,"Bench top rail",(0,1.781+bench_lift,.535),(1.18,.042,.079),"ash",bevel=finish)
    for z in (1.14,1.25,1.36,1.47):
        box(collection,"Driver footboard",(0,.974,z),(1.19,.052,.105),"ash",bevel=finish)
    box(collection,"Headboard",(0,1.16,.451),(1.27,.265,.053),"oak",bevel=finish)
    for side in (-1,1):
        box(collection,"Rear spring stack",(side*.51,.692,-1.03),(.089,.088,.55),"iron",bevel=finish)
        for i in range(2):
            box(collection,"Rear leaf",(side*.51,.640+i*.021,-1.03),(.075,.015,.38+i*.088),"iron",bevel=finish*.4)
    bolt(collection,"Rear forged axle",(-.93,.60,-1.03),(.93,.60,-1.03),.054)


def make_front_truck(collection, high):
    root = "front_truck"
    bevel = .008 if high else 0
    box(collection,"Front axle beam",(0,.527,.97),(1.63,.139,.118),"oak",root,bevel)
    bolt(collection,"Front axle",(-.94,.52,.97),(.94,.52,.97),.039,"iron",root)
    bolt(collection,"Iron turntable",(0,.645,.97),(0,.721,.97),.27,"iron",root,28 if high else 12)
    box(collection,"Pivot plate",(0,.711,.97),(.63,.090,.520),"oak",root,bevel)
    box(collection,"Swingletree",(0,.790,1.52),(1.30,.071,.084),"ash",root,bevel)
    for side in (-1,1):
        bezier = [(side*.47,.626,1.01),(side*.53,.712,1.62),
                  (side*.55,.846,2.32),(side*.49,.929,3.04),(side*.46,.96,3.66)]
        ash_shaft(collection,bezier,root,high)
        beam(collection,"Shaft brace",(side*.24,.612,1.03),(side*.52,.724,1.66),
             .051,.060,"oak",root,bevel)
        end=Vector(bezier[-1])
        direction=(end-Vector(bezier[-2])).normalized()
        beam(collection,"Shaft tip shoe",end-.105*direction,end+.021*direction,
             .065,.066,"iron",root,bevel*.5)
        bolt(collection,"Trace pin",(side*.60,.831,1.52),(side*.60,.850,1.52),.014,"iron",root)
        forged_eye(collection,"Swingletree trace eye",(side*.60,.868,1.52),.020,.017,.029,
                   18 if high else 10,"iron",root,faces_front=True)


def make_harness(collection,high):
    # The original fitted centerlines and all load paths stay fixed.
    strap_steps=3 if high else 1
    stitched_band(collection,"Padded breastcollar",[
        (-.281,1.258,.31),(-.288,1.237,.455),(-.285,1.190,.590),(-.258,1.150,.707),
        (-.182,1.120,.772),(-.083,1.111,.798),(0,1.108,.804),
        (.083,1.111,.798),(.182,1.120,.772),(.258,1.150,.707),(.285,1.190,.590),
        (.288,1.237,.455),(.281,1.258,.31)],.108,.027,(0,1,0),-1,high)
    stitched_band(collection,"Surcingle",[
        (0,.845,.066),(-.119,.879,.066),(-.205,.947,.066),(-.270,1.037,.066),
        (-.295,1.151,.066),(-.294,1.228,.066),(-.275,1.296,.066),(-.223,1.378,.066),
        (-.126,1.461,.066),(0,1.499,.066),(.126,1.461,.066),(.223,1.378,.066),
        (.275,1.296,.066),(.294,1.228,.066),(.295,1.151,.066),(.270,1.037,.066),
        (.205,.947,.066),(.119,.879,.066),(0,.845,.066)],.098,.020,(0,0,1),1,high)
    strap(collection,"Wither bridge",[(-.066,1.541,.200),(0,1.543,.198),(.066,1.541,.200)],
          .035,"tack_body",.014,width_axis=(0,0,1))
    strap(collection,"Surcingle-to-wither tab",[(0,1.500,.067),(0,1.515,.122),
          (0,1.537,.177),(0,1.543,.204)],.045,"tack_body",.014)
    bolt(collection,"Wither bridge peened stud",(0,1.541,.199),(0,1.550,.199),.008,"tack_brass")
    for side in (-1,1):
        strap(collection,"Neck carrier",[(side*.061,1.541,.200),(side*.133,1.518,.346),
             (side*.187,1.455,.458),(side*.237,1.398,.533),(side*.285,1.314,.552),
             (side*.279,1.244,.524)],.049,thickness=.016,steps=strap_steps)
        strap(collection,"Shaft tug billet",[(side*.284,1.266,.052),(side*.319,1.199,.250),
             (side*.392,1.103,.470),(side*.444,1.008,.603)],.046,thickness=.018,steps=strap_steps)
        strap(collection,"Shaft tug loop",[(side*.444,1.008,.603),(side*.493,.992,.610),
             (side*.478,.920,.610),(side*.435,.918,.610),(side*.417,.977,.610),
             (side*.444,1.010,.600)],.051,thickness=.019,width_axis=(0,0,1),steps=strap_steps)
        strap(collection,"Breastcollar ring tab",[(side*.281,1.253,.352),(side*.301,1.239,.386),
              (side*.323,1.204,.421),(side*.309,1.187,.419)],.048,"tack_liner",.020,
              width_axis=(0,0,1))
        bolt(collection,"Breastcollar peened stud",(side*.289,1.239,.385),(side*.326,1.239,.385),.011,"tack_brass")
        forged_eye(collection,"Forged trace eye",(side*.308,1.210,.398),.019,.024,.042,24 if high else 8,"tack_steel")
        forged_eye(collection,"Tug keeper",(side*.468,1.045,.573),.014,.025,.037,20 if high else 8,"tack_brass")
        bolt(collection,"Terret mounting foot",(side*.15,1.444,.067),(side*.15,1.463,.067),.023,"tack_steel",sides=16)
        bolt(collection,"Terret mount",(side*.15,1.457,.067),(side*.15,1.482,.067),.014,"tack_brass",sides=16)
        forged_eye(collection,"Rein terret",(side*.15,1.496,.067),.015,.024,.037,24 if high else 8,
                   "tack_brass",faces_front=True)
        if high:
            for z in (.041,.093):
                bolt(collection,"Terret mounting rivet",(side*.15,1.441,z),(side*.15,1.459,z),.0045,"tack_brass",sides=8)
        make_harness_buckle(collection,side,high)


def make_harness_buckle(collection,side,high):
    x, y, z = side*.309, 1.165, .066
    for rim in (-1,1):
        box(collection,"Surcingle buckle upright",(x,y,z+rim*.049),(.018,.108,.014),"tack_steel",bevel=.003)
        box(collection,"Surcingle buckle crossbar",(x,y+rim*.049,z),(.019,.015,.110),"tack_steel",bevel=.003)
    bolt(collection,"Buckle tongue keeper bar",(x,y+.040,z-.043),(x,y+.040,z+.043),.0075,"tack_brass",sides=12)
    beam(collection,"Buckle tongue",(x,y+.042,z),(x+side*.007,y-.037,z),.010,.005,"tack_steel",bevel=.0017)
    strap(collection,"Folded belt tail",[(side*.298,1.122,z),(side*.293,1.092,z),
          (side*.286,1.056,z),(side*.277,1.037,z)],.051,"tack_liner",.015,width_axis=(0,0,1),steps=3 if high else 1)
    if high:
        for bx,by in ((.314,1.131),(.309,1.108),(.310,1.088)):
            bolt(collection,"Punched adjustment mark",(side*(bx-.006),by,z),(side*bx,by,z),.0033,"tack_edge",sides=9)


def make_wagon_lines(rein,trace):
    path=[(0,0,0),(0,0,1)]
    strap(rein,"Flat oiled leather rein",path,.022,"tack_rein",.006,width_axis=(0,1,0))
    strap(trace,"Rolled trace backing",path,.032,"tack_edge",.008,width_axis=(0,1,0))
    strap(trace,"Grained left trace face",[(-.003,0,0),(-.003,0,1)],.027,"tack_trace",.005,width_axis=(0,1,0))
    strap(trace,"Grained right trace face",[(.003,0,0),(.003,0,1)],.027,"tack_trace",.005,width_axis=(0,1,0))


def repair_normals(obj):
    import bmesh
    work=bmesh.new()
    work.from_mesh(obj.data)
    bmesh.ops.recalc_face_normals(work, faces=list(work.faces))
    work.to_mesh(obj.data)
    work.free()


def export_collection(collection):
    result=[]
    graph=bpy.context.evaluated_depsgraph_get()
    for obj in collection.objects:
        repair_normals(obj)
        visual=obj.evaluated_get(graph)
        data=visual.to_mesh()
        points=[dayz_point(visual.matrix_world@v.co) for v in data.vertices]
        local=[dayz_point(v.co) for v in data.vertices]
        faces=[]
        normal_faces=[]
        use_normals=obj.get("native_smooth_normals",False)
        normal_transform=visual.matrix_world.to_3x3().inverted().transposed() if use_normals else None
        for poly in data.polygons:
            loops=list(reversed(poly.loop_indices))
            primitive_loops=[loops] if len(loops)<=4 else [[loops[0],loops[i],loops[i+1]] for i in range(1,len(loops)-1)]
            for corners in primitive_loops:
                faces.append([data.loops[index].vertex_index for index in corners])
                if use_normals:
                    normals=[(normal_transform@data.corner_normals[index].vector).normalized() for index in corners]
                    normal_faces.append([dayz_point(-normal) for normal in normals])
        info=dict(points=points,local=local,faces=faces,finish=obj["finish"],
                  selection=obj["selection"],wood_axis=obj.get("wood_axis",2),
                  wheel_center=list(obj["wheel_center"]) if "wheel_center" in obj else None)
        if use_normals:
            info["corner_normals"]=normal_faces
        if "ribbon_u" in obj:
            info["ribbon_uv"]=list(zip(obj["ribbon_u"],obj["ribbon_v"]))
        result.append(info)
        visual.to_mesh_clear()
    return result


def collection(name):
    group=bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(group)
    return group


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for name, color in MATERIALS.items():
        mat=bpy.data.materials.new(name)
        mat.diffuse_color=color
        mat.use_nodes=True
        bsdf=mat.node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Base Color"].default_value=color
        metal=name in ("iron","brass","tack_steel","tack_brass")
        bsdf.inputs["Roughness"].default_value=.58 if metal else .82
        bsdf.inputs["Metallic"].default_value=.63 if metal else 0
    groups={name:collection(name) for name in ("Wagon","Wagon Low","Harness","Harness Low","Line","Trace")}
    for name,high in (("Wagon",True),("Wagon Low",False)):
        group=groups[name]
        make_chassis(group,high)
        make_front_truck(group,high)
        for key,x,z,radius in (("wheel_fl",-.93,.97,.52),("wheel_fr",.93,.97,.52),
                               ("wheel_rl",-.93,-1.03,.60),("wheel_rr",.93,-1.03,.60)):
            make_wheel(group,key,(x,radius,z),radius,high)
    make_harness(groups["Harness"],True)
    make_harness(groups["Harness Low"],False)
    make_wagon_lines(groups["Line"],groups["Trace"])
    bpy.context.view_layer.update()
    mesh_data={name:export_collection(group) for name,group in groups.items()}
    (ART/"wagon_meshes.json").write_text(json.dumps(mesh_data,separators=(",",":")))
    for name in ("Wagon Low","Harness","Harness Low","Line","Trace"):
        groups[name].hide_render=True
        groups[name].hide_viewport=True
    bpy.context.scene.tool_settings.use_transform_data_origin=False
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ART/"Western wagon.blend"))


if __name__ == "__main__":
    main()
