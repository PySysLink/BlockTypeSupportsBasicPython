#include "SimulationBlockPython.h"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace BlockTypeSupports::BasicPythonSupport
{
    namespace
    {
        struct CreateValue
        {
            template <typename T>
            SignalValue operator()() const
            {
                return SignalValue{std::in_place_type<T>};
            }
        };

        std::shared_ptr<PySysLinkBase::SampleTime> ParseSampleTime(double value)
        {
            if (value == -1.0)
            {
                return std::make_shared<PySysLinkBase::SampleTime>(
                    PySysLinkBase::SampleTimeType::inherited,
                    std::vector<PySysLinkBase::SampleTimeType>{
                        PySysLinkBase::SampleTimeType::continuous,
                        PySysLinkBase::SampleTimeType::discrete});
            }
            if (!std::isfinite(value) || value <= 0.0)
            {
                throw std::invalid_argument(
                    "SampleTime must be greater than 0, or -1 to inherit the sample time");
            }
            return std::make_shared<PySysLinkBase::SampleTime>(PySysLinkBase::SampleTimeType::discrete, value);
        }

        // Empty in continuous time.
        std::optional<double> DiscreteSampleTime(const std::shared_ptr<PySysLinkBase::SampleTime>& sampleTime)
        {
            if (sampleTime && sampleTime->GetSampleTimeType() == PySysLinkBase::SampleTimeType::discrete)
            {
                return sampleTime->GetDiscreteSampleTime();
            }
            return std::nullopt;
        }
    }

    SimulationBlockPython::SimulationBlockPython(
        std::map<std::string, PySysLinkBase::ConfigurationValue> blockConfiguration,
        std::shared_ptr<PySysLinkBase::IBlockEventsHandler> eventsHandler,
        const std::vector<PySysLinkBase::PortTypeMetadata>& inputTypes,
        const std::vector<PySysLinkBase::PortTypeMetadata>& outputTypes,
        std::unique_ptr<IPythonBlock> pythonBlock)
        : ISimulationBlock(blockConfiguration, eventsHandler),
          sampleTime(ParseSampleTime(PySysLinkBase::ConfigurationValueManager::TryGetConfigurationValue<double>(
              "SampleTime", blockConfiguration))),
          pythonBlock(std::move(pythonBlock))
    {
        for (const auto& type : inputTypes)
        {
            inputPorts.push_back(PySysLinkBase::CreateInputPortOfType(type, true));
            inputValues.push_back(PySysLinkBase::DispatchType(*type.signalValueType, CreateValue{}));
        }
        for (const auto& type : outputTypes)
        {
            outputPorts.push_back(PySysLinkBase::CreateOutputPortOfType(type));
            outputValues.push_back(PySysLinkBase::DispatchType(*type.signalValueType, CreateValue{}));
        }
    }

    void SimulationBlockPython::ReadInputs() const
    {
        for (std::size_t i = 0; i < inputPorts.size(); ++i)
        {
            std::visit([&](auto& value) {
                using T = std::decay_t<decltype(value)>;
                value = inputPorts[i]->GetValue()->template TryCastToTyped<T>()->GetPayload();
            }, inputValues[i]);
        }
    }

    void SimulationBlockPython::ThrowBlockError(double time, const std::exception& error) const
    {
        throw std::runtime_error(
            "Python block '" + GetName() + "' at time " + std::to_string(time) + ": " + error.what());
    }

    const std::vector<std::shared_ptr<PySysLinkBase::OutputPort>> SimulationBlockPython::_ComputeOutputsOfBlock(
        const std::shared_ptr<PySysLinkBase::SampleTime> currentSampleTime,
        double currentTime,
        bool isMinorStep)
    {
        ReadInputs();
        try
        {
            pythonBlock->ComputeOutputs(
                DiscreteSampleTime(currentSampleTime), currentTime, isMinorStep, inputValues, outputValues);
        }
        catch (const std::exception& error)
        {
            ThrowBlockError(currentTime, error);
        }

        for (std::size_t i = 0; i < outputPorts.size(); ++i)
        {
            std::visit([&](const auto& value) {
                using T = std::decay_t<decltype(value)>;
                outputPorts[i]->SetValue(std::make_shared<PySysLinkBase::SignalValue<T>>(value));
            }, outputValues[i]);
        }
        return outputPorts;
    }

    const std::vector<std::pair<double, double>> SimulationBlockPython::GetEvents(
        const std::shared_ptr<PySysLinkBase::SampleTime> currentSampleTime,
        double eventTime,
        std::vector<double>,
        bool) const
    {
        std::vector<std::pair<double, double>> events;
        if (!pythonBlock->HasZeroCrossings())
        {
            return events;
        }

        ReadInputs();
        try
        {
            for (const double value :
                 pythonBlock->ComputeZeroCrossings(DiscreteSampleTime(currentSampleTime), eventTime, inputValues))
            {
                events.emplace_back(value, std::numeric_limits<double>::quiet_NaN());
            }
        }
        catch (const std::exception& error)
        {
            ThrowBlockError(eventTime, error);
        }
        return events;
    }
}
