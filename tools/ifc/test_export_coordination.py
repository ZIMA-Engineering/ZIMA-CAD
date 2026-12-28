"""Verify the IFC4 handoff independently of any proprietary CAD fixtures."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import ifcopenshell as ifc
import ifcopenshell.geom
import ifcopenshell.util.element
import ifcopenshell.util.placement
import ifcopenshell.validate
import numpy as np

import export_coordination as exporter


class Coordination(unittest.TestCase):
    def setUp(self):
        self.job = json.loads(Path(__file__).with_name("example.json").read_text())
        for item in self.job["products"]:
            item.pop("representation")
        self.snapshot = patch.object(exporter, "snapshot", return_value=(
            "source-document", {"material": "S235JR", "private": "do not export"},
            ([(0., 0., 0.), (20., 0., 0.), (0., 20., 0.), (0., 0., 10.)],
             [[1, 3, 2], [1, 2, 4], [2, 3, 4], [3, 1, 4]])))
        self.read = self.snapshot.start()
        self.addCleanup(self.snapshot.stop)

    def convert(self):
        model = exporter.build(self.job, Path.cwd(), None, None)
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "technology.ifc"
            model.write(path)
            return ifc.open(path)

    def test_roundtrip(self):
        model = self.convert()
        self.assertEqual(self.read.call_count, 1)
        log = ifcopenshell.validate.json_logger()
        ifcopenshell.validate.validate(model, log)
        self.assertFalse(log.statements)
        segment, other = model.by_type("IfcPipeSegment")
        props = ifcopenshell.util.element.get_psets(segment)
        self.assertEqual(props["ZIMA_Parameters"]["material"], "S235JR")
        self.assertNotIn("private", props["ZIMA_Parameters"])
        self.assertEqual(props["Pset_ManufacturerTypeInformation"]["ArticleNumber"], "P-20-10")
        self.assertEqual(ifcopenshell.util.element.get_material(other).Name, "S235JR")
        self.assertEqual(len(model.by_type("IfcDistributionSystem")), 1)
        link, = model.by_type("IfcRelConnectsPorts")
        self.assertEqual(link.RelatingPort.Name, "A-out")
        self.assertEqual(link.RelatedPort.Name, "B-in")
        for port, sign in ((link.RelatingPort, 1), (link.RelatedPort, -1)):
            placement = ifcopenshell.util.placement.get_local_placement(port.ObjectPlacement)
            np.testing.assert_allclose(placement[:3, 3], [100, 200, 3010])
            np.testing.assert_allclose(placement[:3, 2], [0, 0, sign])
        settings = ifcopenshell.geom.settings()
        settings.set("use-world-coords", True)
        mesh = ifcopenshell.geom.create_shape(settings, other)
        xyz = np.asarray(mesh.geometry.verts).reshape((-1, 3))
        np.testing.assert_allclose(xyz.max(axis=0), [.120, .220, 3.020])
        self.job["products"].reverse()
        again = self.convert()
        def identities(f):
            return {x.Name: x.GlobalId for x in f.by_type("IfcProduct")}
        self.assertEqual(identities(model), identities(again))

    def test_swept_pipe(self):
        for item in self.job["products"]:
            item["representation"] = "straight_pipe"
        self.read.return_value = ("source-document", {"material": "S235JR"}, (5., 10., 10.))
        model = self.convert()
        self.assertEqual(len(model.by_type("IfcExtrudedAreaSolid")), 2)
        self.assertFalse(model.by_type("IfcTriangulatedFaceSet"))
        for solid in model.by_type("IfcExtrudedAreaSolid"):
            self.assertEqual(solid.SweptArea.Radius, 10.)
            self.assertEqual(solid.SweptArea.WallThickness, 5.)
            self.assertEqual(solid.Depth, 10.)
        self.job["connections"] = []
        self.job["products"][0]["ports"][0]["origin_mm"] = [0, 0, 9.9]
        with self.assertRaises(ValueError):
            self.convert()

    def test_reject(self):
        for key, value in (("id", "A"), ("origin_mm", [100, 200, 3011]),
                           ("system", "Other"), ("z", [1, 0, 0]), ("class", "IfcDoor")):
            with self.subTest(key=key):
                item = self.job["products"][1]
                old = item.get(key)
                item[key] = value
                with self.assertRaises(ValueError):
                    self.convert()
                if old is None:
                    del item[key]
                else:
                    item[key] = old


if __name__ == "__main__":
    unittest.main()
