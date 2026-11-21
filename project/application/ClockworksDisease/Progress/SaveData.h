#pragma once

struct SavedPlayerProgress {
	uint32_t level = 1;
	uint32_t experience = 0;
	uint32_t skillPoints = 0;
	std::vector<std::string> purchasedSkillIds;
};

struct SavedStageProgress {
	std::set<std::string> collectedItemIds;
	double playSeconds = 0.0;
	uint32_t deathCount = 0;
	bool reached = false;
};

struct SaveResumePoint {
	std::string stageId;
	std::string sceneName;
	std::string checkpointId;
};

struct SaveData {
	static constexpr int kSchemaVersion = 1;
	std::optional<SavedPlayerProgress> player;
	std::map<std::string, SavedStageProgress> stages;
	std::set<std::string> completedDialogueIds;
	std::optional<SaveResumePoint> resume;
};
