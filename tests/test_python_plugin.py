import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

import yaml

from pysyslink_toolkit.HighLevelBlock import HighLevelBlock
from pysyslink_toolkit.block_libraries.ParseBlockLibraries import (
    load_block_library_plugins_from_paths,
)

PLUGIN_DIRECTORY = Path(__file__).resolve().parents[1] / "toolkit_python_plugin"
VERSIONS = ["default", "3.11", "3.12", "3.13", "3.14"]


class PythonPluginTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.plugin = next(
            plugin
            for plugin in load_block_library_plugins_from_paths([str(PLUGIN_DIRECTORY)])
            if type(plugin).__name__ == "PythonPlugin"
            and Path(plugin.block_library_plugin_config.yaml_filename).parent
            == PLUGIN_DIRECTORY
        )

    def setUp(self):
        temporary_directory = tempfile.TemporaryDirectory()
        self.addCleanup(temporary_directory.cleanup)
        self.root = Path(temporary_directory.name).resolve()
        self.pslk_path = self.root / "system.pslk"
        self.pslk_path.touch()

    def _block(self, block_type, model_parameters=None, **values):
        """Create a block as the toolkit does, from the defaults in the YAML."""
        config = self.plugin.get_block_type_config("python_plugin", block_type)
        properties = {
            name: {"type": value.type, "value": values.pop(name, value.defaultValue)}
            for name, value in config.configurationValues.items()
        }
        self.assertFalse(values, "unknown properties")
        data = {
            "id": "block-id",
            "label": "my block",
            "inputPorts": 0,
            "inputPortTypes": [],
            "outputPorts": 0,
            "outputPortTypes": [],
            "blockLibrary": "python_plugin",
            "blockType": block_type,
            "properties": properties,
        }
        block = HighLevelBlock.from_dict(data, model_parameters or {})
        render = self.plugin.get_block_render_information(block, str(self.pslk_path))
        block.input_ports = render.input_ports
        block.input_port_types = render.input_port_types
        block.output_ports = render.output_ports
        block.output_port_types = render.output_port_types
        return block

    def _compile(self, block_type, model_parameters=None, **values):
        structure = self.plugin.compile_block(
            self._block(block_type, model_parameters, **values), str(self.pslk_path)
        )
        self.assertEqual(len(structure.blocks), 1)
        return structure, structure.blocks[0].to_dict()

    def test_embedded_block_is_written_to_a_file(self):
        code = "# ñ\ndef f(sample_time, current_time, is_minor_step, a, b):\n    return a\n"
        structure, block = self._compile(
            "PythonBlockEmbedded",
            Code=code,
            EntryPoint="f",
            InputPortTypes=["int", "matrix<double>"],
            OutputPortTypes=["int"],
            SampleTime=0.25,
            PythonVersion="3.12",
        )
        path = Path(block.pop("PythonFilePath[string]"))
        self.assertTrue(path.is_relative_to(self.root / "build" / "python"))
        self.assertEqual(path.read_text(encoding="utf-8"), code)
        self.assertEqual(
            block,
            {
                "Id[string]": "block-id",
                "Name[string]": "my block",
                "BlockType[string]": "BasicPython",
                "BlockClass[string]": "BasicBlocksPython/BasicPython",
                "InputPortNumber[int]": 2,
                "InputPortTypes[vector<string>]": [
                    "FullySupportedSignalValue.int",
                    "FullySupportedSignalValue.matrix<double>",
                ],
                "OutputPortNumber[int]": 1,
                "OutputPortTypes[vector<string>]": ["FullySupportedSignalValue.int"],
                "EntryPoint[string]": "f",
                "Parameters[string]": "{}",
                "PythonVersion[string]": "3.12",
                "PythonEnvironment[string]": "",
                "SampleTime[double]": 0.25,
            },
        )
        self.assertEqual(
            structure.port_map,
            {
                ("input", 0): ("block-id", 0),
                ("input", 1): ("block-id", 1),
                ("output", 0): ("block-id", 0),
            },
        )

    def test_file_block_resolves_paths_from_the_pslk(self):
        (self.root / "blocks").mkdir()
        script = self.root / "blocks" / "block.py"
        script.touch()
        (self.root / "venv").mkdir()
        for path in ("blocks/block.py", str(script)):
            _, block = self._compile(
                "PythonFileBlock", FilePath=path, PythonEnvironment="venv"
            )
            self.assertEqual(block["PythonFilePath[string]"], str(script))
            self.assertEqual(
                block["PythonEnvironment[string]"], str(self.root / "venv")
            )
        self.assertFalse((self.root / "build").exists())

    def test_parameters_can_use_model_parameters(self):
        import numpy

        _, block = self._compile(
            "PythonBlockEmbedded",
            {"K": 2.5, "M": numpy.array([[1, 2], [3, 4]]), "n": numpy.int64(3)},
            Parameters='{"gain": K, "matrix": M, "n": n, "z": 1+2j, "none": None}',
        )
        self.assertEqual(
            json.loads(block["Parameters[string]"]),
            {
                "gain": 2.5,
                "matrix": [[1, 2], [3, 4]],
                "n": 3,
                "z": {"__complex__": [1.0, 2.0]},
                "none": None,
            },
        )

    def test_invalid_properties(self):
        cases = [
            ("PythonBlockEmbedded", {"Code": " "}, "non-empty Code"),
            ("PythonBlockEmbedded", {"EntryPoint": "a b"}, "EntryPoint"),
            ("PythonBlockEmbedded", {"Parameters": "[1]"}, "must be a dictionary"),
            ("PythonBlockEmbedded", {"Parameters": "{1: 2}"}, "keys must be strings"),
            ("PythonBlockEmbedded", {"Parameters": "{'a': {1}}"}, "type set"),
            ("PythonBlockEmbedded", {"PythonVersion": "3"}, "PythonVersion"),
            ("PythonBlockEmbedded", {"PythonEnvironment": "no"}, "PythonEnvironment not found"),
            ("PythonFileBlock", {}, "requires FilePath"),
            ("PythonFileBlock", {"FilePath": "no.py"}, "Python file not found"),
        ]
        for block_type, values, message in cases:
            with self.subTest(values=values):
                with self.assertRaisesRegex((ValueError, FileNotFoundError), message):
                    self._compile(block_type, **values)

    def test_property_options_reach_the_editor(self):
        for block_type in ("PythonBlockEmbedded", "PythonFileBlock"):
            values = self.plugin.get_block_type_config(
                "python_plugin", block_type
            ).configurationValues
            self.assertEqual(values["PythonVersion"].metadata["options"], VERSIONS)
            for name in ("InputPortTypes", "OutputPortTypes"):
                self.assertEqual(len(values[name].metadata["options"]), 9)

    @unittest.skipUnless("PYTHON_BLOCK_TEST" in os.environ, "needs the built plugin")
    def test_generated_model_is_accepted_by_the_plugin(self):
        body = (
            "class Block:\n"
            "    def __init__(self, parameters):\n"
            "        self.gain = parameters['gain']\n"
            "    def compute_outputs(self, sample_time, current_time, is_minor_step, u):\n"
            "        return self.gain * u\n"
        )
        (self.root / "block.py").write_text(body)
        for block_type, source in (
            ("PythonBlockEmbedded", {"Code": body}),
            ("PythonFileBlock", {"FilePath": "block.py"}),
        ):
            with self.subTest(block_type=block_type):
                _, block = self._compile(
                    block_type, {"K": 2}, EntryPoint="Block", Parameters='{"gain": K}', **source
                )
                model = self.root / "model.yaml"
                model.write_text(yaml.dump({"Blocks": [block], "Links": []}, sort_keys=False))
                result = subprocess.run(
                    [
                        os.environ["PYTHON_BLOCK_TEST"],
                        "model",
                        os.environ["PYTHON_BLOCK_PLUGIN_DIR"],
                        "-",
                        "-",
                        str(model),
                    ],
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn("model computed", result.stdout)


if __name__ == "__main__":
    unittest.main(buffer=True)
