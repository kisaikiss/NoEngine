#pragma once
#include "engine/NoEngine.h"
#include "../../Progress/SaveData.h"

namespace MainStageProgress {
void QueueCapture(No::Entity warp);
void QueueSave(No::Entity player, No::Entity checkpoint);
void CaptureIfQueued(No::Registry& registry);
void RestoreCurrentScene(No::Registry& registry);
void Reset();
std::optional<SaveData> ReadSave();
std::string StartFromSave(SaveData data);
std::string PlacementId(No::Registry& registry, No::Entity entity, const std::string& sceneName, const std::string& configuredId);
bool HasReachedStage(const std::string& id);
}

class MainStageProgressRestoreSystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override;
private:
	bool restored_ = false;
};

class MainStageProgressCaptureSystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override;
};
