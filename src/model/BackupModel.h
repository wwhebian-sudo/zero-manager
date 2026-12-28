#pragma once

#include "model/AppManagerModel.h"

#include <string>
#include <vector>

namespace zeromanager {

class BackupModel {
public:
    static std::string SerializeAppList(const std::vector<ManagedApp>& apps);
    static std::vector<std::string> ParseAppList(const std::string& content);
    static bool SaveToFile(const std::string& filePath, const std::vector<ManagedApp>& apps);
    static std::vector<std::string> LoadFromFile(const std::string& filePath);
};

} // namespace zeromanager
