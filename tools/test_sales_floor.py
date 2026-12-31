import json
from pathlib import Path
import unittest

from tools.compile_map import compile_sales, MapError


class SalesFloor(unittest.TestCase):
    def setUp(self):
        self.rows = json.loads(Path("maps/doorway.json").read_text())["sales_floor"]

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
