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

#include "soundeventlimiter.h"
#include <algorithm>
#include <cstring>

CSoundEventLimiter g_SoundEventLimiter;

// Comparator for std::push_heap / std::pop_heap: the entry that expires first sits at the front
static bool ExpiresLater(const CSoundEventLimiter::Expiry_t& a, const CSoundEventLimiter::Expiry_t& b)
{
	return a.m_flExpire > b.m_flExpire;
}

int CSoundEventLimiter::CountTable_t::Get(uint32_t key) const
{
	for (uint32_t i = Home(key);; i = (i + 1) & (SIZE - 1))
	{
		if (m_Counts[i] == 0)
			return 0;

		if (m_Keys[i] == key)
			return m_Counts[i];
	}
}

void CSoundEventLimiter::CountTable_t::Increment(uint32_t key)
{
	for (uint32_t i = Home(key);; i = (i + 1) & (SIZE - 1))
	{
		if (m_Counts[i] == 0)
		{
			m_Keys[i] = key;
			m_Counts[i] = 1;
			return;
		}

		if (m_Keys[i] == key)
		{
			m_Counts[i]++;
			return;
		}
	}
}

void CSoundEventLimiter::CountTable_t::Decrement(uint32_t key)
{
	uint32_t i = Home(key);

	while (m_Counts[i] != 0 && m_Keys[i] != key)
		i = (i + 1) & (SIZE - 1);

	if (m_Counts[i] == 0)
		return;

	if (--m_Counts[i] != 0)
		return;

	// Backward shift deletion: move later members of the probe run into the hole when their home allows it
	uint32_t hole = i;

	for (uint32_t j = (i + 1) & (SIZE - 1); m_Counts[j] != 0; j = (j + 1) & (SIZE - 1))
	{
		uint32_t home = Home(m_Keys[j]);

		// Entry j can move to the hole unless its home lies cyclically in (hole, j]
		bool bHomeInRange = hole <= j ? (home > hole && home <= j) : (home > hole || home <= j);

		if (bHomeInRange)
			continue;

		m_Keys[hole] = m_Keys[j];
		m_Counts[hole] = m_Counts[j];
		m_Counts[j] = 0;
		hole = j;
	}
}

void CSoundEventLimiter::CountTable_t::Clear()
{
	memset(m_Counts, 0, sizeof(m_Counts));
}

CSoundEventLimiter::CSoundEventLimiter()
{
	for (Slot_t& slot : m_Slots)
	{
		slot.m_Heap.reserve(MAX_BUDGET + 1);
		slot.m_Counts.Clear();
	}
}

void CSoundEventLimiter::Expire(Slot_t& slot, double now)
{
	while (!slot.m_Heap.empty() && slot.m_Heap.front().m_flExpire <= now)
	{
		slot.m_Counts.Decrement(slot.m_Heap.front().m_uHash);
		std::pop_heap(slot.m_Heap.begin(), slot.m_Heap.end(), ExpiresLater);
		slot.m_Heap.pop_back();
	}
}

bool CSoundEventLimiter::Admit(int slotIndex, uint32_t hash, double now, float hold, int budget, float reserve)
{
	if (slotIndex < 0 || slotIndex >= MAX_SLOTS)
		return true;

	Slot_t& slot = m_Slots[slotIndex];

	budget = std::clamp(budget, 1, MAX_BUDGET);
	reserve = std::clamp(reserve, 0.0f, 1.0f);

	Expire(slot, now);

	int iLive = (int)slot.m_Heap.size();
	bool bAdmit = iLive < budget;

	if (bAdmit && reserve > 0.0f && (float)iLive >= (float)budget * (1.0f - reserve))
		bAdmit = slot.m_Counts.Get(hash) < SPAM_UNITS;

	if (!bAdmit)
		return false;

	slot.m_Counts.Increment(hash);
	slot.m_Heap.push_back({now + std::max((double)hold, 0.0), hash});
	std::push_heap(slot.m_Heap.begin(), slot.m_Heap.end(), ExpiresLater);
	return true;
}

void CSoundEventLimiter::Reset(int slotIndex)
{
	if (slotIndex < 0 || slotIndex >= MAX_SLOTS)
		return;

	Slot_t& slot = m_Slots[slotIndex];
	slot.m_Heap.clear();
	slot.m_Counts.Clear();
}

void CSoundEventLimiter::ResetAll()
{
	for (int i = 0; i < MAX_SLOTS; i++)
		Reset(i);
}

CSoundEventThrottle g_SoundEventThrottle;

CSoundEventThrottle::CSoundEventThrottle()
{
	for (auto& buckets : m_Slots)
		buckets.reserve(256);
}

bool CSoundEventThrottle::Admit(int slotIndex, uint32_t hash, double now, int max, float window)
{
	if (slotIndex < 0 || slotIndex >= MAX_SLOTS)
		return true;

	auto& buckets = m_Slots[slotIndex];

	max = std::max(max, 1);
	window = std::max(window, 0.05f);

	auto it = buckets.find(hash);

	if (it == buckets.end())
	{
		// Bounds the memory, whatever a map sends. Forgetting a bucket only gives its soundevent a full one again
		if (buckets.size() >= MAX_HASHES)
			buckets.clear();

		// A new soundevent starts with a full bucket, this start takes one token
		buckets[hash] = {(double)max - 1.0, now};
		return true;
	}

	Bucket_t& bucket = it->second;

	// max tokens per window, never more than max stored. A clock that went backwards refills nothing
	const double flElapsed = std::max(now - bucket.m_flLastRefill, 0.0);
	bucket.m_flTokens = std::min(bucket.m_flTokens + flElapsed * ((double)max / (double)window), (double)max);
	bucket.m_flLastRefill = std::max(now, bucket.m_flLastRefill);

	if (bucket.m_flTokens < 1.0)
		return false;

	bucket.m_flTokens -= 1.0;
	return true;
}

void CSoundEventThrottle::Reset(int slotIndex)
{
	if (slotIndex < 0 || slotIndex >= MAX_SLOTS)
		return;

	// Keeps the allocated buckets, a slot is reused by the next player
	m_Slots[slotIndex].clear();
}

void CSoundEventThrottle::ResetAll()
{
	for (int i = 0; i < MAX_SLOTS; i++)
		Reset(i);
}

bool CSoundEventStats::Take(double now, CSoundEventStats& out)
{
	if (now - m_flWindowStart < 1.0)
		return false;

	const bool bStale = now - m_flWindowStart > STALE_WINDOW;

	out = *this;
	*this = CSoundEventStats();
	m_flWindowStart = now;

	return !bStale && out.Dropped() != 0;
}
