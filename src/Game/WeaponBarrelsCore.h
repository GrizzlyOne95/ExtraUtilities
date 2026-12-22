// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#pragma once

#include "Game/WeaponControlCore.h"

#include <cstddef>
#include <cstdint>

// Pure logic behind exu.SetWeaponBarrels (src/Game/WeaponBarrels.cpp). No
// engine access, so it is host-tested (tests/host/weapon_barrels_core_tests.cpp).
namespace ExtraUtilities::WeaponBarrels
{
	constexpr int kMinBarrels = 2;
	constexpr int kMaxBarrels = 8;
	// The engine's hardpoint lookup compares three characters, starting at the
	// sixth of the model part's eight-character name ("kmm11gc1" is GC1).
	constexpr std::size_t kNameLength = 3;
	constexpr std::size_t kPartPrefixLength = 5;
	// Far above any unit's part count; stops a damaged tree from looping.
	constexpr int kMaxNodes = 512;

	struct Entry
	{
		std::uint32_t handle = 0;
		int slot = 0;
		int count = 0;
		int current = 0;              // barrel the next round leaves from
		const void* weapon = nullptr; // weapon the counter belongs to
		char names[kMaxBarrels][kNameLength + 1] = {};
	};

	constexpr char Upper(char c) noexcept
	{
		return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
	}

	// Stores a hardpoint name in upper case. False unless it is exactly three
	// printable, non-space characters.
	inline bool StoreName(const char* text, std::size_t length, char (&out)[kNameLength + 1]) noexcept
	{
		out[0] = '\0';
		if (text == nullptr || length != kNameLength) return false;
		for (std::size_t i = 0; i < kNameLength; ++i)
		{
			const auto c = static_cast<unsigned char>(text[i]);
			if (c <= 0x20 || c > 0x7E) return false;
		}
		for (std::size_t i = 0; i < kNameLength; ++i) out[i] = Upper(text[i]);
		out[kNameLength] = '\0';
		return true;
	}

	// partName is the node's fixed eight-byte name.
	inline bool PartMatches(const char* partName, const char (&name)[kNameLength + 1]) noexcept
	{
		for (std::size_t i = 0; i < kNameLength; ++i)
			if (Upper(partName[kPartPrefixLength + i]) != name[i]) return false;
		return true;
	}

	constexpr int Next(int current, int count) noexcept
	{
		return (count > 0 && current >= 0 && current + 1 < count) ? current + 1 : 0;
	}

	// The one mounted weapon that uses this ordnance class, or -1 when none or
	// several do: a round cannot then be traced to a weapon.
	inline int SlotForOrdnance(const void* const (&ordnance)[WeaponControl::kSlotCount], const void* fired) noexcept
	{
		int found = -1;
		if (fired == nullptr) return found;
		for (int i = 0; i < WeaponControl::kSlotCount; ++i)
		{
			if (ordnance[i] != fired) continue;
			if (found >= 0) return -1;
			found = i;
		}
		return found;
	}

	// First node, parents before children and siblings in order, whose part
	// name matches: the same one the engine's own lookup would return.
	// Tree gives Name/Child/Sibling for a Node (a pointer type).
	template <class Node, class Tree>
	Node FindPart(const Tree& tree, Node node, const char (&name)[kNameLength + 1], int& budget, int depth = 0)
	{
		if (node == nullptr || depth > 32 || --budget < 0) return nullptr;
		if (PartMatches(tree.Name(node), name)) return node;
		for (Node child = tree.Child(node); child != nullptr; child = tree.Sibling(child))
		{
			if (Node hit = FindPart(tree, child, name, budget, depth + 1)) return hit;
			if (budget < 0) return nullptr;
		}
		return nullptr;
	}
}
