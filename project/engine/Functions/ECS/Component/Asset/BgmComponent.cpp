#include "stdafx.h"
#include "BgmComponent.h"
#include "engine/Editor/Reflection/ReflectionMacros.h"

REFLECT_STRUCT_BEGIN(NoEngine::Component::BgmComponent, "Audio")
REFLECT_ASSET_PATH_FIELD(filePath, Audio),
REFLECT_FIELD(volume),
REFLECT_FIELD(loop)
REFLECT_STRUCT_END(NoEngine::Component::BgmComponent)
