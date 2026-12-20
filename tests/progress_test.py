import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import progress as p


class ProgressTests(unittest.TestCase):
    def setUp(self):
        self.data = json.loads(p.DATA.read_text())

    def test_weights(self):
        for stage in self.data["milestones"]:
            stage["tasks"] = [{"name":"a","state":"pending"}]
        first = self.data["milestones"][0]
        first["tasks"].extend([{"name":"b","state":"done","evidence":"README.md"},
                               {"name":"c","state":"optional"}])
        self.assertEqual(float(p.report(self.data)["overall"]), first["weight"]/2)
        first["weight"] += 1
        with self.assertRaises(ValueError):
            p.report(self.data)

    def test_gates(self):
        task = {"name":"gate","state":"partial","check":"native","evidence":"README.md"}
        self.data["milestones"][0]["tasks"] = [task]
        def count():
            return p.report(self.data)["milestones"][0]["done"]
        self.data["tests"]["native"]["status"] = "pass"
        self.assertEqual(count(),0)
        task["state"] = "done"
        self.assertEqual(count(),1)
        for state in ("fail","untested"):
            self.data["tests"]["native"]["status"] = state
            self.assertEqual(count(),0)
        task["evidence"] = "missing-file"
        with self.assertRaises(ValueError):
            count()

    def test_idempotent(self):
        info = p.report(self.data)
        text = p.render(info, "before"+p.BEGIN+p.END+"after")
        self.assertTrue(text.startswith("before") and text.endswith("after"))
        self.assertEqual(text,p.render(info,text))


if __name__ == "__main__":
    unittest.main()
