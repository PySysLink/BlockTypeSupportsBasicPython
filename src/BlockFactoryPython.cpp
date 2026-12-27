#include "BlockFactoryPython.h"

#include <stdexcept>
#include <vector>

#include "Paths.h"
#include "SimulationBlockPython.h"

namespace BlockTypeSupports::BasicPythonSupport
{
    namespace
    {
        using Configuration = std::map<std::string, PySysLinkBase::ConfigurationValue>;

        template <typename T>
        T GetOr(const Configuration& configuration, const std::string& key, T defaultValue)
        {
            if (configuration.find(key) == configuration.end())
            {
                return defaultValue;
            }
            return PySysLinkBase::ConfigurationValueManager::TryGetConfigurationValue<T>(key, configuration);
        }

        PythonSelection ReadSelection(
            const Configuration& configuration,
            const std::string& versionKey,
            const std::string& environmentKey)
        {
            PythonSelection selection;
            selection.version = PythonRuntime::ParseVersionSetting(GetOr<std::string>(configuration, versionKey, ""));
            selection.environmentPath = GetOr<std::string>(configuration, environmentKey, "");
            if (!selection.environmentPath.empty() && !Paths::IsDirectory(selection.environmentPath))
            {
                throw std::runtime_error("Python environment not found: " + selection.environmentPath);
            }
            return selection;
        }

        std::vector<std::string> SignalTypeNames(const std::vector<PySysLinkBase::PortTypeMetadata>& types)
        {
            std::vector<std::string> names;
            for (const auto& type : types)
            {
                if (type.category != PySysLinkBase::PortCategory::FullySupportedSignalValue || !type.signalValueType)
                {
                    throw std::invalid_argument("Python blocks only support fully supported signal value ports");
                }
                names.push_back(*type.signalValueType);
            }
            return names;
        }
    }

    BlockFactoryPython::BlockFactoryPython(Configuration pluginConfiguration)
        : pluginConfiguration(std::move(pluginConfiguration))
    {
    }

    std::shared_ptr<PySysLinkBase::ISimulationBlock> BlockFactoryPython::CreateBlock(
        Configuration blockConfiguration,
        std::shared_ptr<PySysLinkBase::IBlockEventsHandler> eventHandler)
    {
        using Manager = PySysLinkBase::ConfigurationValueManager;
        const auto name = Manager::TryGetConfigurationValue<std::string>("Name", blockConfiguration);
        try
        {
            const auto inputTypes = PySysLinkBase::ParsePortTypeMetadatas(
                Manager::TryGetConfigurationValue<std::vector<std::string>>("InputPortTypes", blockConfiguration));
            const auto outputTypes = PySysLinkBase::ParsePortTypeMetadatas(
                Manager::TryGetConfigurationValue<std::vector<std::string>>("OutputPortTypes", blockConfiguration));

            PythonBlockDefinition definition;
            definition.filePath = Paths::Absolute(
                Manager::TryGetConfigurationValue<std::string>("PythonFilePath", blockConfiguration));
            definition.entryPoint = Manager::TryGetConfigurationValue<std::string>("EntryPoint", blockConfiguration);
            definition.parameters = GetOr<std::string>(blockConfiguration, "Parameters", "{}");
            definition.inputTypes = SignalTypeNames(inputTypes);
            definition.outputTypes = SignalTypeNames(outputTypes);

            PythonPluginOptions options;
            options.selection = ReadSelection(
                pluginConfiguration, "BasicPythonSupport/pythonVersion", "BasicPythonSupport/pythonEnvironment");
            options.modulePaths = GetOr<std::vector<std::string>>(
                pluginConfiguration, "BasicPythonSupport/pythonModulePaths", {});

            auto& core = PythonRuntime::GetCore(
                options, ReadSelection(blockConfiguration, "PythonVersion", "PythonEnvironment"));
            return std::make_shared<SimulationBlockPython>(
                blockConfiguration, eventHandler, inputTypes, outputTypes, core.CreateBlock(definition));
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error("Python block '" + name + "': " + error.what());
        }
    }
}
