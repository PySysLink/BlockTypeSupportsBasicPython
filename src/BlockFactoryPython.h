#ifndef SRC_PYTHON_BLOCK_FACTORY_H
#define SRC_PYTHON_BLOCK_FACTORY_H

#include <map>
#include <memory>
#include <string>

#include <PySysLinkBase/ConfigurationValue.h>
#include <PySysLinkBase/IBlockEventsHandler.h>
#include <PySysLinkBase/IBlockFactory.h>

#include "PythonRuntime.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    class BlockFactoryPython : public PySysLinkBase::IBlockFactory
    {
    public:
        explicit BlockFactoryPython(std::map<std::string, PySysLinkBase::ConfigurationValue> pluginConfiguration);

        std::shared_ptr<PySysLinkBase::ISimulationBlock> CreateBlock(
            std::map<std::string, PySysLinkBase::ConfigurationValue> blockConfiguration,
            std::shared_ptr<PySysLinkBase::IBlockEventsHandler> eventHandler) override;

    private:
        std::map<std::string, PySysLinkBase::ConfigurationValue> pluginConfiguration;
    };
}

#endif // SRC_PYTHON_BLOCK_FACTORY_H
