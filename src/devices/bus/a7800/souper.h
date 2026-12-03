// license:BSD-3-Clause
// copyright-holders:Osman Celimli
#ifndef MAME_BUS_A7800_SOUPER_H
#define MAME_BUS_A7800_SOUPER_H

#pragma once

#include "rom.h"
#include "souper_map.h"


// ======================> a78_souper_device

class a78_souper_device : public a78_rom_device
{
public:
	a78_souper_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock);

	virtual uint8_t read_40xx(offs_t offset) override;
	virtual void write_40xx(offs_t offset, uint8_t data) override;

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	uint32_t rom_wrap(uint32_t index) const;

	a78_souper_map m_map;
	uint8_t m_aud_data;     // $8007: the audio command port
	bool m_aud_req;
	bool m_aud_phase;
};


DECLARE_DEVICE_TYPE(A78_ROM_SOUPER, a78_souper_device)

#endif // MAME_BUS_A7800_SOUPER_H
