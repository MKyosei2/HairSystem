from pathlib import Path
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
USER_PROJECT = ROOT / "HairSystem.vcxproj.user"
MSBUILD_NS = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}


class F5LocalCaptureProjectContractTests(unittest.TestCase):
    def test_debug_and_release_x64_enable_local_capture(self) -> None:
        self.assertTrue(USER_PROJECT.is_file())
        root = ET.parse(USER_PROJECT).getroot()
        groups = root.findall("m:PropertyGroup", MSBUILD_NS)
        expected_arguments = [
            "--local-capture", "--local-capture-warmup", "10",
            "--local-capture-frames", "120", "--local-capture-method", "DEV",
        ]
        for configuration in ("Debug", "Release"):
            with self.subTest(configuration=configuration):
                condition = f"'$(Configuration)|$(Platform)'=='{configuration}|x64'"
                matches = [group for group in groups if group.get("Condition") == condition]
                self.assertEqual(len(matches), 1, "Exactly one debugger configuration is required")
                group = matches[0]
                for tag, expected in (
                    ("LocalDebuggerCommand", "$(TargetPath)"),
                    ("LocalDebuggerWorkingDirectory", "$(OutDir)"),
                    ("DebuggerFlavor", "WindowsLocalDebugger"),
                ):
                    values = group.findall("m:" + tag, MSBUILD_NS)
                    self.assertEqual(len(values), 1, tag)
                    self.assertEqual(values[0].text, expected, tag)
                arguments = group.findall("m:LocalDebuggerCommandArguments", MSBUILD_NS)
                self.assertEqual(len(arguments), 1)
                # Exact tokens reject wrong numeric values, duplicates, and auto-commit/push.
                self.assertEqual((arguments[0].text or "").split(), expected_arguments)


if __name__ == "__main__":
    unittest.main()
