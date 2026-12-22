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
#include "gameentitysystem.h"
#include "gamesystem.h"

class CEntityListener final : public IEntityListener
{
	void OnEntitySpawned(CEntityInstance* pEntity) override;
	void OnEntityCreated(CEntityInstance* pEntity) override;
	void OnEntityDeleted(CEntityInstance* pEntity) override;
	void OnEntityParentChanged(CEntityInstance* pEntity, CEntityInstance* pNewParent) override;
};

extern CEntityListener* g_pEntityListener;

void HEGrenadeModel_Precache(IEntityResourceManifest* pResourceManifest);