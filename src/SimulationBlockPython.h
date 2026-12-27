#ifndef SRC_PYTHON_SIMULATION_BLOCK_H
#define SRC_PYTHON_SIMULATION_BLOCK_H

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <PySysLinkBase/ISimulationBlock.h>

#include "PythonCoreApi.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    class SimulationBlockPython : public PySysLinkBase::ISimulationBlock
    {
    public:
        SimulationBlockPython(
            std::map<std::string, PySysLinkBase::ConfigurationValue> blockConfiguration,
            std::shared_ptr<PySysLinkBase::IBlockEventsHandler> eventsHandler,
            const std::vector<PySysLinkBase::PortTypeMetadata>& inputTypes,
            const std::vector<PySysLinkBase::PortTypeMetadata>& outputTypes,
            std::unique_ptr<IPythonBlock> pythonBlock);

        const std::shared_ptr<PySysLinkBase::SampleTime> GetSampleTime() const override { return sampleTime; }
        void SetSampleTime(std::shared_ptr<PySysLinkBase::SampleTime> value) override { sampleTime = std::move(value); }

        std::vector<std::shared_ptr<PySysLinkBase::InputPort>> GetInputPorts() const override { return inputPorts; }
        const std::vector<std::shared_ptr<PySysLinkBase::OutputPort>> GetOutputPorts() const override { return outputPorts; }

        const std::vector<std::shared_ptr<PySysLinkBase::OutputPort>> _ComputeOutputsOfBlock(
            const std::shared_ptr<PySysLinkBase::SampleTime> currentSampleTime,
            double currentTime,
            bool isMinorStep = false) override;

        bool _TryUpdateConfigurationValue(std::string, PySysLinkBase::ConfigurationValue) override { return false; }

    private:
        std::shared_ptr<PySysLinkBase::SampleTime> sampleTime;
        std::vector<std::shared_ptr<PySysLinkBase::InputPort>> inputPorts;
        std::vector<std::shared_ptr<PySysLinkBase::OutputPort>> outputPorts;
        // Hold a value of the type of each port.
        std::vector<SignalValue> inputValues;
        std::vector<SignalValue> outputValues;
        std::unique_ptr<IPythonBlock> pythonBlock;
    };
}

#endif // SRC_PYTHON_SIMULATION_BLOCK_H
