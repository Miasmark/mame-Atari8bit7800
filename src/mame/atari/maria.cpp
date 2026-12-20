// license:BSD-3-Clause
// copyright-holders:Dan Boris, Fabio Priuli, Mike Saarna, Robert Tuccitto
/***************************************************************************

  Atari MARIA video emulation


  - some history:
    2014-12-01 Mike Saarna, Robert Tuccitto Implemented "colorburst kill" bit
                of the MARIA CTRL register.
    2014-10-05 Mike Saarna, Robert Tuccitto Last Line DMA value corrected
                to 6. GCC and Atari docs both show a difference between
                Other Line and Last Line as +6 at the lowest part of the
                range.
                Blank scanlines are drawn when DMA is off, like real
                hardware.
                If MARIA hits the DMA limit, the CPU doesn't run until
                the next scanline.

    2014-09-03 Mike Saarna, Robert Tuccitto reorganized DMA penalties to
                support new rendering timeout code.

    2014-08-29 Mike Saarna Timeout rendering added.

    2014-08-26 Fabio Priuli Converted to device

    2014-05-06 Mike Saarna Added interrupts to DMA cycle eating. Updates to
                LL, OL, and spin accounting for HALT behavior.

    2014-03-24 Mike Saarna Fixed DMA regarding startup, shutdown and
                            cycle stealing.

    2013-05-08 huygens rewrite to emulate line ram buffers (mostly fixes Kung-Fu Master
                            Started DMA cycle stealing implementation

    2003-06-23 ericball Kangaroo mode & 320 mode & other stuff

    2002-05-14 kubecj vblank dma stop fix

    2002-05-13 kubecj   fixed 320C mode (displayed 2 pixels instead of one!)
                            noticed that Jinks uses 0x02-320D mode
                            implemented the mode - completely unsure if good!
                            implemented some Maria CTRL variables

    2002-05-12 kubecj added cases for 0x01-160A, 0x05-160B as stated by docs

***************************************************************************/

#include "emu.h"
#include "maria.h"
#include "screen.h"

#define DMALIMIT 430

#define LOG_UNK   (1 << 1)
#define LOG_VIDEO (1 << 2)
#define LOG_CTRL  (1 << 3)

#define VERBOSE (0)

#include "logmacro.h"

#define LOGUNK(...)    LOGMASKED(LOG_UNK,   __VA_ARGS__)
#define LOGVIDEO(...)  LOGMASKED(LOG_VIDEO, __VA_ARGS__)
#define LOGCTRL(...)   LOGMASKED(LOG_CTRL,  __VA_ARGS__)


DEFINE_DEVICE_TYPE(ATARI_MARIA, atari_maria_device, "atari_maria", "Atari MARIA")

atari_maria_device::atari_maria_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock)
	: device_t(mconfig, ATARI_MARIA, tag, owner, clock)
	, device_video_interface(mconfig, *this)
	, device_memory_interface(mconfig, *this)
	, m_maria_palette{0}
	, m_line_ram{0}
	, m_active_buffer(0)
	, m_write_mode(false)
	, m_dll(0)
	, m_dl(0)
	, m_holey(0)
	, m_offset(0)
	, m_vblank(0)
	, m_dmaon(false)
	, m_dpp(0)
	, m_wsync(false)
	, m_color_kill(false)
	, m_cwidth(false)
	, m_bcntl(false)
	, m_kangaroo(false)
	, m_rm(0)
	, m_dli(false)
	, m_charbase(0)
	, m_dma_config("dma", ENDIANNESS_LITTLE, 8, 16, 0)
	, m_dmaspace(*this, finder_base::DUMMY_TAG, -1, 8)
	, m_dma_wait_cb(*this)
	, m_halt_cb(*this)
	, m_dli_cb(*this)
{
}


device_memory_interface::space_config_vector atari_maria_device::memory_space_config() const
{
	return space_config_vector { std::make_pair(AS_DMA, &m_dma_config) };
}

void atari_maria_device::device_start()
{
	screen().register_screen_bitmap(m_bitmap);

	for (int i = 0; i < 2; i++)
	{
		m_line_ram[i] = make_unique_clear<uint8_t []>(LINERAM_SIZE);

		save_pointer(NAME(m_line_ram[i]), LINERAM_SIZE, i);
	}

	save_item(NAME(m_maria_palette));
	save_item(NAME(m_active_buffer));
	save_item(NAME(m_write_mode));
	save_item(NAME(m_dll));
	save_item(NAME(m_dl));
	save_item(NAME(m_holey));
	save_item(NAME(m_offset));
	save_item(NAME(m_vblank));
	save_item(NAME(m_dmaon));
	save_item(NAME(m_dpp));
	save_item(NAME(m_wsync));
	save_item(NAME(m_color_kill));
	save_item(NAME(m_cwidth));
	save_item(NAME(m_bcntl));
	save_item(NAME(m_kangaroo));
	save_item(NAME(m_rm));
	save_item(NAME(m_dli));
	save_item(NAME(m_cram_dot));
	save_item(NAME(m_shown));
	save_item(NAME(m_charbase));
}

void atari_maria_device::device_reset()
{
	for (auto & elem : m_maria_palette)
		elem = 0;

	for (auto & elem : m_line_ram)
		for (int j = 0; j < LINERAM_SIZE; j++)
			elem[j] = 0;

	m_active_buffer = 0;

	m_write_mode = false;
	m_dmaon = false;
	m_vblank = 0x80;
	m_dll = 0;
	m_wsync = false;

	m_color_kill = false;
	m_cwidth = false;
	m_bcntl = false;
	m_kangaroo = false;
	m_rm = 0;

	m_dl = 0;
	m_holey = 0;
	m_offset = 0;
	m_dpp = 0;
	m_dli = false;
	std::fill(std::begin(m_cram_dot), std::end(m_cram_dot), DOT_NONE);
	m_shown = 0;
	m_charbase = 0;
}

/***************************************************************************

  Stop the video hardware emulation.

***************************************************************************/

bool atari_maria_device::is_holey(offs_t addr)
{
	if ((BIT(m_holey, 1) && ((addr & 0x9000) == 0x9000)) || (BIT(m_holey, 0) && ((addr & 0x8800) == 0x8800)))
		return true;
	return false;
}

int atari_maria_device::write_line_ram(offs_t addr, uint8_t offset, uint8_t pal)
{
	uint8_t c;

	const uint8_t data = read_byte(addr);
	check_window(addr, data);
	pal <<= 2;

	if (m_write_mode)
	{
		c = (pal & 0x10) | (data & 0x0c) | (data >> 6); // P2 D3 D2 D7 D6
		if (((c & 3) || m_kangaroo) && (offset < LINERAM_SIZE))
			m_line_ram[m_active_buffer][offset] = c;
		offset++;

		c = (pal & 0x10) | ((data & 0x03) << 2) | ((data & 0x30) >> 4); // P2 D1 D0 D5 D4
		if (((c & 3) || m_kangaroo) && (offset < LINERAM_SIZE))
			m_line_ram[m_active_buffer][offset] = c;
	}
	else
	{
		for (int i = 0; i < 4; i++, offset++)
		{
			c = pal | ((data >> (6 - 2 * i)) & 0x03);
			if (((c & 3) || m_kangaroo) && (offset < LINERAM_SIZE))
				m_line_ram[m_active_buffer][offset] = c;
		}
	}
	return m_write_mode ? 2 : 4;
}


void atari_maria_device::draw_scanline()
{
	int cells = 0;

	// the working buffer starts each line clear, DMA on or off (the a7800 fork's way: the line is
	// shown from the other buffer, pixel by pixel, while this one is filled)
	for (int i = 0; i < LINERAM_SIZE; i++)
		m_line_ram[m_active_buffer][i] = 0;

	if (m_dmaon)
	{
		// All lines in a zone have the same initial DMA startup time. We'll adjust
		// cycles for the special last zone line later, as those penalties happen after
		// MARIA is done rendering, or after its hit the maximum rendering time.
		uint64_t maria_cycles = 16;

		/* Process this DLL entry */
		uint16_t dl = m_dl;

		/* DMA */
		/* Step through DL's while we're within maximum rendering time. The a7800 fork measured
		   430 (it was 426: scanline length 454 less the DMA start). */

		uint16_t graph_adr, data_addr;
		int width;
		uint8_t hpos, pal;
		bool ind;
		while (((read_dl(dl + 1) & 0x5f) != 0) && (maria_cycles < DMALIMIT))
		{
			/* Extended header */
			if (!(read_dl(dl + 1) & 0x1f)) // bit 4 also needs to set?
			{
				graph_adr = (read_dl(dl + 2) << 8) | read_dl(dl);
				width = ((read_dl(dl + 3) ^ 0xff) & 0x1f) + 1;
				hpos = read_dl(dl + 4);
				pal = read_dl(dl + 3) >> 5;
				m_write_mode = BIT(read_dl(dl + 1), 7);
				ind = BIT(read_dl(dl + 1), 5);
				dl += 5;
				maria_cycles += 10;
			}
			/* Normal header */
			else
			{
				graph_adr = (read_dl(dl + 2) << 8) | read_dl(dl);
				width = ((read_dl(dl + 1) ^ 0xff) & 0x1f) + 1;
				hpos = read_dl(dl + 3);
				pal = read_dl(dl + 1) >> 5;
				ind = false;
				dl += 4;
				maria_cycles += 8;
			}

			/*LOGVIDEO("%x DL: ADR=%x  width=%x  hpos=%x  pal=%x  mode=%x  ind=%x\n", screen().vpos(), graph_adr, width, hpos, pal, m_write_mode, ind);*/

			// graphics in a DMA hole cost MARIA a fixed amount per object, the header aside: 3
			// cycles for a direct object, 6 for single-wide characters and 9 for double-wide ones
			// (7800 Software Guide, Appendix 3, as of 2026-10; it was 3 for every kind)
			bool dma_hole_known = false;

			for (int x = 0; x < width; x++)
			{
				if (maria_cycles >= DMALIMIT) // ensure we haven't overrun the maximum render time
					break;

				/* Do indirect mode */
				if (ind)
				{
					const uint8_t c = read_byte(graph_adr + x) & 0xff;
					check_window(graph_adr + x, c);
					data_addr = (m_charbase | c) + (m_offset << 8);
					if (is_holey(data_addr))
					{
						if (!dma_hole_known)
							maria_cycles += m_cwidth ? 9 : 6;
						dma_hole_known = true;
						continue;
					}

					maria_cycles += 3;
					if (m_cwidth) // two data bytes per map byte
					{
						cells = write_line_ram(data_addr, hpos, pal);
						hpos += cells;
						cells = write_line_ram(data_addr + 1, hpos, pal);
						hpos += cells;
						maria_cycles += 6;
					}
					else
					{
						cells = write_line_ram(data_addr, hpos, pal);
						hpos += cells;
						maria_cycles += 3;
					}
				}
				else // direct mode
				{
					data_addr = graph_adr + x + (m_offset << 8);
					if (is_holey(data_addr))
					{
						if (!dma_hole_known)
							maria_cycles += 3;
						dma_hole_known = true;
						continue;
					}
					cells = write_line_ram(data_addr, hpos, pal);
					hpos += cells;
					maria_cycles += 3;
				}
			}
		}

		// Last Line post-render DMA cycle penalties... A display list interrupt costs no DMA time
		// (7800 Software Guide, Appendix 3, as of 2026-10: measured on hardware, frames with a
		// DLI on every zone take as many CPU cycles as without; the a7800 fork charged 17)
		if (m_offset == 0)
			maria_cycles += 8; // extra shutdown time (the fork measured 8; it was 6)

		// If MARIA used up all of her DMA time, the CPU stays halted for 107 cycles from the start
		// of DMA, 108 on a zone's last line (measured on a 7800, with graphics over the limit on
		// all 192 lines of a frame, and fitted in the Pocket core: its DMA cut off at column 410
		// of 454; it was until the next line started)
		if (maria_cycles >= DMALIMIT)
			maria_cycles = (m_offset == 0) ? DMALIMIT + 2 : DMALIMIT - 2;

		// Spin the CPU for Maria DMA, if it's not already spinning for WSYNC.
		// MARIA generates the 6502 clock by dividing its own clock by 4. It needs to HALT and unHALT
		// the 6502 on ths same clock phase, so MARIA will wait until its clock divides evenly by 4.
		// To spin until an even divisor, we just round-up any would-be truncations by adding 3.
		if (!m_wsync)
			m_dma_wait_cb(maria_cycles);
	}
}


// The line MARIA drew last is shown one pixel at a time (the driver calls this every half CPU
// cycle across the visible part of the line), so a register write in the middle of a scanline
// shows up in the middle of it.
void atari_maria_device::display_visible(int pixelx)
{
	uint16_t *const scanline = &m_bitmap.pix(screen().vpos());

	const uint8_t standby_buffer = m_active_buffer ^ 1; // the line drawn on the previous DMA

	uint8_t d, pixel_cell;
	switch (m_rm)
	{
		case 0x00:  /* 160A, 160B */
		case 0x01:  /* 160A, 160B */
			pixel_cell = m_line_ram[standby_buffer][pixelx];
			scanline[2 * pixelx] = m_maria_palette[pixel_cell];
			scanline[2 * pixelx + 1] = m_maria_palette[pixel_cell];
			break;

		case 0x02: /* 320B, 320D */
			pixel_cell = m_line_ram[standby_buffer][pixelx];
			d = (pixel_cell & 0x10) | (pixel_cell & 0x02) | ((pixel_cell >> 3) & 1); // b4 0 0 b1 b3
			scanline[2 * pixelx] = m_maria_palette[d];
			d = (pixel_cell & 0x10) | ((pixel_cell << 1) & 0x02) | ((pixel_cell >> 2) & 1); // b4 0 0 b0 b2
			scanline[2 * pixelx + 1] = m_maria_palette[d];
			break;

		case 0x03:  /* 320A, 320C */
			pixel_cell = m_line_ram[standby_buffer][pixelx];
			d = (pixel_cell & 0x1c) | (pixel_cell & 0x02); // b4 b3 b2 b1 0
			scanline[2 * pixelx] = m_maria_palette[d];
			d = (pixel_cell & 0x1c) | ((pixel_cell << 1) & 0x02); // b4 b3 b2 b0 0
			scanline[2 * pixelx + 1] = m_maria_palette[d];
			break;
	}

	show_cram_access(scanline, 2 * pixelx);
	show_cram_access(scanline, 2 * pixelx + 1);

	if (m_color_kill) //remove color if there's no colorburst signal
	{
		scanline[2 * pixelx] &= 0x0f;
		scanline[2 * pixelx + 1] &= 0x0f;
	}
	m_shown = pixelx + 1;
}


// MARIA's colour RAM has one port, shared by the pixel output and the CPU: while the CPU reads a
// colour register in a visible line, the register's address replaces the pixel's for phase 2 (2
// MARIA clocks), so its colour goes out at the beam; a write's last phase-2 clock reads nothing,
// and the previous pixel repeats. Dummy reads count as reads. (From the schematics, Eagle's MARIA
// summary; a console drew the Pocket core's cram_test.a78 that way, 2026-11. A border in the
// border colour would show the reads too; MAME shows no border. MARIA's own DMA reads of its
// registers smear the same way on a console, which is not modelled.)
void atari_maria_device::cram_access(int col, offs_t offset, bool write)
{
	if (m_vblank || col < -1 || col >= PICTURE_CLOCKS)
		return;
	const int vpos = screen().vpos();
	if (write)
		set_cram_dot(vpos, col + 1, DOT_HOLD);
	else
	{
		const uint8_t color = m_maria_palette[offset & 0x1f];
		set_cram_dot(vpos, col, color);
		set_cram_dot(vpos, col + 1, color);
	}
}


void atari_maria_device::set_cram_dot(int vpos, int col, int16_t dot)
{
	if (col < 0 || col >= PICTURE_CLOCKS)
		return;
	m_cram_dot[col] = dot;
	if (col / 2 < m_shown) // that pixel is out already (the CPU runs ahead of the display)
	{
		uint16_t *const scanline = &m_bitmap.pix(vpos);
		show_cram_access(scanline, col);
		if (m_color_kill)
			scanline[col] &= 0x0f;
	}
}


// The window check, for bankset SuperGame carts. The CPU and MARIA share one bank register, so a
// switch while a frame is being drawn changes the graphics MARIA reads from $8000-$BFFF for the
// lines after it. That is harmless where every bank switched in holds the same bytes there (a
// game's per-bank copies) and a bug where they differ. So this compares every window byte MARIA
// reads with the byte the frame's first bank (the one in at the frame's first window read) holds at
// that address, and counts the lines where one differs. The first few are reported as they happen,
// and the totals when the machine stops. A frame split on purpose between two banks' graphics
// (switched under an empty zone) is counted too: the check can't know it was meant.
void atari_maria_device::check_window(offs_t addr, uint8_t data)
{
	if (!m_window_bank || addr < 0x8000 || addr > 0xbfff || machine().side_effects_disabled())
		return;
	const int bank = m_window_bank();
	if (bank < 0)
		return;
	if (m_frame_bank < 0)
	{
		m_frame_bank = bank;
		return;
	}
	if (bank == m_frame_bank || m_line_mixed)
		return;
	const uint8_t ref = m_window_byte(m_frame_bank, addr - 0x4000);
	if (ref == data)
		return;
	m_line_mixed = true;
	m_mixed_addr = addr;
	m_mixed_bank = bank;
	m_mixed_data = data;
	m_mixed_ref = ref;
}

void atari_maria_device::window_line_done()
{
	if (!m_line_mixed)
		return;
	m_line_mixed = false;
	m_mixed_lines++;
	if (!m_frame_mixed)
	{
		m_frame_mixed = true;
		if (!m_mixed_frames)
			m_first_mixed_frame = screen().frame_number();
		m_mixed_frames++;
	}
	if (m_mixed_reports < 8)
	{
		osd_printf_warning("bankset window: frame %d line %d read bank %d's $%04X = $%02X, but the frame began in bank %d, which holds $%02X there\n",
				int(screen().frame_number()), m_dma_line, m_mixed_bank, m_mixed_addr, m_mixed_data, m_frame_bank, m_mixed_ref);
		if (++m_mixed_reports == 8)
			osd_printf_warning("bankset window: no more reported line by line; the totals come when the machine stops\n");
	}
}

void atari_maria_device::device_stop()
{
	if (m_mixed_lines)
		osd_printf_warning("bankset window: %d lines in %d frames read window bytes other than the frame's first bank holds (the first in frame %d)\n",
				int(m_mixed_lines), int(m_mixed_frames), int(m_first_mixed_frame));
}


void atari_maria_device::show_cram_access(uint16_t *scanline, int col)
{
	const int16_t dot = m_cram_dot[col];
	if (dot == DOT_HOLD)
	{
		if (col > 0)
			scanline[col] = scanline[col - 1];
	}
	else if (dot >= 0)
		scanline[col] = dot;
}


// A display list and the display list list are read through here. On a bankset cartridge they must
// live in console RAM, not in the cartridge's ROM or RAM ("Your DL must be stored in console ram,
// rather than bankset cart ram", 7800.8bitdev.org, Bankset Bankswitching): MARIA does not get them
// from there. Such a fetch reads 0, which ends the list, and says so once. (Enabling DMA in the
// middle of a frame makes MARIA read a list from the stale pointer it held, in zero page: that can
// trip this once, at start-up; games switch DMA on in vertical blank.)
uint8_t atari_maria_device::read_dl(offs_t addr)
{
	if (addr >= m_cart_ram_lo && addr <= m_cart_ram_hi)
	{
		if (!m_dl_warned)
		{
			osd_printf_warning("MARIA fetched a display list from bankset cartridge space ($%04X): unsupported, "
					"display lists must be in console RAM\n", addr);
			m_dl_warned = true;
		}
		return 0;
	}
	return read_byte(addr);
}


// A line starts at MARIA's line reset (column 412 of 454 in the Pocket core's counting, which
// follows the schematics): the line RAM buffers swap and WSYNC lets the CPU go. The driver then
// calls vblank_edge 42 clocks later (column 0), and startdma for the line's DMA at the start of
// horizontal blank (column 440).
void atari_maria_device::line_reset()
{
	if (m_wsync)
	{
		m_halt_cb(CLEAR_LINE);
		m_wsync = false;
	}
	std::fill(std::begin(m_cram_dot), std::end(m_cram_dot), DOT_NONE);
	m_shown = 0;
}


// Column 0: MSTAT's vblank bit clears on the frame's line 16 and sets on line 258 (308 on PAL), and
// at the end of vblank MARIA fetches the frame's first zone, 16 clocks of DMA. (The Pocket core's
// mstat_test.a78 and dma_diff.a78 read the same here as on a 7800 and the core: the bit changes 42
// clocks after WSYNC lets go, and the first line's DMA comes a line after the zone fetch.)
void atari_maria_device::vblank_edge(int lines)
{
	const int frame_scanline = screen().vpos() % (lines + 1);
	if (frame_scanline == (lines - 5))
		m_vblank = 0x80;

	if (frame_scanline != 16)
		return;

	m_vblank = 0x00;
	m_frame_bank = -1;
	m_frame_mixed = false;
	if (m_dmaon)
	{
		m_dll = m_dpp; // currently only handle changes to dll during vblank
		m_dl = (read_dl(m_dll + 1) << 8) | read_dl(m_dll + 2);
		const uint8_t header = read_dl(m_dll);
		m_offset = header & 0x0f;
		m_holey = (header & 0x60) >> 5;
		m_dli = BIT(header, 7);
		if (!m_wsync)
			m_dma_wait_cb(16);
		if (m_dli)
		{
			m_dli_cb(ASSERT_LINE);
			m_dli = false;
		}
	}
}


void atari_maria_device::startdma(int lines)
{
	const int maria_scanline = screen().vpos();
	const int frame_scanline = maria_scanline % (lines + 1);

	m_active_buffer ^= 1; // switch the working buffer at the start of DMA

	// lines 17-258 (17-308 on PAL), the line after the first zone fetch to the line that starts
	// vblank: the last DMA is for vblank's first line, which is not shown (it was 16-257, a line
	// early against MSTAT and the zone fetch)
	const bool dma_line = (frame_scanline > 16) && (frame_scanline <= (lines - 5));
	if (dma_line)
	{
		m_dma_line = frame_scanline + 1;    // the line built now is shown on the next raster
		draw_scanline();
		window_line_done();
	}

	// on to the zone's next line, or the next zone, after every line drawn, the first included: a
	// zone is as many lines as its offset says (the first zone had its first line drawn twice,
	// one line more of DMA a frame than a 7800 measured)
	if (dma_line && m_dmaon)
	{
		if (m_offset == 0)
		{
			m_dll += 3;
			m_dl = (read_dl(m_dll + 1) << 8) | read_dl(m_dll + 2);
			const uint8_t header = read_dl(m_dll);
			m_offset = header & 0x0f;
			m_holey = (header & 0x60) >> 5;
			if (BIT(header, 4))
				LOGVIDEO("dll bit 4 set!\n");
			m_dli = BIT(header, 7);
		}
		else
		{
			m_offset--;
		}
	}

	if (m_dli)
	{
		m_dli_cb(ASSERT_LINE);
		m_dli = false;
	}
}

/***************************************************************************

  Refresh the video screen

***************************************************************************/

/* This routine is called at the start of vblank to refresh the screen */
uint32_t atari_maria_device::screen_update(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	copybitmap(bitmap, m_bitmap, 0, 0, 0, 0, cliprect);
	return 0;
}


uint8_t atari_maria_device::read(offs_t offset)
{
	switch (offset)
	{
		case 0x08:
			return m_vblank;

		default:
			if (!machine().side_effects_disabled())
				LOGUNK("%s: undefined MARIA read %x\n", machine().describe_context(), offset);
			return 0x00; // don't know if this should be 0x00 or 0xff
	}
}

void atari_maria_device::write(offs_t offset, uint8_t data)
{
	if ((offset & 3) != 0)
		m_maria_palette[offset] = data;

	switch (offset)
	{
		case 0x00:
			// all color ram addresses with 00 for their least significant bits point to the background color
			for (int i = 0; i < 8; i++)
				m_maria_palette[4 * i] = data;
			break;
		case 0x04:
			m_halt_cb(ASSERT_LINE);
			m_wsync = true;
			break;
		case 0x0c: // DPPH
			m_dpp = (m_dpp & 0x00ff) | (data << 8);
			break;
		case 0x10: // DPPL
			m_dpp = (m_dpp & 0xff00) | data;
			break;
		case 0x14:
			m_charbase = (data << 8);
			break;
		case 0x1c:
			/*LOGCTRL("MARIA CTRL=%x\n",data);*/
			m_color_kill = BIT(data, 7);
			switch ((data >> 5) & 3)
			{
				case 0x00:
				case 0x01:
					LOGUNK("%s: dma test mode, do not use.\n", machine().describe_context());
					break;

				case 0x02:
					m_dmaon = true;
					break;

				case 0x03:
					m_dmaon = false;
					break;
			}
			m_cwidth = BIT(data, 4);
			m_bcntl = BIT(data, 3); // Currently unimplemented as we don't display the border
			m_kangaroo = BIT(data, 2);
			m_rm = data & 0x03;

			/*LOGCTRL( "MARIA CTRL: CK:%d DMA:%d CW:%d BC:%d KM:%d RM:%d\n",
			        m_color_kill ? 1 : 0,
			        (data & 0x60) >> 5,
			        m_cwidth ? 1 : 0,
			        m_bcntl ? 1 : 0,
			        m_kangaroo ? 1 : 0,
			        m_rm);*/

			break;
	}
}
