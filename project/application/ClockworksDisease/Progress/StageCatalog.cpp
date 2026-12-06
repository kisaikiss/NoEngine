#include "stdafx.h"
#include "StageCatalog.h"
#include "engine/Functions/ECS/System/SystemSceneConfig.h"
#include "externals/nlohmann/json.hpp"

namespace StageCatalog {
namespace {
nlohmann::json ReadJson(const std::string& path) {
	std::ifstream file(path);
	if (!file) throw std::runtime_error("Cannot open " + path);
	return nlohmann::json::parse(file);
}

std::vector<Stage> Load() {
	try {
		const auto catalog = ReadJson("resources/game/ClockworksDisease/Stages/StageCatalog.json");
		std::vector<Stage> stages;
		std::set<std::string> stageIds;
		std::set<std::string> sceneNames;
		for (const auto& entry : catalog.at("stages")) {
			Stage stage;
			stage.id = entry.at("id").get<std::string>();
			stage.displayName = entry.at("displayName").get<std::string>();
			stage.scenes = entry.at("scenes").get<std::vector<std::string>>();
			if (stage.id.empty() || stage.scenes.empty() || !stageIds.insert(stage.id).second) {
				throw std::runtime_error("Invalid or duplicate stage: " + stage.id);
			}
			for (const auto& scene : stage.scenes) {
				if (!sceneNames.insert(scene).second) throw std::runtime_error("Duplicate scene: " + scene);
				const auto data = ReadJson(NoEngine::ECS::SystemSceneConfig::GetScenePath(scene));
				auto& checkpoints = stage.checkpointIdsByScene[scene];
				for (const auto& [name, entity] : data.at("entities").items()) {
					const auto& components = entity.at("components");
					if (const auto checkpoint = components.find("SavePointComponent"); checkpoint != components.end()) {
						const auto id = PlacementId(scene, name, checkpoint->value("persistentId", std::string{}));
						if (!checkpoints.insert(id).second) throw std::runtime_error("Duplicate checkpoint ID: " + id);
					}
					const auto item = components.find("CollectibleItemTag");
					if (item == components.end() || components.contains("GoalItemTag")) continue;
					const auto id = PlacementId(scene, name, item->is_object() ? item->value("persistentId", std::string{}) : std::string{});
					if (!stage.collectibleIds.insert(id).second) throw std::runtime_error("Duplicate collectible ID: " + id);
				}
			}
			stages.push_back(std::move(stage));
		}
		return stages;
	} catch (const std::exception& error) {
		LogWarning(std::string("Stage catalog: ") + error.what());
		return {};
	}
}
}

const std::vector<Stage>& All() {
	static const auto stages = Load();
	return stages;
}

const Stage* FindById(const std::string& id) {
	for (const auto& stage : All()) {
		if (stage.id == id) return &stage;
	}
	return nullptr;
}

const Stage* FindByScene(const std::string& sceneName) {
	for (const auto& stage : All()) {
		if (std::ranges::find(stage.scenes, sceneName) != stage.scenes.end()) return &stage;
	}
	return nullptr;
}

std::string PlacementId(const std::string& sceneName, const std::string& entityName, const std::string& configuredId) {
	if (!configuredId.empty()) return configuredId;
	if (sceneName.empty() || entityName.empty()) return {};
	return sceneName + "/" + entityName;
}
}
