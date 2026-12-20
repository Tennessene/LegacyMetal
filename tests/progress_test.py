import json
import sys
import unittest
from unittest.mock import patch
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

    def test_retest_counts(self):
        for stage in self.data["milestones"]:
            stage["tasks"] = [{"name":"open","state":"pending"}]
        tasks = self.data["milestones"][1]["tasks"]
        for check in ("native", "hosts"):
            tasks.append({"name":check,"state":"done","check":check,"evidence":"README.md"})
        self.data["tests"]["native"]["status"] = "fail"
        self.data["tests"]["hosts"]["status"] = "untested"
        info = p.report(self.data)
        self.assertEqual(info["withheld"], {"native":1,"hosts":1})
        self.assertEqual(info["done"], 0)
        self.assertTrue(info["milestones"][1]["tasks"][1]["needs_check"])
        self.assertEqual(tasks[1]["state"], "done")
        self.assertNotIn("needs_check", tasks[1])
        for check in ("native", "hosts"):
            self.data["tests"][check]["status"] = "pass"
        info = p.report(self.data)
        self.assertEqual(info["withheld"], {})
        self.assertEqual(info["done"], 2)

    def test_interrupted_suite(self):
        script = """import os
with open(os.environ['LM_RESULTS'], 'a') as stream:
    print('control fail', 'control pass', 'metal32 fail', sep=chr(10), file=stream)
"""
        with patch.object(p,"update") as save:
            self.assertNotEqual(p.record("crossover",[sys.executable,"-c",script]),0)
        tests = save.call_args.args[0]
        self.assertEqual(tests["control"]["status"],"pass")
        self.assertEqual(tests["metal32"]["status"],"fail")
        self.assertEqual(tests["metal64"]["status"],"untested")
        self.assertEqual(tests["crossover"]["status"],"fail")

    def test_idempotent(self):
        info = p.report(self.data)
        text = p.render(info, "before"+p.BEGIN+p.END+"after")
        self.assertTrue(text.startswith("before") and text.endswith("after"))
        self.assertEqual(text,p.render(info,text))


if __name__ == "__main__":
    unittest.main()
