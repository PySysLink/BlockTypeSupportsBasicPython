"""Blocks used by python_block_test.cpp."""
import sys

import helper  # next to this file


def version(sample_time, current_time, is_minor_step):
    return "%d.%d" % sys.version_info[:2]


def c_extensions(sample_time, current_time, is_minor_step):
    import _json
    import math
    return math.sqrt(16.0) if _json else 0.0


def environment(sample_time, current_time, is_minor_step):
    import environment_marker
    import from_pth_file
    outside = any("site-packages" in p and not p.startswith(sys.prefix) for p in sys.path)
    return environment_marker.VALUE + from_pth_file.VALUE, sys.prefix, outside


def scalars(sample_time, current_time, is_minor_step, i, d, b, c, s):
    assert [type(x) for x in (i, d, b, c, s)] == [int, float, bool, complex, str]
    return i, d, b, c, s


def identity(sample_time, current_time, is_minor_step, *inputs):
    return inputs


def call_arguments(sample_time, current_time, is_minor_step):
    return repr((sample_time, current_time, is_minor_step))


def list_output(sample_time, current_time, is_minor_step):
    return [1, 2.5]


def no_outputs(sample_time, current_time, is_minor_step, u):
    pass


def prints(sample_time, current_time, is_minor_step):
    print("text printed by the block")


def use_helper(sample_time, current_time, is_minor_step):
    return helper.NAME


class Counter:
    def __init__(self, parameters):
        self.parameters = parameters
        self.total = 0

    def compute_outputs(self, sample_time, current_time, is_minor_step):
        self.total += self.parameters["step"]
        return self.total


class Parameters:
    def __init__(self, parameters):
        self.text = repr(parameters)

    def compute_outputs(self, sample_time, current_time, is_minor_step):
        return self.text


class NoCompute:
    def __init__(self, parameters):
        pass


class FailingInit:
    def __init__(self, parameters):
        parameters["missing"]


NOT_CALLABLE = 5


def raises(sample_time, current_time, is_minor_step):
    raise ValueError("block failure")


def exits(sample_time, current_time, is_minor_step):
    sys.exit(3)


def returns(value):
    return lambda sample_time, current_time, is_minor_step: value


returns_none = returns(None)
returns_float = returns(1.5)
returns_text = returns("1")
returns_huge = returns(2**40)
returns_three = returns((1, 2, 3))
