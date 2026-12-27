import numpy as np


def double_layout(sample_time, current_time, is_minor_step, m):
    assert m.dtype == np.float64 and m.shape == (2, 3), (m.dtype, m.shape)
    assert m.tolist() == [[1, 2, 3], [4, 5, 6]], m
    m[0, 0] = 10  # inputs are writable copies
    return m.T


def all_types(sample_time, current_time, is_minor_step, i, d, b, c):
    assert [x.dtype.name for x in (i, d, b, c)] == ["int32", "float64", "bool", "complex128"]
    return i, d, b, c


def nested_list(sample_time, current_time, is_minor_step):
    return [[1, 2, 3], [4, 5, 6]]


def numpy_scalars(sample_time, current_time, is_minor_step):
    return np.int64(7), np.float32(1.5), np.bool_(True), np.complex64(1 + 2j), np.str_("text")


def one_dimension(sample_time, current_time, is_minor_step):
    return np.zeros(3)


def floats(sample_time, current_time, is_minor_step):
    return np.array([[1.5]])


def huge(sample_time, current_time, is_minor_step):
    return np.array([[2**40]])


class Crossings:
    def __init__(self, parameters):
        pass

    def compute_outputs(self, sample_time, current_time, is_minor_step, u):
        pass

    def zero_crossings(self, sample_time, current_time, u):
        return (u - 2.0).ravel()
