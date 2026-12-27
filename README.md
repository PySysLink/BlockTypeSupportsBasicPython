# BlockTypeSupportsBasicPython

Block type support for blocks written in Python. It works with any installed Python
from 3.11 on, chosen when the simulation starts.

## High-level blocks

| Block | Source of the code |
|---|---|
| `PythonBlockEmbedded` | `Code`, written in the block itself |
| `PythonFileBlock` | `FilePath`, a `.py` file (absolute or relative to the `.pslk` file) |

Both have these properties:

| Property | Meaning |
|---|---|
| `EntryPoint` | Name of the function or class to run |
| `InputPortTypes`, `OutputPortTypes` | Type of each port. They also set the number of ports |
| `SampleTime` | Discrete sample time, or `-1` to inherit it (continuous or discrete) |
| `Parameters` | Dictionary given to the class. Can use model parameters: `{"gain": K}` |
| `PythonVersion` | `default` or a version such as `3.12` |
| `PythonEnvironment` | Optional virtual environment folder (absolute or relative to the `.pslk` file) |

The entry point can be a function:

```python
def compute_outputs(sample_time, current_time, is_minor_step, a, b):
    return a + b
```

or a class, for blocks with parameters or state:

```python
class Block:
    def __init__(self, parameters):
        self.gain = parameters["gain"]

    def compute_outputs(self, sample_time, current_time, is_minor_step, a, b):
        return self.gain * a, b
```

- `sample_time` is a `float`, or `None` in continuous time.
- There is one more argument for each input port.
- Return the value of a single output, or a tuple with one value for each output.
- Each block has its own copy of the module, so blocks do not share state.
- A file can import other modules from its folder.

### Zero crossings

In continuous time, the solver can step over the instant when a block changes its
behavior. Define `zero_crossings` to make it stop there. It returns a number, or several,
that change sign at those instants:

```python
def compute_outputs(sample_time, current_time, is_minor_step, u):
    return min(max(u, -1.0), 1.0)

def zero_crossings(sample_time, current_time, u):
    return u - 1.0, u + 1.0
```

- If the entry point is a class, `zero_crossings` is a method of the class. If it is a
  function, it is a function of the same file.
- The arguments are the ones of `compute_outputs`, without `is_minor_step`.
- It must always return the same number of values.
- The solver calls it many times while it looks for the instant, also with times that go
  back, so it must not change the state of the block.
- It is not used with a discrete sample time.

### Port types

| Port type | Python type |
|---|---|
| `int`, `double`, `bool`, `string` | `int`, `float`, `bool`, `str` |
| `complex_double` | `complex` |
| `matrix<int>`, `matrix<double>`, `matrix<bool>`, `matrix<complex_double>` | two-dimensional NumPy array |

NumPy is only needed for matrix ports. NumPy scalars are accepted as outputs too.
Outputs are not converted if information would be lost: returning `1.5` in an `int`
port is an error.

`Parameters` travels as JSON, so NumPy arrays arrive as nested lists.

## Selecting the Python version

All the Python blocks of a simulation share one interpreter, so they must use the same
version and environment. Select them in the blocks or, for the whole simulation, in the
simulation options:

```yaml
PluginConfiguration:
  BasicPythonSupport/pythonVersion[string]: "3.12"
  BasicPythonSupport/pythonEnvironment[string]: /path/to/venv
  BasicPythonSupport/pythonModulePaths[vector<string>]:
    - /path/added/to/sys.path
```

- A block that disagrees with the options, or with the version already loaded, is an error.
- If only an environment is selected, its version is used.
- If nothing is selected, the newest installed version is used.

A version is available if its shared library (`libpython3.X.so.1.0`) is installed. On
Debian and Ubuntu it is a separate package, `libpython3.X`. Versions that are not in the
list of the block can be selected in the simulation options. Free-threaded builds are not
supported.

## How it works

- `libBlockTypeSupportsBasicPythonSupport` is the plugin that the simulator loads. It does
  not depend on Python. When the first Python block is created, it loads the `libpython`
  of the selected version and then the core library.
- `libPySysLinkPythonCore` calls the interpreter. It is compiled against the
  [stable ABI](https://docs.python.org/3/c-api/stable.html) of Python 3.11
  (`Py_LIMITED_API`), so the same binary works with later versions. It is not linked to
  `libpython`: its symbols come from the library that the plugin loaded.

The low-level block is `BasicPython`. Its properties are the same, with `PythonFilePath`
instead of the code, and `Parameters` as a JSON string.

## Building and testing

Building needs the headers of one Python version, 3.11 or newer.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests run with every installed Python version. The matrix tests need NumPy, so they
only run with the environments given to CMake:

```bash
cmake -S . -B build "-DPYSYSLINK_TEST_NUMPY_ENVIRONMENTS=/path/venv3.11;/path/venv3.14"
```
