import json
from pathlib import Path
import unittest

from tools.compile_map import compile_map, compile_sales, MapError


class SalesFloor(unittest.TestCase):
    def setUp(self):
        self.rows = json.loads(Path("maps/doorway.json").read_text())["sales_floor"]

    def test_product_has_only_the_sales_floor(self):
        world = compile_map(Path("maps/doorway.json"))
        self.assertFalse({"partitions", "market", "street"} & world.keys())
        self.assertEqual(len(world["sales"]["boxes"]), len(self.rows))
        self.assertEqual(len(world["sales"]["cells"]), 125)

    def test_wall_pool(self):
        from tools.side_art import elevation, receding
        from tools.shop_walls import shop_columns
        ids, columns, bases, panels, ink = shop_columns([], {"sales": {}})
        self.assertFalse(ids or columns or bases)
        self.assertEqual(set(panels), {"sides"})
        for pair, name in zip(panels["sides"], ("neon", "stockwall"), strict=True):
            source = elevation(name)
            for i, winding in enumerate((source, source[::-1])):
                for mip, expected in enumerate((winding, receding(winding))):
                    for code, stripe in zip(pair[mip][i], expected, strict=True):
                        start = (code >> 4)*64
                        shift = 4 if code & 2 else 0
                        packed = ink[start:start + (64 << (code & 1))]
                        self.assertEqual(bytes((v >> shift) & 15 for v in packed), stripe)

    def test_shop_materials(self):
        from tools import shop_materials
        from PIL import Image
        levels = list(shop_materials.walls())
        self.assertEqual(len(levels),21*4)
        self.assertEqual(len(set(data for _,_,data in levels)),len(levels))
        for name,mip,data in levels:
            source=shop_materials.master(name)
            self.assertEqual(source.size,(128,128))
            width=128>>mip
            self.assertEqual(len(data),width*128)
            self.assertTrue(set(data)<={1,2,3,4,8,9,12,13})
            if mip==0:
                self.assertEqual(data,shop_materials.strips(source))
            if name.startswith('shelf'):
                for y in (56,74,92):
                    for x in range(2, width-2):
                        self.assertEqual(data[x*128+y:x*128+y+7], bytes([3]*4+[1]*3))
                for y in (56,74,92,110):
                    self.assertLessEqual(len(set(data[y::128])),4)
        self.assertEqual([a[0] for a in self.rows[:18]], [
            'green','tray','glass','stock','arrival','return','rear-west','rear-middle',
            'rear-east','shops','endcap','bay-west','bay-east','rear-pier','P08-west',
            'P08-east','P07-north','P07-south'])
        self.assertEqual([a[0] for a in self.rows[73:77]],
                         ['bay-south','bay-north','crt-south','crt-north'])

    def test_shop_finishes(self):
        from tools.shop_materials import catalog, fixtures
        from copy import deepcopy

        sales = compile_map(Path("maps/doorway.json"))["sales"]
        source = catalog()["shop_finishes"]
        lines = fixtures(sales, source)
        self.assertIn("constexpr uint8_t caseStyle[] = {2, 1, 2, 0, 1, 2, 3, 3, 1};", lines)
        self.assertIn("    {9, 1, 1, {shelf0, shelf2, shelf1}},", lines)
        self.assertIn("    {14, 1, 0, {plaster1}},", lines)
        self.assertIn("    {69, 0, 1, {shelf5, shutter1, shelf2, shelf4, shelf3, shutter0, shelf0, shelf1}},", lines)
        # Authored names resolve to the current sales order, independent of JSON order.
        sales["names"][1], sales["names"][3] = sales["names"][3], sales["names"][1]
        self.assertIn("constexpr uint8_t caseStyle[] = {2, 0, 2, 1, 1, 2, 3, 3, 1};",
                      fixtures(sales, source))
        for path, value, message in (
                (("cases", "green"), "shelf0", "case finish"),
                (("walls", "unknown"), {}, "each shop wall"),
                (("walls", "neon-south", "x0"), ["column0"], "wall faces"),
                (("walls", "shops", "x0"), ["shelf0"]*2, "needs 3"),
                (("walls", "bay-east", "z1"), ["shelf6"], "unknown material")):
            data = deepcopy(source)
            entry = data
            for key in path[:-1]:
                entry = entry[key]
            entry[path[-1]] = value
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, message):
                fixtures(sales, data)

    def test_grazing(self):
        from tools import shop_materials
        # A horizontal rail stays continuous. Alternating vertical
        # spines disappear even in the two edge columns.
        rail=bytes([1]*36+[4]*12+[2]*80)
        from PIL import Image
        def filter_row(data,factor=8):
            img=Image.frombytes('L',(128,128),data).transpose(Image.Transpose.TRANSPOSE)
            return shop_materials.strips(shop_materials.horizontal(img,factor))
        self.assertEqual(filter_row(rail*128),rail*16)
        for factor in (2,4,8):
            flat=filter_row((bytes([1])*128+bytes([4])*128)*64,factor)
            self.assertEqual(len(set(flat)),1)
            self.assertIn(flat[0],(2,3))
        for ink in (8,12):
            band=bytes([ink])*128*96+bytes([2])*128*32
            self.assertEqual(filter_row(band),bytes([ink])*1536+bytes([2])*512)
        levels={}
        def capture(name,kind,data):
            levels[name]=data
            return []
        shop_materials.elevations(capture)
        self.assertEqual(len(levels),4*len(shop_materials.MATERIALS))
        for name in shop_materials.MATERIALS:
            data=levels[name+'Level3']
            self.assertEqual(len(data),2048)
            self.assertEqual(data,filter_row(levels[name+'Level0']))
            self.assertTrue(set(data)<={1,2,3,4,8,9,12,13})

    def test_display_fittings(self):
        from tools import shop_materials
        from PIL import Image
        faces = shop_materials.cabinets(shop_materials.artwork())
        for i,name in enumerate(shop_materials.CASES):
            sheet = shop_materials.opaque('scenery/display-'+name+'.png',(96,32),15)
            full = sheet.resize((96,64),Image.Resampling.NEAREST).tobytes()
            for x in range(96):
                start = (96*i+x)*64
                self.assertEqual(faces[start:start+64],full[x::96])
        for name,data in shop_materials.objects():
            w,h = shop_materials.PROPS[name]
            self.assertEqual(len(data),w*h)
            self.assertTrue(1<=min(data)<=max(data)<=15)

    def test_insets(self):
        from tools import shop_materials
        data=shop_materials.window()
        self.assertEqual(len(data),128*64)
        self.assertTrue(1<=min(data)<=max(data)<=15)
        rear=shop_materials.opaque('scenery/display-dvd.png',(128,64),15)
        front=shop_materials.indexed('scenery/display-dvd-front.png')
        for x in range(128):
            for y in range(64):
                self.assertEqual(data[x*64+y],front.getpixel((x,y)) or rear.getpixel((x,y)))

    def test_routes(self):
        plan = compile_sales(self.rows,json.loads(Path("maps/doorway.json").read_text())["hall_stair"])
        self.assertEqual(plan["green"], 0)
        cells = plan["cells"]
        for start, row in enumerate(plan["hops"]):
            for goal in range(len(row)):
                i = start
                for _ in cells:
                    if i == goal:
                        break
                    j = plan["hops"][i][goal]
                    l,r,a,b = cells[i]
                    x,y,s,t = cells[j]
                    self.assertTrue((a == t or b == s) and max(l,x) < min(r,y))
                    i = j
                self.assertEqual(i,goal)

    def test_hall(self):
        flight = json.loads(Path("maps/doorway.json").read_text())["hall_stair"]
        self.assertEqual(compile_sales(self.rows,flight)["stair"], [12224,192,128])
        with self.assertRaisesRegex(MapError, "treads"):
            compile_sales(self.rows,dict(flight,steps=4))
        with self.assertRaisesRegex(MapError, "portal groups"):
            compile_sales(self.rows[::-1],flight)

    def test_rejections(self):
        with self.assertRaisesRegex(MapError, "overlap"):
            compile_sales(self.rows+[["duplicate", *self.rows[0][1:]]])
        with self.assertRaisesRegex(MapError, "disconnected"):
            compile_sales([self.rows[0], ["barrier", "wall", 32, 24, 33, 94.8]])
        with self.assertRaisesRegex(MapError, "five low hits"):
            compile_sales([["green" if i == 0 else str(i),"case",30+i,45,31+i,46] for i in range(6)])
