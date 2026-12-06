#pragma once

namespace StageCatalog {
struct Stage {
	std::string id;
	std::string displayName;
	std::vector<std::string> scenes;
	std::set<std::string> collectibleIds;
	std::map<std::string, std::set<std::string>> checkpointIdsByScene;
};

const std::vector<Stage>& All();
const Stage* FindById(const std::string& id);
const Stage* FindByScene(const std::string& sceneName);
std::string PlacementId(const std::string& sceneName, const std::string& entityName, const std::string& configuredId);
}
