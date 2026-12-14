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
#include <unordered_map>
#include <vector>

// Estimates how many playback voices each client has in use from the soundevent starts the server sent it
// (CMsgSosStartSoundEvent): live starts x voices per start, a start being live for its hold time. A further start is
// refused for a client whose estimate has reached its budget, and admissions are spread evenly in time instead of
// refilling the whole budget in one tick: each client has a bucket of voice-seconds that refills at `budget` per second,
// and an admitted start takes voices per start x hold out of it.
// Plain C++, no engine types: the caller passes the player slot, the soundevent hash and the current time.
class CSoundEventLimiter
{
public:
	static constexpr int MAX_SLOTS = 64;
	// A client has 512 voices, so a budget above this means nothing; also bounds the per-slot state (a start is at least
	// one voice, so there are never more live starts than this)
	static constexpr int MAX_BUDGET = 510;
	// Most voices one start is assumed to use
	static constexpr float MAX_VOICES_PER_START = 64.0f;
	// A hash that already holds this many live units counts as being spammed
	static constexpr int SPAM_UNITS = 4;
	// Seconds of the budget the bucket holds: the burst a client may be sent after being idle (the bucket capacity is
	// budget x this, in voice-seconds). Under a flood the starts are admitted at the refill rate, spread over the ticks
	static constexpr double BURST_WINDOW = 0.25;

	CSoundEventLimiter();

	// Returns true when the start is admitted for this client (and charges it), false when it should be removed from the
	// client's recipients. now and hold are in seconds, budget (voices) is clamped to 1..MAX_BUDGET, voicesPerStart to
	// 1..MAX_VOICES_PER_START, reserve to 0..1. A start is admitted when
	//  - the bucket is above zero (it is refilled by the time since the previous call for this client, at `budget`
	//    voice-seconds per second, up to budget x BURST_WINDOW; a client without state has it full),
	//  - fewer than budget / voicesPerStart (at least 1) starts are live, and
	//  - the hash is not being spammed: the last reserve fraction of that many live starts is only available to hashes
	//    holding fewer than SPAM_UNITS live units.
	// An admitted start takes voicesPerStart x hold out of the bucket, which may leave it below zero (a debt that the
	// refill pays back before the next start), so a start that costs more than the capacity is still admitted.
	// A start refused by the live cap or the reserve leaves at most its own cost in the bucket: otherwise the bucket would
	// fill up while the live starts hold a flood back, and starts that were admitted together (and so expire together) would
	// be replaced all at once in one tick. All arguments are read on every call, a change applies at once.
	bool Admit(int slot, uint32_t hash, double now, float hold, int budget, float voicesPerStart, float reserve);

	// Forget everything about one slot / all slots
	void Reset(int slot);
	void ResetAll();

	struct Expiry_t
	{
		double m_flExpire;
		uint32_t m_uHash;
	};

private:
	// Open addressing table hash -> live units, linear probing, backward shift deletion, never allocates.
	// At most MAX_BUDGET distinct keys are live, so the load stays below 0.5
	struct CountTable_t
	{
		static constexpr uint32_t SIZE = 1024;
		uint32_t m_Keys[SIZE];
		uint16_t m_Counts[SIZE]; // 0 = empty

		int Get(uint32_t key) const;
		void Increment(uint32_t key);
		void Decrement(uint32_t key);
		void Clear();

	private:
		static uint32_t Home(uint32_t key) { return (key * 2654435761u) >> 22; } // top 10 bits
	};

	struct Slot_t
	{
		std::vector<Expiry_t> m_Heap; // min-heap on m_flExpire
		CountTable_t m_Counts;
		bool m_bBucketUsed = false; // false: the bucket is full whatever its capacity is
		double m_flBucket = 0.0;	// voice-seconds, below zero while paying back a start that cost more than was there
		double m_flBucketTime = 0.0;
	};

	void Expire(Slot_t& slot, double now);

	Slot_t m_Slots[MAX_SLOTS];
};

extern CSoundEventLimiter g_SoundEventLimiter;

// Per client and per soundevent token bucket: a client is sent at most `max` starts of the same soundevent per `window`
// seconds (a burst of `max` is admitted from a full bucket, then `max` more every window), the rest is refused.
// Independent from CSoundEventLimiter, which budgets all soundevents together.
// Plain C++, no engine types: the caller passes the player slot, the soundevent hash and the current time.
class CSoundEventThrottle
{
public:
	static constexpr int MAX_SLOTS = CSoundEventLimiter::MAX_SLOTS;
	// Distinct soundevents tracked per client. Far above what a map uses, only bounds the memory (and the work of one purge)
	static constexpr size_t MAX_HASHES = 4096;

	CSoundEventThrottle();

	// Returns true when the start is admitted for this client (and takes a token), false when it should be removed from
	// the client's recipients. now and window are in seconds, max is the bucket capacity (at least 1) and window at least
	// 0.05: both are read on every call, so a change applies at once
	bool Admit(int slot, uint32_t hash, double now, int max, float window);

	// Forget everything about one slot / all slots
	void Reset(int slot);
	void ResetAll();

private:
	struct Bucket_t
	{
		double m_flTokens;
		double m_flLastRefill;
	};

	std::unordered_map<uint32_t, Bucket_t> m_Slots[MAX_SLOTS];
};

extern CSoundEventThrottle g_SoundEventThrottle;

// What the debug line reports about one client since the previous line: the starts sent and the starts dropped by each
// mechanism. Plain counters, counted whether or not the debug line is on so that it can be switched on at any time
struct CSoundEventStats
{
	// Seconds without a debug line after which the counts of a client no longer describe the last second
	static constexpr double STALE_WINDOW = 2.0;

	uint32_t m_uSent = 0;
	uint32_t m_uDroppedBudget = 0;
	uint32_t m_uDroppedThrottle = 0;
	uint32_t m_uDroppedDistance = 0;
	uint32_t m_uLastDropped = 0; // hash of the start dropped last, only meaningful while something was dropped
	double m_flWindowStart = 0.0;

	uint32_t Dropped() const { return m_uDroppedBudget + m_uDroppedThrottle + m_uDroppedDistance; }

	// Ends the window and hands out its counts when at least a second has passed since the previous one, otherwise returns
	// false and does nothing. Returns true only when something was dropped in the window and the counts are not stale: when
	// no window was ended for longer than STALE_WINDOW (or ever, the debug line may just have been switched on) the counts
	// cover more than the last second, so that call only starts a fresh window and returns false
	bool Take(double now, CSoundEventStats& out);
};
