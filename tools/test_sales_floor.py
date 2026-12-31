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
