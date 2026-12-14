/**
 * =============================================================================
 * CS2Fixes
 * Copyright (C) 2023-2026 Source2ZE
 * =============================================================================
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License, version 3.0, as published by the
 * Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "soundeventinfo.h"
#include <unordered_map>
#include "interfaces/interfaces.h"
#include "soundsystem/isoundopsystem.h"
#include "tier0/tier0_strtools.h"

static ISoundOpSystem* s_pSoundOpSystem = nullptr;

// Declared duration of one pass of each soundevent the sound system knows, 0 when it declares none
static std::unordered_map<uint32_t, float> s_Durations;

// Whether each soundevent the sound system knows is a footstep
static std::unordered_map<uint32_t, bool> s_Footsteps;

void SoundEventInfo_Init(CreateInterfaceFn engineFactory)
{
	s_pSoundOpSystem = engineFactory ? (ISoundOpSystem*)engineFactory(SOUNDOPSYSTEM_INTERFACE_VERSION, nullptr) : nullptr;
}

void SoundEventInfo_Reset()
{
	s_Durations.clear();
	s_Footsteps.clear();
}

float SoundEventInfo_GetDuration(uint32_t hash)
{
	if (!s_pSoundOpSystem)
		return 0.0f;

	auto it = s_Durations.find(hash);

	if (it != s_Durations.end())
		return it->second;

	// With SoundSystem/DisableSoundOnDedicatedServer nothing is loaded and every hash is unknown
	if (!s_pSoundOpSystem->IsValidSoundEvent(hash))
		return 0.0f;

	// -1 when unknown, 0 when the soundevent declares no duration
	float flDuration = s_pSoundOpSystem->GetSoundDuration(hash);

	// Also keeps NaN out
	if (!(flDuration > 0.0f))
		flDuration = 0.0f;

	s_Durations[hash] = flDuration;
	return flDuration;
}

const char* SoundEventInfo_GetName(uint32_t hash)
{
	if (!s_pSoundOpSystem)
		return nullptr;

	const char* pName = s_pSoundOpSystem->GetSoundEventName(hash);

	return pName && *pName ? pName : nullptr;
}

bool SoundEventInfo_IsFootstep(uint32_t hash)
{
	auto it = s_Footsteps.find(hash);

	if (it != s_Footsteps.end())
		return it->second;

	const char* pName = SoundEventInfo_GetName(hash);

	// Not cached: the soundevent may still be loading
	if (!pName)
		return false;

	// Steps (CT_Concrete.StepLeft), landings (Land_Concrete.StepRight) and water steps (CT_Water.StepLeft) all contain ".Step".
	// The sound system does not say whether it keeps the case of the name
	const bool bFootstep = V_stristr(pName, ".Step") || !V_stricmp(pName, "Default.WalkJump");

	s_Footsteps[hash] = bFootstep;
	return bFootstep;
}
