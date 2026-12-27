#include <PySysLinkBase/IBlockFactory.h>
#include "BlockFactoryPython.h"
#include <PySysLinkBase/Logging.h>

extern "C" void RegisterBlockFactories(std::map<std::string, std::shared_ptr<PySysLinkBase::IBlockFactory>>& registry, std::map<std::string, PySysLinkBase::ConfigurationValue> pluginConfiguration) {
    registry["BasicPython"] = std::make_shared<BlockTypeSupports::BasicPythonSupport::BlockFactoryPython>(pluginConfiguration);
}

PSL_DEFINE_PLUGIN_LOGGER("plugin/python");
