"""Screen labels and projected guides. All picking and transforms use real Blender objects."""
from math import atan2, cos, degrees, radians, sin, tau

import blf
import bpy
import gpu
import numpy as np
from bpy_extras.view3d_utils import location_3d_to_region_2d
from gpu_extras.batch import batch_for_shader

from . import camera, stage

MINT = (0.15, 1, .78, 1)
AMBER = (1, .62, .16, 1)
WHITE = (.97, .98, 1, 1)
BLUE = (.45, .76, 1, 1)
DIM = (.49, .54, .63, .8)
DARK = (.025, .035, .055, .92)


def draw_pixels(rect, data):
    """The software sampler already returns display-ready sRGB bytes."""
    pixels = np.frombuffer(data, np.uint8).reshape(160,240,4)[::-1].astype(np.float32) / 255
    texture = gpu.types.GPUTexture((240,160), format='RGBA8',
                                  data=gpu.types.Buffer('FLOAT', [160,240,4], pixels))
    if callable(getattr(texture, "filter_mode", None)):
        texture.filter_mode(False)
    image = gpu.shader.from_builtin("IMAGE")
    batch = batch_for_shader(image, 'TRI_FAN', {
        "pos": rect, "texCoord": [(0,0),(1,0),(1,1),(0,1)]})
    image.bind()
    image.uniform_sampler("image",texture)
    batch.draw(image)


def draw_image(session):
    # Match Image Editor pan and zoom. Only draw over this session's engine
    # image, leaving art sheets and the native linear image buffer untouched.
    ctx = bpy.context
    if not session or not session.pixels or ctx.scene.name != session.name:
        return
    space = ctx.space_data
    if not space.image or space.image.name != session.image or space.mode != 'VIEW':
        return
    view = ctx.region.view2d
    rect = [view.view_to_region(x, y, clip=False) for x,y in ((0,0),(1,0),(1,1),(0,1))]
    draw_pixels(rect, session.review.game if session.ready and session.review else session.pixels)


def draw(session):
    ctx = bpy.context
    if not session or ctx.scene.name != session.name or not ctx.scene.stage_camera.active:
        return
    try:
        handles = stage.objects(ctx.scene)
        root = handles["turn","Camera"]
        index = root["index"]
        path = camera.export(handles)[index]
    except (KeyError, ValueError):
        return
    shader = gpu.shader.from_builtin('UNIFORM_COLOR')
    region, view = ctx.region, ctx.region_data
    unit = ctx.preferences.system.ui_scale

    def at(p):
        return location_3d_to_region_2d(region, view, (*p, 1), default=(-10000,-10000))

    def paint(kind, coords, color):
        batch = batch_for_shader(shader, kind, {"pos": coords})
        shader.bind()
        shader.uniform_float("color", color)
        batch.draw(shader)

    def line(points, color, width=2):
        gpu.state.line_width_set(width*unit)
        paint('LINE_STRIP', [at(p) for p in points], color)

    def dot(p, color, size=5):
        x,y = at(p)
        ring = [(x+size*unit*cos(tau*i/16), y+size*unit*sin(tau*i/16)) for i in range(17)]
        paint('TRI_FAN', [(x,y), *ring], color)

    def label(p, text, color=WHITE, dx=0, dy=0, size=12):
        x, y = at(p)
        blf.size(0, size*unit)
        w, h = blf.dimensions(0, text)
        blf.position(0, x+dx*unit-w/2, y+dy*unit-h/2, 0)
        blf.color(0, *color)
        blf.draw(0, text)

    def handle(ob, p, color):
        dot(p, WHITE if ob.select_get() else DARK, 8)
        dot(p, color, 5)

    def arrow(p, angle, length, color):
        def offset(origin, angle, d):
            return origin[0]+sin(radians(angle))*d, origin[1]+cos(radians(angle))*d
        end = offset(p,angle,length)
        line([p,end],color)
        line([offset(end,angle+150,.22),end,offset(end,angle-150,.22)],color)

    def frame(x, data, title, active):
        # Bypass display transforms for the indexed game palette. The two
        # images have identical motion, tick and lens requests.
        rect = [at(p) for p in [(x-9,27.6),(x+9,27.6),(x+9,39.6),(x-9,39.6)]]
        draw_pixels(rect, data)
        color = MINT if active else DIM
        line([(x-9,39.6),(x+9,39.6)],color,3)
        label((x,40.35), title, color, size=13)

    blend, width = gpu.state.blend_get(), gpu.state.line_width_get()
    gpu.state.blend_set('ALPHA')
    blf.enable(0,blf.SHADOW)
    blf.shadow(0, 3, 0, 0, 0, 1)
    blf.shadow_offset(0, 1, -1)
    try:
        # The gate remains in map space. The chart uses canonical right / forward
        # offsets, also for mirrored turns, so edits keep the same sign in JSON.
        review = session.review if session.ready else None
        if review:
            fault = next((i for i in session.good.issues if i[:2]==review[:2]), None)
            suffix = "    /    RED ERRORS" if review.samples or (fault and fault.flags & 1536) else ""
            frame(-1, review.game, f"GAME    /    TIC {review.tic}{suffix}", True)
            frame(18, review.reference, "EXPECTED SURFACES", False)
            def seek(tic):
                return -10+37*tic/max(1,session.good.routes[review.route].steps-1),27.2
            line([(-10,27.2),(27,27.2)],DIM)
            for i in session.good.issues:
                if i.route==review.route:
                    dot(seek(i.tic), (1,.1,.1,1), 4)
            dot(seek(review.tic),WHITE,6)
        elif session.comparison:
            active = session.display_handheld
            frames = (session.pixels, session.comparison)
            suffix = "" if session.showing else "  ·  STALE"
            frame(-1,frames[1-active],"HANDICAM"+suffix,active)
            frame(18,frames[active],"STEADY"+suffix,not active)
        paint('TRI_FAN', [at(p) for p in [(-12,7.3),(12,7.3),(12,26.9),(-12,26.9)]],DARK)
        label((0,26.1),f"TURN {index+1}    /    " + (path.get("gate") or path.get("room")).upper(), WHITE, size=13)
        for x in range(-10,11,2):
            line([(x,8),(x,25)],(.14,.17,.21,1),1)
        for y in range(8,26,2):
            line([(-10,y),(10,y)],(.14,.17,.21,1),1)
        label((-9,24.75), "ANCHORS", BLUE)
        timed = "duration" in path
        label((9,24.75), "TURN PAD" if timed else "TRAVEL", AMBER)
        if timed:
            lo, hi = (camera.chart_z(root,z) for z in path["travel"])
            line([(-8,lo),(8,lo),(8,hi),(-8,hi),(-8,lo)],AMBER)
            exposed = camera.chart_z(root,path["exposure"])
            line([(-7,exposed),(7,exposed)],MINT)
            label((0,exposed), "EXPOSURE", MINT, dy=11)
            # Show headings at each pivot and the first exposed positions.
            route = camera.export(handles)
            vertices = [v["x"]+o["x"] for o in stage.layer(session.doc,"sectors") for v in o["polygon"]]
            stops = [min(vertices), *(sum(p["travel"])/2 for p in route), max(vertices)]
            points = [(0,0)]
            heading = 0
            for j,(z,stop) in enumerate(zip(stops,stops[1:])):
                x,y = points[-1]
                points.append((x+sin(heading)*(stop-z),y+cos(heading)*(stop-z)))
                if j<len(route):
                    heading += radians(-90 if route[j]["direction"]=="left" else 90)
            paint('TRI_FAN', [at(p) for p in [(-12,-4),(12,-4),(12,7),(-12,7)]], DARK)
            planted = "side_opening" in route[0] and session.good
            bounds = []
            if planted:
                # Use the same physical XZ chart as the traversal worker.
                # The two charts overlap at each planted turn.
                gate, shutter = session.good.world["openings"]
                reach = 620/256
                center = route[0]["travel"][0]+reach
                wall = gate["z"]/256-route[0]["travel"][1]+reach
                turn = wall+route[1]["travel"][0]-gate["z"]/256+reach
                points = [(0,0),(0,center),(turn,center),(turn,center+reach+stops[-1]-route[1]["travel"][1])]
                north = center+reach+shutter["z"]/256-route[1]["travel"][1]
                display = route[1]["side_opening"]
                south = center-display["south_pocket"]
                south_wall = south-6
                aisle = center-session.good.world["render_plan"]["rooms"][1]["half"]/256
                east = turn+display["east_pocket"]
                bounds = [(-12,0),(turn+12,south_wall)]
            xs,ys = zip(*points,*bounds)
            scale = min(14/max(1,max(xs)-min(xs)),7/max(1,max(ys)-min(ys)))
            def point(p):
                return (scale*(p[0]-(min(xs)+max(xs))/2),2+scale*(p[1]-(min(ys)+max(ys))/2))
            for j,(a,b) in enumerate(zip(points,points[1:])):
                line([point(a),point(b)], MINT if j==index+1 else BLUE, 3)
                if planted and j:
                    if j==1:
                        dot(point((wall,center)),AMBER)
                    else:
                        dot(point((turn,north)),AMBER)
                elif j:
                    f = (route[j-1]["exposure"]-stops[j])/(stops[j+1]-stops[j])
                    dot(point((a[0]+(b[0]-a[0])*f,a[1]+(b[1]-a[1])*f)),AMBER)
            if planted:
                # Both walls have real gaps at the compiled portal widths.
                line([point((wall,north)),point((turn+shutter["left"]/256,north))],AMBER)
                line([point((turn+shutter["right"]/256,north)),point((turn+12,north)),
                      point((turn+12,south_wall))],AMBER)
                connector = route[0]["side_opening"]
                end = connector["end_wall"]
                cx, cz = connector["counter_x"], connector["counter_z"]
                line([point((-12,cz)),point((cx,cz)),point((cx,end))],DIM,3)
                line([point((wall,0)),point((wall,center-gate["right"]/256))],AMBER)
                line([point((wall,center-gate["left"]/256)),point((wall,end)),point((-12,end))],AMBER)
                world = session.good.world
                for edge in world["linedefs"]:
                    z = world["vertices"][edge["v0"]]["z"]/256
                    if edge["id"]=="Arcade-bed1":
                        line([point((-12,z)),point((wall,z))],DIM,3)
                    elif edge["id"]=="Gallery-bed1":
                        x = wall+z-gate["z"]/256
                        back = wall+world["vertices"][edge["v1"]]["z"]/256-gate["z"]/256
                        line([point((turn+12,south_wall)),point((back,south_wall)),
                              point((back,aisle)),point((wall,aisle))],AMBER)
                        line([point((x,aisle)),point((x,north))],DIM,3)
                        line([point((back,south)),point((east,south)),point((east,north))],DIM,3)
            label(point(points[0]),"START",BLUE,dx=-32)
            label(point(points[-1]),"END",MINT,dx=25)
            pivot = point(points[index+1])
            if review:
                eye = point((review.eye_x/256,review.eye_y/256))
                feet = point((review.x/256,review.y/256))
                arrow(eye,degrees(atan2(review.sine,review.cosine)),1.5,WHITE)
                dot(eye,WHITE,4)
                dot(feet,MINT,6)
            else:
                dot(pivot,WHITE,5)
            if not review and session.showing and session.stats.get("duration"):
                stats = session.stats
                angle = stats["heading"] + (-1 if stats["mirror"] else 1)*camera.yaw(stats)
                if planted:
                    reverse = ctx.scene.stage_camera.reverse
                    leg = index + (reverse != (stats["tic"] == stats["duration"]))
                    x,z = stats["runner_x"]/256,stats["runner_z"]/256
                    physical = [(x,z), (wall+z-gate["z"]/256,center-x),
                                (turn+x,north+z-shutter["z"]/256)]
                    pivot = point(physical[leg])
                    dot(pivot,MINT,6)
                arrow(pivot,angle,1.4,WHITE)
            legend = "MINT RUNNER    /    WHITE EYE" if review else "ROUTE    /    WHITE HEADING    /    GOLD EXPOSURE"
            label((0,-3),legend,WHITE)
        paint('TRI_FAN', [at(p) for p in [(12.7,7.3),(27.3,7.3),(27.3,26.9),(12.7,26.9)]], DARK)
        left = path["direction"]=="left"
        if timed and ctx.scene.stage_camera.reverse:
            left = not left
        label((20,26.1), "LOCAL SWING    /    " + ("LEFT" if left else "RIGHT") + " TURN", WHITE, size=13)
        for x in range(-2,4):
            line([camera.xy(x,-2.8), camera.xy(x,1.2)], DIM if x==0 else (.17,.2,.25,1),1)
        for y in range(-2,2):
            line([camera.xy(-2,y), camera.xy(3,y)], DIM if y==0 else (.17,.2,.25,1),1)
        stats = session.stats if not review and session.showing and session.pose and session.pose[0] else {}
        for side, color in zip(camera.SIDES, (MINT,AMBER)):
            points = path[side]
            line(camera.samples(points), color, 3)
            for i,(x,y,angle) in enumerate(points[1:-1],1):
                p = camera.xy(x,y)
                arrow(p,angle,.7,color)
                handle(handles["rail",f"{side}.{i}"],p,color)
        label((16.5,24.9), "LEFT RAIL", MINT)
        label((23.5,24.9), "RIGHT RAIL", AMBER)
        label(camera.xy(0,-2.421875), "IN", WHITE, dy=-12)
        label(camera.xy(2.421875,0), "OUT", WHITE, dx=20)
        if stats.get("turning") == index+1:
            p = camera.xy(stats["right"]/256,stats["forward"]/256)
            arrow(p,camera.yaw(stats),1.45,WHITE)
            dot(p,WHITE,5)

        for name in camera.RANGES:
            obs = [handles["range", f"{name}.{i}"] for i in range(2)]
            positions = [ob.location[:2] for ob in obs]
            tone = {"lane":MINT,"anchors":BLUE,"travel":AMBER}.get(name, BLUE)
            if name in camera.SCALES:
                y = positions[0][1]
                line([(14,y),(26,y)],DIM,1)
                label((20,y+.65),name.upper(),tone,size=11)
            line(positions,tone)
            for ob,p,value in zip(obs,positions,path[name]):
                handle(ob,p,tone)
                title = f"{value:.2f}".rstrip('0').rstrip('.')
                if name == "lane":
                    title = "Lane  " + title
                label(p,title,WHITE,dy=-16)
            if stats and name in camera.SCALES:
                value = stats[name]/256 if name == "height" else stats[name]*360/65536
                if name == "height" and not stats["turning"]:
                    value = stats["eye_y"]/256
                lo, hi = path[name]
                dot((camera.scale_x(root,name,min(hi,max(lo,value))),y),WHITE,4)
        if stats:
            def depth(key):
                return min(24.5,max(8,camera.chart_z(root,stats[key]/256)))
            eye = stats["eye_x"]/256, depth("eye_z")
            feet = stats["runner_x"]/256, depth("runner_z")
            line([eye,feet],WHITE,1)
            dot(eye,WHITE)
            dot(feet,AMBER)
            label(eye,"EYE",dx=22)
            label(feet,"RUNNER",dx=36)
            if stats["turning"] == index+1:
                dot((stats["lateral"]/256,handles["range","lane.0"].location.y),WHITE)
    finally:
        blf.disable(0,blf.SHADOW)
        gpu.state.line_width_set(width)
        gpu.state.blend_set(blend)
