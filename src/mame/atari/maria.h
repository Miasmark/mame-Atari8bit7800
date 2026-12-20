// license:BSD-3-Clause
// copyright-holders:Dan Boris
#ifndef MAME_ATARI_MARIA_H
#define MAME_ATARI_MARIA_H

#pragma once


// ======================> atari_maria_device

class atari_maria_device :  public device_t, public device_video_interface, public device_memory_interface
{
public:
	// construction/destruction
	atari_maria_device(const machine_config &mconfig, const char *tag, device_t *owner, uint32_t clock = 0);

	template <typename T> void set_dmaspace_tag(T &&tag, int spacenum) { m_dmaspace.set_tag(std::forward<T>(tag), spacenum); }

	// MARIA's own view of the bus, "dma" (address space 0): when the driver gives it a map and
	// points the DMA at it (set_dmaspace_tag(*this, 0)), MARIA's fetches are its own memory
	// accesses -- a watchpoint or Lua tap on the CPU's space no longer sees them, and one on this
	// space sees only them
	static constexpr int AS_DMA = 0;

	auto dma_wait_callback() { return m_dma_wait_cb.bind(); }
	auto halt_callback() { return m_halt_cb.bind(); }
	auto dli_callback() { return m_dli_cb.bind(); }

	void line_reset();
	void vblank_edge(int lines);
	void startdma(int lines);
	void display_visible(int pixelx);

	// true while MARIA, not the CPU, is the one reading (when the DMA goes through the CPU's address space)
	bool in_dma_read() const { return m_in_dma_read; }
	// the CPU read (write: false) or wrote a colour register while the beam was at MARIA clock
	// `col` of the picture (0-319), in phase 2; the colour registers are $20-$3F but $24, $28 ... $3C
	static bool is_color_register(offs_t offset) { offset &= 0x1f; return (offset == 0) || (offset & 3); }
	void cram_access(int col, offs_t offset, bool write);

	// the CPU address range of a bankset cartridge (its ROM and RAM): display lists fetched from it
	// read as empty (see read_dl); they belong in console RAM
	void set_cart_ram_window(offs_t lo, offs_t hi) { m_cart_ram_lo = lo; m_cart_ram_hi = hi; m_dl_warned = false; }

	// a bankset SuperGame cartridge's window at $8000-$BFFF: the bank in it now (-1: none), and
	// MARIA's byte at an offset from $4000 in a given bank. Set by the driver; with them MARIA
	// checks that every line of a frame reads the window's bytes the frame's first bank holds
	// (check_window).
	void set_window_bank(std::function<int ()> bank, std::function<uint8_t (int, offs_t)> byte)
	{ m_window_bank = std::move(bank); m_window_byte = std::move(byte); }

	uint8_t read(offs_t offset);
	void write(offs_t offset, uint8_t data);

	uint32_t screen_update(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);

protected:
	// device-level overrides
	virtual void device_start() override ATTR_COLD;
	virtual space_config_vector memory_space_config() const override;
	virtual void device_reset() override ATTR_COLD;
	virtual void device_stop() override ATTR_COLD;

private:
	static constexpr uint32_t LINERAM_SIZE = 160;
	static constexpr int PICTURE_CLOCKS = 320;      // MARIA clocks in the picture, two a 160 pixel
	static constexpr int16_t DOT_NONE = -1;         // m_cram_dot: the line RAM's pixel
	static constexpr int16_t DOT_HOLD = -2;         // the previous clock's pixel again

	void set_cram_dot(int vpos, int col, int16_t dot);
	void show_cram_access(uint16_t *scanline, int col);

	void draw_scanline();
	bool is_holey(offs_t addr);
	int write_line_ram(offs_t addr, uint8_t offset, uint8_t pal);

	uint8_t read_byte(offs_t addr) const { m_in_dma_read = true; const uint8_t data = m_dmaspace->read_byte(addr); m_in_dma_read = false; return data; }
	uint8_t read_dl(offs_t addr);
	void check_window(offs_t addr, uint8_t data);
	void window_line_done();

	uint8_t m_maria_palette[32];
	std::unique_ptr<uint8_t []> m_line_ram[2];
	uint8_t m_active_buffer;
	bool m_write_mode;
	uint32_t m_dll;
	uint32_t m_dl;
	uint8_t m_holey;
	int32_t m_offset;
	uint8_t m_vblank;
	bool m_dmaon;
	uint16_t m_dpp;
	bool m_wsync;
	bool m_color_kill;
	bool m_cwidth;
	bool m_bcntl;
	bool m_kangaroo;
	uint8_t m_rm;
	bool m_dli;
	int16_t m_cram_dot[PICTURE_CLOCKS];   // this line's colour register accesses (DOT_*, or a colour)
	int m_shown = 0;                      // the line's pixels the display has put out
	uint32_t m_charbase;
	bitmap_ind16 m_bitmap;

	mutable bool m_in_dma_read = false;
	address_space_config m_dma_config;
	offs_t m_cart_ram_lo = 1;
	offs_t m_cart_ram_hi = 0;      // an empty window until the driver sets one
	bool m_dl_warned = false;

	// the window check (check_window)
	std::function<int ()> m_window_bank;
	std::function<uint8_t (int, offs_t)> m_window_byte;
	int m_frame_bank = -1;          // the bank in when the frame first read the window
	int m_dma_line = 0;             // the raster the line being fetched is shown on
	bool m_line_mixed = false;      // this line read a byte the frame's first bank holds otherwise
	offs_t m_mixed_addr = 0;        // the first such byte: its address, bank, and both values
	int m_mixed_bank = 0;
	uint8_t m_mixed_data = 0;
	uint8_t m_mixed_ref = 0;
	bool m_frame_mixed = false;
	uint64_t m_mixed_lines = 0;
	uint64_t m_mixed_frames = 0;
	uint64_t m_first_mixed_frame = 0;
	int m_mixed_reports = 0;

	required_address_space m_dmaspace;

	devcb_write64 m_dma_wait_cb;
	devcb_write_line m_halt_cb;
	devcb_write_line m_dli_cb;
};


// device type definition
DECLARE_DEVICE_TYPE(ATARI_MARIA, atari_maria_device)

#endif // MAME_ATARI_MARIA_H
