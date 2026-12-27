import hashlib
import json
import re
from pathlib import Path

import pysyslink_toolkit
from pysyslink_toolkit.HighLevelBlock import HighLevelBlock
from pysyslink_toolkit.LowLevelBlockStructure import LowLevelBlock, LowLevelBlockStructure
from pysyslink_toolkit.PortType import PortCategory


class PythonPlugin(pysyslink_toolkit.BlockLibraryPlugin):
    _DEFAULT_VERSION = "default"

    def _compile_block(
        self, high_level_block: HighLevelBlock, pslk_path: str
    ) -> LowLevelBlockStructure:
        self._validate_ports(high_level_block)
        entry_point = self._get_property_value(
            high_level_block, "EntryPoint", "compute_outputs"
        )
        if not isinstance(entry_point, str) or not entry_point.isidentifier():
            raise ValueError("EntryPoint must be the name of a function or class")
        parameters = self._encode_parameters(
            self._get_property_value(high_level_block, "Parameters", {})
        )
        version = self._get_version(high_level_block)
        environment = self._get_environment(high_level_block, pslk_path)

        if high_level_block.block_type == "PythonBlockEmbedded":
            file_path = self._write_embedded_code(high_level_block, pslk_path)
        elif high_level_block.block_type == "PythonFileBlock":
            file_path = self._get_file_path(high_level_block, pslk_path)
        else:
            raise ValueError(
                f"Unsupported Python high-level block type: "
                f"{high_level_block.block_type}"
            )

        block = LowLevelBlock(
            id=high_level_block.id,
            name=high_level_block.label,
            block_type="BasicPython",
            block_class="BasicBlocksPython/BasicPython",
            input_port_number=high_level_block.input_ports,
            input_port_types=[
                port_type.to_string()
                for port_type in high_level_block.input_port_types
            ],
            output_port_number=high_level_block.output_ports,
            output_port_types=[
                port_type.to_string()
                for port_type in high_level_block.output_port_types
            ],
            **{
                "PythonFilePath[string]": str(file_path),
                "EntryPoint[string]": entry_point,
                "Parameters[string]": parameters,
                "PythonVersion[string]": version,
                "PythonEnvironment[string]": environment,
                "SampleTime[double]": float(
                    self._get_property_value(high_level_block, "SampleTime", -1)
                ),
            },
        )

        port_map = {}
        for port_index in range(high_level_block.input_ports):
            port_map[("input", port_index)] = (block.id, port_index)
        for port_index in range(high_level_block.output_ports):
            port_map[("output", port_index)] = (block.id, port_index)

        return LowLevelBlockStructure([block], [], port_map)

    def _write_embedded_code(self, block, pslk_path):
        code = self._get_property_value(block, "Code", "")
        if not isinstance(code, str) or not code.strip():
            raise ValueError("PythonBlockEmbedded requires non-empty Code")
        # A real file, so that Python tracebacks can show the failing line.
        file_path = self._get_build_directory(block, pslk_path) / "embedded_block.py"
        file_path.parent.mkdir(parents=True, exist_ok=True)
        file_path.write_text(code, encoding="utf-8")
        return file_path

    def _get_file_path(self, block, pslk_path):
        configured_path = self._get_property_value(block, "FilePath", "")
        if not configured_path:
            raise ValueError("PythonFileBlock requires FilePath")
        file_path = self._resolve_path(configured_path, pslk_path)
        if not file_path.is_file():
            raise FileNotFoundError(f"Python file not found: {file_path}")
        return file_path

    def _get_version(self, block):
        version = self._get_property_value(block, "PythonVersion", self._DEFAULT_VERSION)
        version = str(version or self._DEFAULT_VERSION)
        if version != self._DEFAULT_VERSION and not re.fullmatch(r"3\.\d+", version):
            raise ValueError(
                f"PythonVersion must be 'default' or a version such as '3.12', "
                f"got '{version}'"
            )
        return version

    def _get_environment(self, block, pslk_path):
        configured_path = self._get_property_value(block, "PythonEnvironment", "")
        if not configured_path:
            return ""
        environment = self._resolve_path(configured_path, pslk_path)
        if not environment.is_dir():
            raise FileNotFoundError(f"PythonEnvironment not found: {environment}")
        return str(environment)

    @staticmethod
    def _encode_parameters(parameters):
        if not isinstance(parameters, dict):
            raise ValueError('Parameters must be a dictionary, for example {"gain": 2}')

        def check_keys(value):
            if isinstance(value, dict):
                for key, item in value.items():
                    # JSON would silently turn other keys into strings.
                    if not isinstance(key, str):
                        raise ValueError(f"Parameters keys must be strings, got {key!r}")
                    check_keys(item)
            elif isinstance(value, (list, tuple)):
                for item in value:
                    check_keys(item)

        def encode(value):
            if isinstance(value, complex):
                return {"__complex__": [value.real, value.imag]}
            if hasattr(value, "tolist"):  # NumPy arrays and scalars
                return value.tolist()
            raise ValueError(
                f"Parameters cannot contain values of type {type(value).__name__}"
            )

        check_keys(parameters)
        return json.dumps(parameters, default=encode)

    @staticmethod
    def _resolve_path(configured_path, pslk_path):
        path = Path(configured_path).expanduser()
        if not path.is_absolute():
            path = Path(pslk_path).resolve().parent / path
        return path.resolve()

    @staticmethod
    def _get_build_directory(block, pslk_path):
        system_path = Path(pslk_path).resolve()
        system_hash = hashlib.sha256(
            str(system_path).encode("utf-8")
        ).hexdigest()[:12]
        block_hash = hashlib.sha256(block.id.encode("utf-8")).hexdigest()[:12]
        return (
            system_path.parent
            / "build"
            / "python"
            / f"{system_path.stem}-{system_hash}"
            / block_hash
        )

    @staticmethod
    def _validate_ports(block):
        if len(block.input_port_types) != block.input_ports:
            raise ValueError("Input port count does not match InputPortTypes")
        if len(block.output_port_types) != block.output_ports:
            raise ValueError("Output port count does not match OutputPortTypes")

        for direction, port_types in (
            ("input", block.input_port_types),
            ("output", block.output_port_types),
        ):
            for index, port_type in enumerate(port_types):
                if (
                    port_type.port_category
                    != PortCategory.fully_supported_signal_value
                    or port_type.signal_value_type is None
                ):
                    raise ValueError(
                        f"Port {direction} {index} must use a fully supported "
                        "signal value type"
                    )

    @staticmethod
    def _get_property_value(block, property_name, default=None):
        property_value = block.properties.get(property_name)
        if property_value is None:
            return default
        return property_value.get("value", default)
