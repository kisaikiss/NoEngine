#include "stdafx.h"
#include "SaveRepository.h"
#include "externals/nlohmann/json.hpp"
#include <algorithm>

namespace SaveRepository {
namespace {
using Json = nlohmann::json;

uint32_t ReadCount(const Json& object, const char* key, uint32_t fallback = 0) {
	const auto value = object.find(key);
	if (value == object.end()) return fallback;
	if (!value->is_number_integer() || (!value->is_number_unsigned() && value->get<int64_t>() < 0) ||
		value->get<uint64_t>() > std::numeric_limits<uint32_t>::max()) {
		throw std::runtime_error(std::string("Invalid save field: ") + key);
	}
	return value->get<uint32_t>();
}

SaveData Decode(const Json& root) {
	if (ReadCount(root, "schemaVersion") != SaveData::kSchemaVersion) throw std::runtime_error("Unsupported save version");
	const auto& player = root.at("player");
	const auto& resume = root.at("resume");
	const auto& stages = root.at("stages");
	if (!player.is_object() || !resume.is_object() || !stages.is_object()) throw std::runtime_error("Invalid save structure");

	SaveData data;
	data.player = SavedPlayerProgress{
		ReadCount(player, "level", 1), ReadCount(player, "experience"), ReadCount(player, "skillPoints"),
		player.value("purchasedSkillIds", std::vector<std::string>{})
	};
	data.resume = SaveResumePoint{
		resume.at("stageId").get<std::string>(), resume.at("sceneName").get<std::string>(), resume.at("checkpointId").get<std::string>()
	};
	if (data.player->level == 0 || data.resume->stageId.empty() || data.resume->sceneName.empty() || data.resume->checkpointId.empty()) {
		throw std::runtime_error("Invalid save level or resume point");
	}
	data.completedDialogueIds = root.value("completedDialogueIds", std::set<std::string>{});
	data.completedIntroIds = root.value("completedIntroIds", std::set<std::string>{});
	const auto warpConnections = root.value("warpConnections", Json::object());
	if (!warpConnections.is_object()) throw std::runtime_error("Invalid warp connections");
	for (const auto& [fromScene, destinations] : warpConnections.items()) {
		if (fromScene.empty() || !destinations.is_object()) throw std::runtime_error("Invalid warp source");
		for (const auto& [toScene, entry] : destinations.items()) {
			const auto& position = entry.at("returnPosition");
			if (toScene.empty() || toScene == fromScene || !position.is_array() || position.size() != 3) {
				throw std::runtime_error("Invalid warp destination or position");
			}
			SavedWarpConnection connection{entry.at("blockId").get<std::string>(), position.get<std::array<float, 3>>()};
			if (connection.blockId.empty() || !std::ranges::all_of(connection.returnPosition, [](float axis) { return std::isfinite(axis); })) {
				throw std::runtime_error("Invalid warp block or position");
			}
			data.warpConnections[fromScene].emplace(toScene, std::move(connection));
		}
	}
	for (const auto& [id, entry] : stages.items()) {
		SavedStageProgress stage;
		stage.collectedItemIds = entry.value("collectedItemIds", std::set<std::string>{});
		stage.playSeconds = entry.value("playSeconds", 0.0);
		stage.deathCount = ReadCount(entry, "deathCount");
		stage.reached = entry.value("reached", false);
		if (id.empty() || !std::isfinite(stage.playSeconds) || stage.playSeconds < 0.0 ||
			stage.playSeconds > std::numeric_limits<uint32_t>::max()) throw std::runtime_error("Invalid stage progress");
		data.stages.emplace(id, std::move(stage));
	}
	return data;
}

Json Encode(const SaveData& data) {
	const auto& player = data.player.value();
	const auto& resume = data.resume.value();
	Json stages = Json::object();
	for (const auto& [id, stage] : data.stages) {
		stages[id] = {{"collectedItemIds", stage.collectedItemIds}, {"playSeconds", stage.playSeconds},
			{"deathCount", stage.deathCount}, {"reached", stage.reached}};
	}
	Json warpConnections = Json::object();
	for (const auto& [fromScene, destinations] : data.warpConnections) {
		for (const auto& [toScene, connection] : destinations) {
			warpConnections[fromScene][toScene] = {{"blockId", connection.blockId}, {"returnPosition", connection.returnPosition}};
		}
	}
	return {
		{"schemaVersion", SaveData::kSchemaVersion},
		{"player", {{"level", player.level}, {"experience", player.experience}, {"skillPoints", player.skillPoints},
			{"purchasedSkillIds", player.purchasedSkillIds}}},
		{"stages", std::move(stages)}, {"completedDialogueIds", data.completedDialogueIds},
		{"completedIntroIds", data.completedIntroIds},
		{"warpConnections", std::move(warpConnections)},
		{"resume", {{"stageId", resume.stageId}, {"sceneName", resume.sceneName}, {"checkpointId", resume.checkpointId}}}
	};
}
}

std::filesystem::path SlotPath() {
	return std::filesystem::absolute(L"resources/game/ClockworksDisease/save.json");
}

std::optional<SaveData> Load(const std::filesystem::path& path) {
	if (!std::filesystem::exists(path)) return std::nullopt;
	std::ifstream file(path, std::ios::binary);
	if (!file) throw std::runtime_error("Cannot open save file");
	return Decode(Json::parse(file));
}

void Write(const std::filesystem::path& path, const SaveData& data) {
	const auto contents = Encode(data).dump(2);
	const auto directory = path.parent_path();
	std::filesystem::create_directories(directory);
	wchar_t temporaryName[MAX_PATH]{};
	if (GetTempFileNameW(directory.c_str(), L"cds", 0, temporaryName) == 0) {
		throw std::system_error(GetLastError(), std::system_category(), "Cannot create temporary save");
	}
	const std::filesystem::path temporary(temporaryName);
	try {
		std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
		file.exceptions(std::ios::badbit | std::ios::failbit);
		file << contents << '\n';
		file.close();
		if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
			throw std::system_error(GetLastError(), std::system_category(), "Cannot replace save file");
		}
	} catch (...) {
		std::error_code ignored;
		std::filesystem::remove(temporary, ignored);
		throw;
	}
}
}
