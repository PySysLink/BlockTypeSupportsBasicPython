#ifndef SRC_BASIC_PYTHON_CORE_PYTHON_SUPPORT_CODE_H
#define SRC_BASIC_PYTHON_CORE_PYTHON_SUPPORT_CODE_H

namespace BlockTypeSupports::BasicPythonSupport
{
    inline constexpr const char* PythonSupportFileName = "<pysyslink python support>";

    // Runs once in its own module when the interpreter starts.
    inline constexpr const char* PythonSupportCode = R"PYTHON(
import importlib.util
import inspect
import itertools
import json
import os
import sys
import traceback

_FILE_NAME = "<pysyslink python support>"
_module_ids = itertools.count(1)


class BlockError(Exception):
    """Error of the block configuration or outputs: reported without traceback."""


def configure_interpreter():
    # stdout is a pipe when the toolkit runs the simulator. Without this, text
    # printed by the blocks would stay in the buffer and be lost at exit.
    options = {"line_buffering": True}
    if os.name == "nt":
        # As the rest of the simulator, and not in the code page of the system.
        options["encoding"] = "utf-8"
        _use_windows_folders()
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(**options)


def _use_windows_folders():
    # What python.exe has because of its folder, and the simulator has not: the DLLs
    # that the extension modules need (NumPy uses vcruntime140_1.dll; conda has
    # its own folders), and a program that runs Python, for subprocess and multiprocessing.
    for folder in ("", r"Library\bin", r"Library\mingw-w64\bin", r"Library\usr\bin"):
        folder = os.path.join(sys.base_prefix, folder)
        if os.path.isdir(folder):
            os.add_dll_directory(folder)
    for prefix in (sys.base_prefix, sys.prefix):
        for name in ("python.exe", r"Scripts\python.exe"):
            program = os.path.join(prefix, name)
            if os.path.isfile(program):
                sys.executable = program


def use_environment(path, site_packages, include_system_packages):
    import site
    if not include_system_packages:
        sys.path[:] = [
            entry for entry in sys.path
            if os.path.basename(entry) not in ("site-packages", "dist-packages")
        ]
    site.addsitedir(site_packages)
    sys.prefix = sys.exec_prefix = path


def add_module_path(path):
    if path not in sys.path:
        sys.path.append(path)


def format_error(error_type, error, error_traceback):
    if isinstance(error, BlockError):
        return str(error)
    report = traceback.TracebackException(error_type, error, error_traceback)
    report.stack[:] = [frame for frame in report.stack if frame.filename != _FILE_NAME]
    return "".join(report.format()).rstrip()


def _decode_parameter(value):
    if set(value) == {"__complex__"}:
        return complex(*value["__complex__"])
    return value


def load_block(path, entry_point, parameters):
    """Return the callables that compute the outputs and the zero crossings (or None) of a block."""
    if not os.path.isfile(path):
        raise BlockError(f"Python file not found: {path}")
    try:
        parameters = json.loads(parameters, object_hook=_decode_parameter)
    except ValueError as error:
        raise BlockError(f"Parameters is not valid JSON: {error}") from None
    if not isinstance(parameters, dict):
        raise BlockError("Parameters must be a dictionary")

    # Each block gets its own module, so blocks do not share state and files with
    # the same name do not clash.
    name = f"_pysyslink_block_{next(_module_ids)}"
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None:
        raise BlockError(f"Not a Python source file (.py): {path}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    add_module_path(os.path.dirname(path))
    # Compiled here instead of by the import system, which could reuse an outdated
    # .pyc if the file was rewritten within the same second.
    with open(path, "rb") as file:
        exec(compile(file.read(), path, "exec"), module.__dict__)

    entry = getattr(module, entry_point, None)
    if entry is None:
        raise BlockError(f"'{entry_point}' is not defined in {path}")
    if inspect.isclass(entry):
        block = entry(parameters)
        compute = getattr(block, "compute_outputs", None)
        if not callable(compute):
            raise BlockError(f"Class '{entry_point}' in {path} has no compute_outputs method")
        return compute, _zero_crossings(block, f"class '{entry_point}'")
    if not callable(entry):
        raise BlockError(f"'{entry_point}' in {path} is neither a function nor a class")
    if parameters:
        raise BlockError(
            f"'{entry_point}' is a function, so it cannot receive Parameters. "
            "Use a class whose __init__ takes them"
        )
    return entry, _zero_crossings(module, path)


def _zero_crossings(owner, description):
    function = getattr(owner, "zero_crossings", None)
    if function is not None and not callable(function):
        raise BlockError(f"zero_crossings in {description} is not a function")
    return function


def zero_crossing_values(result):
    """Return the result of zero_crossings, a number or several, as a tuple."""
    try:
        values = iter(result)
    except TypeError:
        values = (result,)
    values = tuple(values)
    for value in values:
        # The solver looks for changes of sign, and a condition has none.
        if type(value).__name__ in ("bool", "bool_"):
            raise BlockError(
                "zero_crossings must return numbers that change sign at the event, got bool. "
                "For example, return u - 1 instead of u > 1"
            )
    return values


def require_numpy():
    try:
        import numpy  # noqa: F401
    except ModuleNotFoundError as error:
        if error.name != "numpy":
            raise
        version = ".".join(map(str, sys.version_info[:2]))
        raise BlockError(
            f"Matrix ports need NumPy, which is not installed for Python {version} "
            f"(prefix {sys.prefix})"
        ) from None


def make_matrix(data, dtype, rows, columns):
    import numpy
    if not data:
        return numpy.zeros((rows, columns), dtype)
    return numpy.frombuffer(data, dtype).reshape((rows, columns), order="F")


def read_matrix(value, dtype):
    """Return (column-major bytes, rows, columns)."""
    import numpy
    matrix = numpy.asarray(value)
    if matrix.ndim != 2:
        raise BlockError(f"expected a matrix with 2 dimensions, got {matrix.ndim}")
    if not numpy.can_cast(matrix.dtype, dtype, "same_kind"):
        raise BlockError(f"cannot convert a matrix of {matrix.dtype} to {numpy.dtype(dtype)}")
    converted = matrix.astype(dtype)
    if converted.dtype.kind == "i" and not numpy.array_equal(converted, matrix):
        raise BlockError(f"matrix values do not fit in {converted.dtype}")
    return converted.tobytes("F"), matrix.shape[0], matrix.shape[1]
)PYTHON";
}

#endif // SRC_BASIC_PYTHON_CORE_PYTHON_SUPPORT_CODE_H
