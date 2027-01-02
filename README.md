# BlockTypeSupportsBasicPython

Plugin of the engine of PySysLink that executes blocks written in Python. It works with any installed version from 3.11 on, that is chosen when the simulation starts.

It is part of [PySysLink](https://github.com/PySysLink), an open source framework for the simulation of dynamic systems, and it is installed with [PySysLinkBaseBundle](https://github.com/PySysLink/PySysLinkBaseBundle). To use it, see the [installation](https://pysyslink.readthedocs.io/en/latest/installation.html) and the page of the [Python blocks](https://pysyslink.readthedocs.io/en/latest/blocks/python_plugin/PythonBlockEmbedded.html).

This page is for the developers of this repository.

## How it works

- `libBlockTypeSupportsBasicPythonSupport` is the plugin that the simulator loads. It does
  not depend on Python. When the first Python block is created, it loads the `libpython`
  of the selected version and then the core library.
- `libPySysLinkPythonCore` calls the interpreter. It is compiled against the
  [stable ABI](https://docs.python.org/3/c-api/stable.html) of Python 3.11
  (`Py_LIMITED_API`), so the same binary works with later versions. It is not linked to
  `libpython`: its symbols come from the library that the plugin loaded. A DLL needs all its symbols, so in
  Windows it is linked to `python3.dll`, that every version has.

In Windows, the installed versions are searched in the registry, where the installer of python.org writes them, and in the `PATH`.

`toolkit_python_plugin` has the high level blocks, `PythonBlockEmbedded` and `PythonFileBlock`.
The low level block is `BasicPython`. Its properties are the same as theirs, with `PythonFilePath`
instead of the code, and `Parameters` as a JSON string.

All the Python blocks of a simulation share one interpreter. If a block selects another version than the one of the simulation options, or than the one that is already loaded, it is an error.

## Building and testing

Building needs the headers of one Python version, 3.11 or newer. In Windows, it has to be the one of python.org, and not the one of MSYS2.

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

## License

[GNU General Public License, version 3](LICENSE), with the [PySysLink Plugin Exception](PLUGIN_EXCEPTION.md): the plugins that
add blocks to PySysLink can have any license, also a proprietary one.
