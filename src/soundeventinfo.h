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

#pragma once
#include <cstdint>
#include "tier0/interface.h"

// What the sound system knows about a soundevent, for the soundevent limiters. This is the only place that uses the sound
// system's interface (the SDK's soundsystem/isoundopsystem.h cannot be included next to src/cs2_sdk/entity/globaltypes.h), so
// the functions take and return plain types. Everything is main thread only.

// Looks the sound system up in the engine's factory. Optional: when it is missing (or has another version, the lookup asks for
// the exact one) the functions below behave as if the sound system knew no soundevent, the plugin loads normally
void SoundEventInfo_Init(CreateInterfaceFn engineFactory);

// Forget everything cached, call on map change: soundevents reload with the map
void SoundEventInfo_Reset();

// Seconds one pass of the soundevent lasts, 0 when it declares no duration, when it is unknown or without a sound system.
// Cached for the soundevents the sound system knows, not for unknown ones: one may still be loading
float SoundEventInfo_GetDuration(uint32_t hash);

// Whether the soundevent is a footstep: a step, a landing or a water step (its name contains ".Step", the game's own test),
// or the jump sound (Default.WalkJump). False when the name is unknown, so a soundevent the sound system does not know is
// never taken for one. Cached per soundevent the sound system knows
bool SoundEventInfo_IsFootstep(uint32_t hash);

// The soundevent's name, nullptr when it is unknown or without a sound system. Valid for the rest of the process
const char* SoundEventInfo_GetName(uint32_t hash);
