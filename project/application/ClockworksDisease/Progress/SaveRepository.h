#pragma once
#include "SaveData.h"

namespace SaveRepository {
std::filesystem::path SlotPath();
std::optional<SaveData> Load(const std::filesystem::path& path);
void Write(const std::filesystem::path& path, const SaveData& data);
}
