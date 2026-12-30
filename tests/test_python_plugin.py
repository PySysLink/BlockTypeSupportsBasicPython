"""Tests of the toolkit plugin."""

import json
import os
import subprocess
from pathlib import Path

import pytest
import yaml

from pysyslink_toolkit.HighLevelBlock import HighLevelBlock
from pysyslink_toolkit.block_libraries.ParseBlockLibraries import (
    load_block_library_plugins_from_paths,
)

PLUGIN_DIRECTORY = Path(__file__).resolve().parents[1] / "toolkit_python_plugin"
VERSIONS = ["default", "3.11", "3.12", "3.13", "3.14"]


@pytest.fixture(scope="module")
def plugin():
    return next(
        plugin
        for plugin in load_block_library_plugins_from_paths([str(PLUGIN_DIRECTORY)])
        if type(plugin).__name__ == "PythonPlugin"
        and Path(plugin.block_library_plugin_config.yaml_filename).parent == PLUGIN_DIRECTORY
    )


@pytest.fixture
def pslk_path(tmp_path):
    path = tmp_path / "system.pslk"
    path.touch()
    return path


def create_block(plugin, pslk_path, block_type, model_parameters=None, **values):
    """Create a block as the toolkit does, from the defaults in the YAML."""
    config = plugin.get_block_type_config("python_plugin", block_type)
    properties = {
        name: {"type": value.type, "value": values.pop(name, value.defaultValue)}
        for name, value in config.configurationValues.items()
    }
    assert not values, "unknown properties"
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
    render = plugin.get_block_render_information(block, str(pslk_path))
    block.input_ports, block.output_ports = render.input_ports, render.output_ports
    block.input_port_types, block.output_port_types = render.input_port_types, render.output_port_types
    return block


def compile_block(plugin, pslk_path, block_type, model_parameters=None, **values):
    block = create_block(plugin, pslk_path, block_type, model_parameters, **values)
    structure = plugin.compile_block(block, str(pslk_path))
    assert len(structure.blocks) == 1
    return structure, structure.blocks[0].to_dict()


def test_ports_have_a_number_if_there_are_several(plugin, pslk_path):
    for types, labels in ((["double"], [""]), (["double", "int"], ["1", "2"]), ([], [])):
        block = create_block(plugin, pslk_path, "PythonBlockEmbedded", InputPortTypes=types, OutputPortTypes=types)
        render = plugin.get_block_render_information(block, str(pslk_path))
        assert render.input_port_labels == render.output_port_labels == labels


def test_embedded_block_is_written_to_a_file(plugin, pslk_path):
    code = "# ñ\ndef f(sample_time, current_time, is_minor_step, a, b):\n    return a\n"
    structure, block = compile_block(
        plugin, pslk_path, "PythonBlockEmbedded",
        Code=code,
        EntryPoint="f",
        InputPortTypes=["int", "matrix<double>"],
        OutputPortTypes=["int"],
        SampleTime=0.25,
        PythonVersion="3.12",
    )
    path = Path(block.pop("PythonFilePath[string]"))
    assert path.is_relative_to(pslk_path.parent / "build" / "python")
    assert path.read_text(encoding="utf-8") == code
    assert block == {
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
    }
    assert structure.port_map == {
        ("input", 0): ("block-id", 0),
        ("input", 1): ("block-id", 1),
        ("output", 0): ("block-id", 0),
    }


def test_file_block_resolves_paths_from_the_pslk(plugin, pslk_path):
    (pslk_path.parent / "blocks").mkdir()
    script = pslk_path.parent / "blocks" / "block.py"
    script.touch()
    (pslk_path.parent / "venv").mkdir()
    for path in ("blocks/block.py", str(script)):
        _, block = compile_block(plugin, pslk_path, "PythonFileBlock", FilePath=path, PythonEnvironment="venv")
        assert block["PythonFilePath[string]"] == str(script)
        assert block["PythonEnvironment[string]"] == str(pslk_path.parent / "venv")
    assert not (pslk_path.parent / "build").exists()


def test_parameters_can_use_model_parameters(plugin, pslk_path):
    import numpy

    _, block = compile_block(
        plugin, pslk_path, "PythonBlockEmbedded",
        {"K": 2.5, "M": numpy.array([[1, 2], [3, 4]]), "n": numpy.int64(3)},
        Parameters='{"gain": K, "matrix": M, "n": n, "z": 1+2j, "none": None}',
    )
    assert json.loads(block["Parameters[string]"]) == {
        "gain": 2.5,
        "matrix": [[1, 2], [3, 4]],
        "n": 3,
        "z": {"__complex__": [1.0, 2.0]},
        "none": None,
    }


@pytest.mark.parametrize("block_type, values, message", [
    ("PythonBlockEmbedded", {"Code": " "}, "non-empty Code"),
    ("PythonBlockEmbedded", {"EntryPoint": "a b"}, "EntryPoint"),
    ("PythonBlockEmbedded", {"Parameters": "[1]"}, "must be a dictionary"),
    ("PythonBlockEmbedded", {"Parameters": "{1: 2}"}, "keys must be strings"),
    ("PythonBlockEmbedded", {"Parameters": "{'a': {1}}"}, "type set"),
    ("PythonBlockEmbedded", {"PythonVersion": "3"}, "PythonVersion"),
    ("PythonBlockEmbedded", {"PythonEnvironment": "no"}, "PythonEnvironment not found"),
    ("PythonFileBlock", {}, "requires FilePath"),
    ("PythonFileBlock", {"FilePath": "no.py"}, "Python file not found"),
])
def test_invalid_properties(plugin, pslk_path, block_type, values, message):
    with pytest.raises((ValueError, FileNotFoundError), match=message):
        compile_block(plugin, pslk_path, block_type, **values)


@pytest.mark.parametrize("block_type", ["PythonBlockEmbedded", "PythonFileBlock"])
def test_property_options_reach_the_editor(plugin, block_type):
    values = plugin.get_block_type_config("python_plugin", block_type).configurationValues
    assert values["PythonVersion"].metadata["options"] == VERSIONS
    for name in ("InputPortTypes", "OutputPortTypes"):
        assert len(values[name].metadata["options"]) == 9


@pytest.mark.skipif("PYTHON_TESTS" not in os.environ, reason="needs the built plugin, run it with CTest")
@pytest.mark.parametrize("block_type", ["PythonBlockEmbedded", "PythonFileBlock"])
def test_generated_model_is_accepted_by_the_plugin(plugin, pslk_path, block_type):
    code = (
        "class Block:\n"
        "    def __init__(self, parameters):\n"
        "        self.gain = parameters['gain']\n"
        "    def compute_outputs(self, sample_time, current_time, is_minor_step, u):\n"
        "        return self.gain * u\n"
    )
    (pslk_path.parent / "block.py").write_text(code)
    source = {"Code": code} if block_type == "PythonBlockEmbedded" else {"FilePath": "block.py"}
    _, block = compile_block(
        plugin, pslk_path, block_type, {"K": 2}, EntryPoint="Block", Parameters='{"gain": K}', **source
    )
    model_path = pslk_path.parent / "model.yaml"
    model_path.write_text(yaml.dump({"Blocks": [block], "Links": []}, sort_keys=False))
    result = subprocess.run(
        [
            os.environ["PYTHON_TESTS"], "--gtest_filter=Python.Model",
            os.environ["PYTHON_PLUGIN_DIR"], "-", "-", str(model_path),
        ],
        capture_output=True, text=True,
    )
    assert result.returncode == 0, result.stdout + result.stderr
    assert "[  PASSED  ] 1 test" in result.stdout
