#include "SignalConversions.h"

#include <cstring>
#include <limits>
#include <type_traits>

namespace BlockTypeSupports::BasicPythonSupport
{
    namespace
    {
        std::string TypeName(PyObject* object)
        {
            const auto name = CheckNew(PyType_GetName(Py_TYPE(object)));
            const char* text = PyUnicode_AsUTF8AndSize(name.Get(), nullptr);
            return text ? text : TakePythonError();
        }

        [[noreturn]] void ThrowUnexpectedType(const std::string& expected, PyObject* object)
        {
            throw std::runtime_error("expected " + expected + ", got " + TypeName(object));
        }

        template <typename Scalar>
        const char* NumpyTypeName()
        {
            if constexpr (std::is_same_v<Scalar, int>)
                return "int32";
            else if constexpr (std::is_same_v<Scalar, double>)
                return "float64";
            else if constexpr (std::is_same_v<Scalar, bool>)
                return "bool";
            else
                return "complex128";
        }

        PythonObject ScalarToPython(int value) { return CheckNew(PyLong_FromLong(value)); }
        PythonObject ScalarToPython(double value) { return CheckNew(PyFloat_FromDouble(value)); }
        PythonObject ScalarToPython(bool value) { return CheckNew(PyBool_FromLong(value)); }
        PythonObject ScalarToPython(const std::complex<double>& value)
        {
            return CheckNew(PyComplex_FromDoubles(value.real(), value.imag()));
        }
        PythonObject ScalarToPython(const std::string& value)
        {
            return CheckNew(PyUnicode_FromStringAndSize(value.data(), static_cast<Py_ssize_t>(value.size())));
        }

        void ReadScalar(PyObject* object, int& target)
        {
            // Accepts NumPy integers, but not floats.
            if (!PyIndex_Check(object))
            {
                ThrowUnexpectedType("int", object);
            }
            const auto integer = CheckNew(PyNumber_Index(object));
            int overflow = 0;
            const long long value = PyLong_AsLongLongAndOverflow(integer.Get(), &overflow);
            if (overflow != 0 || value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
            {
                throw std::runtime_error("integer does not fit in 32 bits");
            }
            target = static_cast<int>(value);
        }

        void ReadScalar(PyObject* object, double& target)
        {
            const double value = PyFloat_AsDouble(object);
            if (value == -1.0 && PyErr_Occurred())
            {
                PyErr_Clear();
                ThrowUnexpectedType("double", object);
            }
            target = value;
        }

        void ReadScalar(PyObject* object, bool& target)
        {
            if (!PyBool_Check(object))
            {
                const std::string name = TypeName(object);
                if (name != "bool" && name != "bool_") // numpy.bool, numpy.bool_
                {
                    ThrowUnexpectedType("bool", object);
                }
            }
            const int value = PyObject_IsTrue(object);
            CheckStatus(value);
            target = value != 0;
        }

        void ReadScalar(PyObject* object, std::complex<double>& target)
        {
            // complex() would also parse strings.
            auto number = PyUnicode_Check(object)
                ? PythonObject()
                : PythonObject::Steal(PyObject_CallFunctionObjArgs(
                    reinterpret_cast<PyObject*>(&PyComplex_Type), object, nullptr));
            if (!number)
            {
                PyErr_Clear();
                ThrowUnexpectedType("complex_double", object);
            }
            target = {PyComplex_RealAsDouble(number.Get()), PyComplex_ImagAsDouble(number.Get())};
        }

        void ReadScalar(PyObject* object, std::string& target)
        {
            if (!PyUnicode_Check(object))
            {
                ThrowUnexpectedType("string", object);
            }
            Py_ssize_t size = 0;
            const char* text = PyUnicode_AsUTF8AndSize(object, &size);
            if (!text)
            {
                throw std::runtime_error(TakePythonError());
            }
            target.assign(text, static_cast<std::size_t>(size));
        }

        // Eigen matrices and the NumPy arrays exchanged here are column-major.
        template <typename Scalar>
        using Matrix = Eigen::Matrix<Scalar, Eigen::Dynamic, Eigen::Dynamic>;

        template <typename Scalar>
        PythonObject MatrixToPython(const Matrix<Scalar>& matrix, const MatrixFunctions& functions)
        {
            const auto size = static_cast<Py_ssize_t>(matrix.size() * sizeof(Scalar));
            // A bytearray makes the resulting array writable.
            const auto data = CheckNew(PyByteArray_FromStringAndSize(
                reinterpret_cast<const char*>(matrix.data()), size));
            return CheckNew(PyObject_CallFunction(
                functions.make, "Osnn", data.Get(), NumpyTypeName<Scalar>(),
                static_cast<Py_ssize_t>(matrix.rows()), static_cast<Py_ssize_t>(matrix.cols())));
        }

        template <typename Scalar>
        void ReadMatrix(PyObject* object, const MatrixFunctions& functions, Matrix<Scalar>& target)
        {
            const auto result = CheckNew(PyObject_CallFunction(functions.read, "Os", object, NumpyTypeName<Scalar>()));
            PyObject* bytes = nullptr;
            Py_ssize_t rows = 0;
            Py_ssize_t columns = 0;
            if (!PyArg_ParseTuple(result.Get(), "Onn", &bytes, &rows, &columns))
            {
                throw std::runtime_error(TakePythonError());
            }
            char* data = nullptr;
            Py_ssize_t size = 0;
            CheckStatus(PyBytes_AsStringAndSize(bytes, &data, &size));
            if (size != rows * columns * static_cast<Py_ssize_t>(sizeof(Scalar)))
            {
                throw std::runtime_error("unexpected matrix size");
            }
            target.resize(rows, columns);
            if (size > 0)
            {
                std::memcpy(reinterpret_cast<char*>(target.data()), data, static_cast<std::size_t>(size));
            }
        }

        template <typename T>
        struct IsMatrix : std::false_type
        {
        };

        template <typename Scalar>
        struct IsMatrix<Matrix<Scalar>> : std::true_type
        {
        };
    }

    PythonObject ToPython(const SignalValue& value, const MatrixFunctions& functions)
    {
        return std::visit([&](const auto& typed) {
            if constexpr (IsMatrix<std::decay_t<decltype(typed)>>::value)
                return MatrixToPython(typed, functions);
            else
                return ScalarToPython(typed);
        }, value);
    }

    void FromPython(PyObject* object, const MatrixFunctions& functions, SignalValue& target)
    {
        std::visit([&](auto& typed) {
            if constexpr (IsMatrix<std::decay_t<decltype(typed)>>::value)
                ReadMatrix(object, functions, typed);
            else
                ReadScalar(object, typed);
        }, target);
    }
}
