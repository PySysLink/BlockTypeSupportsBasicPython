#ifndef SRC_BASIC_PYTHON_CORE_SIGNAL_CONVERSIONS_H
#define SRC_BASIC_PYTHON_CORE_SIGNAL_CONVERSIONS_H

// Python.h must come before the standard headers.
#include "PythonObject.h"

#include "../PythonCoreApi.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    // Functions of the support module used to convert matrices.
    struct MatrixFunctions
    {
        PyObject* make = nullptr;
        PyObject* read = nullptr;
    };

    PythonObject ToPython(const SignalValue& value, const MatrixFunctions& functions);

    // Converts to the type that target already holds. Throws if it does not fit.
    void FromPython(PyObject* object, const MatrixFunctions& functions, SignalValue& target);
}

#endif // SRC_BASIC_PYTHON_CORE_SIGNAL_CONVERSIONS_H
