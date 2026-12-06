#pragma once

namespace GameSoundEffects {

enum class Effect {
	kJump,
	kLanding,
	kAttack,
	kShoot,
	kDeath,
	kEnemyDamage,
	kGetItem,
	kGetBigItem,
	kCount,
};

void Load();
void Play(Effect effect);

}
