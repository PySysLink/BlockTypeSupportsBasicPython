#ifndef SRC_BASIC_PYTHON_CORE_PYTHON_OBJECT_H
#define SRC_BASIC_PYTHON_CORE_PYTHON_OBJECT_H

// Py_LIMITED_API is defined by the build. It restricts this library to the
// stable ABI, so the same binary works with every Python from 3.11 on.
#ifndef Py_LIMITED_API
#error "The Python core must be built with Py_LIMITED_API"
#endif
#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include <stdexcept>
#include <string>
#include <utility>

namespace BlockTypeSupports::BasicPythonSupport
{
    class GilLock
    {
    public:
        GilLock() : state(PyGILState_Ensure()) {}
        ~GilLock() { PyGILState_Release(state); }
        GilLock(const GilLock&) = delete;
        GilLock& operator=(const GilLock&) = delete;

    private:
        PyGILState_STATE state;
    };

    // Owned reference. Uses the function versions of the reference counting
    // operations: the macros would compile the object layout into this library.
    class PythonObject
    {
    public:
        PythonObject() = default;
        static PythonObject Steal(PyObject* object) { return PythonObject(object); }
        static PythonObject Borrow(PyObject* object)
        {
            Py_IncRef(object);
            return PythonObject(object);
        }

        PythonObject(PythonObject&& other) noexcept : object(std::exchange(other.object, nullptr)) {}
        PythonObject& operator=(PythonObject&& other) noexcept
        {
            std::swap(object, other.object);
            return *this;
        }
        PythonObject(const PythonObject&) = delete;
        PythonObject& operator=(const PythonObject&) = delete;
        ~PythonObject() { Py_DecRef(object); }

        PyObject* Get() const { return object; }
        PyObject* Release() { return std::exchange(object, nullptr); }
        explicit operator bool() const { return object != nullptr; }

    private:
        explicit PythonObject(PyObject* object) : object(object) {}
        PyObject* object = nullptr;
    };

    // Text of the current Python exception, with its traceback. Clears it.
    std::string TakePythonError();

    // Takes ownership of a new reference, or throws the current Python error.
    inline PythonObject CheckNew(PyObject* object)
    {
        if (!object)
        {
            throw std::runtime_error(TakePythonError());
        }
        return PythonObject::Steal(object);
    }

    inline void CheckStatus(int status)
    {
        if (status < 0)
        {
            throw std::runtime_error(TakePythonError());
        }
    }
}

#endif // SRC_BASIC_PYTHON_CORE_PYTHON_OBJECT_H
