// license:BSD-3-Clause
// copyright-holders:Osman Celimli
/***************************************************************************

    The Souper mapper's registers and address decoding (see souper.cpp),
    apart from MAME so that it can be checked against souper.v

***************************************************************************/

#ifndef MAME_BUS_A7800_SOUPER_MAP_H
#define MAME_BUS_A7800_SOUPER_MAP_H

#pragma once

#include <cstdint>

struct a78_souper_map
{
	uint8_t bank = 0;       // $8000: the 16K ROM bank at $8000-$BFFF
	uint8_t chr_a = 0;      // $8001, $8002: the two character windows MARIA sees at $A000-$BFFF
	uint8_t chr_b = 0;
	bool soup = false;      // $8003 bit 0: MARIA's fetches are rerouted
	bool chr = false;       // $8003 bit 1: ... through the character windows
	bool ex = false;        // $8003 bit 2: the RAM's upper 8K banked
	uint8_t ex_v = 0;       // $8004, $8005: the 4K RAM banks at $6000 and $7000
	uint8_t ex_d = 0;

	void reset() { *this = a78_souper_map(); }

	// a write to $8000-$FFFF (repeating every 8 bytes; $8006 and $8007 are not mapping registers)
	void write(uint16_t addr, uint8_t data)
	{
		switch (addr & 7)
		{
		case 0: bank = data & 0x1f; break;
		case 1: chr_a = data; break;
		case 2: chr_b = data; break;
		case 3: soup = data & 1; chr = (data >> 1) & 1; ex = (data >> 2) & 1; break;
		case 4: ex_v = data & 7; break;
		case 5: ex_d = data & 7; break;
		default: break;
		}
	}

	// does a read of addr ($4000-$FFFF) go to the RAM? MARIA, rerouted, sees RAM at $4000-$7FFF and $C000-$FFFF
	bool is_ram(uint16_t addr, bool maria) const
	{
		return (maria && soup) ? ((addr >> 14) & 1) : (addr >= 0x4000 && addr < 0x8000);
	}

	// the RAM address (32K): the lower 8K fixed, the upper 8K in 4K banks when banking is on
	uint32_t ram_index(uint16_t addr) const
	{
		if (ex && (addr & 0x2000))
			return (uint32_t((addr & 0x1000) ? ex_d : ex_v) << 12) | (addr & 0x0fff);
		return addr & 0x3fff;
	}

	// the ROM address (512K)
	uint32_t rom_index(uint16_t addr, bool maria) const
	{
		if (maria && chr)
		{
			if (addr & 0x2000)
			{
				uint8_t const sel = (addr & 0x80) ? chr_b : chr_a;
				return (uint32_t(sel >> 1) << 12) | (addr & 0x0f00) | ((sel & 1) << 7) | (addr & 0x7f);
			}
			return 0x7c000 | (addr & 0x3fff);     // the last bank
		}
		if (addr & 0x4000)
			return 0x7c000 | (addr & 0x3fff);     // $C000-$FFFF: the last 16K
		return (uint32_t(bank) << 14) | (addr & 0x3fff);
	}
};

#endif // MAME_BUS_A7800_SOUPER_MAP_H
