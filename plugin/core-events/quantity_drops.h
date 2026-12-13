// Item Quantity (#1596): extra rolls of a dead monster's own TC from its killer's item_quantity stat (quantity_drops.cpp).
#pragma once

#include "death_steps.h"

#include <cstddef>

// Called by key_drops' monster-death listener after the uber steps.
auto QuantityDrops(const DeathContext& death) noexcept -> void;
// The player a kill counts for: the killer, or its owner (a missile, mercenary or summon); null for none.
auto KillerPlayer(const DeathContext& death) noexcept -> d2r::Unit*;
auto KillerPlayer(d2r::Game* game, const D2RL::Lifecycle::MonsterDeathEvent& event) noexcept -> d2r::Unit*;
// Live counters for the status command.
auto QuantityDropsCounters(char* out, size_t size) noexcept -> void;
