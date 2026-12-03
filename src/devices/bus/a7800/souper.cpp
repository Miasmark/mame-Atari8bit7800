// license:BSD-3-Clause
// copyright-holders:Osman Celimli
/***************************************************************************

 Atari 7800 cart with the Souper mapper ("Memory Bastard"), A78 cart type
 bit 12 ($1000): Rikki & Vikki

 Ported from souper.v, Version 1.0, March 30th, 2015, Copyright (C) 2015
 Osman Celimli, which is provided 'as-is' under the zlib licence (this is an
 altered version: a C++ model of that mapper, not the original source), as
 MiSTer's and the openFPGA cores carry it.

 512K of ROM, 32K of RAM, and MARIA's fetches rerouted for more graphics:

   $4000-$7FFF  16K of RAM; with bit 2 of $8003 set, $4000-$5FFF fixed and
                $6000-$6FFF, $7000-$7FFF 4K banks ($8004, $8005)
   $8000-$BFFF  a 16K ROM bank ($8000)
   $C000-$FFFF  the last 16K of the ROM

 Registers, written at $8000-$FFFF and repeating every 8 bytes:

   $8000  ROM bank, %xxxBBBBB          $8004  RAM bank at $6000, %xxxxxBBB
   $8001  character window A, %BBBBBBBS $8005  RAM bank at $7000, %xxxxxBBB
   $8002  character window B, %BBBBBBBS $8007  audio command (see below)
   $8003  mode, %xxxxxECS

 With S (bit 0) set, MARIA's fetches from $4000-$7FFF and $C000-$FFFF go to
 the RAM and those from $8000-$BFFF to the ROM. With C (bit 1) as well, her
 fetches from $8000-$9FFF go to the last bank, and those from $A000-$BFFF
 (A12 ignored) to two 2K character windows anywhere in the ROM, picked by
 A7: ROM address %BBBBBBB HHHH S LLLLLLL, with BBBBBBB and S from $8001 (A7
 clear) or $8002 (A7 set), HHHH = A11-A8 and LLLLLLL = A6-A0. The 6502 sees
 none of that.

 $8007 hands a byte to the cartridge's audio processor, the BupChip, and
 inverts its request line; a game writes each command twice, so that the
 line gives one whole pulse. The BupChip itself (an ARM microcontroller with
 the game's music in its flash) is not emulated: the commands are logged.

***************************************************************************/

#include "emu.h"
#include "souper.h"

#define LOG_AUDIO (1U << 1)

#define VERBOSE (0)
#include "logmacro.h"


DEFINE_DEVICE_TYPE(A78_ROM_SOUPER, a78_souper_device, "a78_souper", "Atari 7800 Souper Cart")


a78_souper_device::a78_souper_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: a78_rom_device(mconfig, A78_ROM_SOUPER, tag, owner, clock)
	, m_aud_data(0), m_aud_req(true), m_aud_phase(false)
{
}

void a78_souper_device::device_start()
{
	save_item(NAME(m_map.bank));
	save_item(NAME(m_map.chr_a));
	save_item(NAME(m_map.chr_b));
	save_item(NAME(m_map.soup));
	save_item(NAME(m_map.chr));
	save_item(NAME(m_map.ex));
	save_item(NAME(m_map.ex_v));
	save_item(NAME(m_map.ex_d));
	save_item(NAME(m_aud_data));
	save_item(NAME(m_aud_req));
	save_item(NAME(m_aud_phase));
}

void a78_souper_device::device_reset()
{
	m_map.reset();
	m_aud_data = 0;
	m_aud_req = true;
	m_aud_phase = false;
}

// the mapper drives A7-A18 of a 512K ROM; a smaller one sees them wrap
uint32_t a78_souper_device::rom_wrap(uint32_t index) const
{
	if (!(m_rom_size & (m_rom_size - 1)))
		return index & (m_rom_size - 1);
	return index % m_rom_size;
}

// MARIA's reads come here too, with m_dmaactive set: those the mapper reroutes
uint8_t a78_souper_device::read_40xx(offs_t offset)
{
	uint16_t const addr = offset + 0x4000;
	bool const maria = m_dmaactive;
	if (m_map.is_ram(addr, maria))
		return m_ram[m_map.ram_index(addr) & 0x7fff];
	return m_rom[rom_wrap(m_map.rom_index(addr, maria))];
}

void a78_souper_device::write_40xx(offs_t offset, uint8_t data)
{
	uint16_t const addr = offset + 0x4000;
	if (addr < 0x8000)
	{
		m_ram[m_map.ram_index(addr) & 0x7fff] = data;
		return;
	}

	m_map.write(addr, data);
	if ((addr & 7) == 7)
	{
		// each write inverts the request line; the second of a pair completes the command
		m_aud_data = data;
		m_aud_req = !m_aud_req;
		m_aud_phase = !m_aud_phase;
		if (!m_aud_phase)
			LOGMASKED(LOG_AUDIO, "BupChip command $%02X (the BupChip is not emulated)\n", data);
	}
}
