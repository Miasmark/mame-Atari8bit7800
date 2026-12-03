// license:BSD-3-Clause
// copyright-holders:Jason Rowe
/***************************************************************************

    The AstroCart math unit, at $0420-$043F on carts whose A78 header has
    "ACM" in bytes 59-61

    A C++ port of astromath.v from the AstroCart branch of MiSTer's Atari 7800
    core (jasonfrowe/Atari7800_MiSTer_AstroCart, branch astromath, version 2
    of the unit), which carries this notice:

        SPDX-License-Identifier: MIT
        Copyright (c) 2026 Jason Rowe

        Permission is hereby granted, free of charge, to any person
        obtaining a copy of this software and associated documentation
        files (the "Software"), to deal in the Software without
        restriction, including without limitation the rights to use,
        copy, modify, merge, publish, distribute, sublicense, and/or sell
        copies of the Software, and to permit persons to whom the
        Software is furnished to do so, subject to the following
        conditions: The above copyright notice and this permission notice
        shall be included in all copies or substantial portions of the
        Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF
        ANY KIND.

    Registers (offset from $0420):

      $00-$05  write: X, Y, T (16 bits each, low byte first): the trig block
      $00-$07  read:  X and Y turned by T (T: 65536 = a full turn), and the
                      angle and length of (X, Y)
      $0F      read:  $A2, the unit's version
      $10-$13  write: A, B (16 bits); read: the product A x B (32 bits)
      $14-$17  write: N (32 bits); read: the quotient N / D (32 bits)
      $18-$19  write: D (16 bits); read: the remainder
      $1A-$1B  read:  the square root of N (unsigned)
      $1A      write: bit 0 = signed (A, B, N, D are two's complement)
      $1B      write: 1 clear the accumulator, 2 add the product to it,
                      3 subtract the product, 4 copy it into N
      $1C      read:  the signed bit
      $1D      read:  1 when D is 0 (the quotient reads $FFFFFFFF and the
                      remainder N's low 16 bits)
      $1E      write: shift a seed byte into the random generator;
                      read: the generator's next byte, and step it (xorshift32)
      $1F      read:  $A1

    The hardware recomputes whatever a write changes, and its answers are
    ready long before the 6502 can read them (the slowest, the trig block,
    within about 80 of the unit's 57 MHz clocks, against some 110 between a
    write and the next instruction's read), so this computes them on the
    write. The arithmetic is the RTL's bit for bit: the restoring divide and
    square root, and the CORDIC's 22-bit datapath, rounding and clamps
    (checked against astromath.v in Verilator, write by write).

***************************************************************************/

#ifndef MAME_BUS_A7800_ASTROMATH_H
#define MAME_BUS_A7800_ASTROMATH_H

#pragma once

#include <cstdint>

class a78_astromath
{
public:
	a78_astromath() { reset(); }

	void reset()
	{
		ra = rb = rd = 0; rn = acc = 0; rx = 1; sg = 0;
		tx = ty = tt = 0;
		xr = yr = ang = len = 0;
		divide();
		sqrt();
	}

	uint8_t read(unsigned offset) const
	{
		switch (offset & 0x1f)
		{
		case 0x00: return xr & 0xff;
		case 0x01: return xr >> 8;
		case 0x02: return yr & 0xff;
		case 0x03: return yr >> 8;
		case 0x04: return ang & 0xff;
		case 0x05: return ang >> 8;
		case 0x06: return len & 0xff;
		case 0x07: return len >> 8;
		case 0x0f: return 0xa2;
		case 0x10: case 0x11: case 0x12: case 0x13: return product() >> (8 * (offset & 3));
		case 0x14: case 0x15: case 0x16: case 0x17: return q >> (8 * (offset & 3));
		case 0x18: return r & 0xff;
		case 0x19: return r >> 8;
		case 0x1a: return s & 0xff;
		case 0x1b: return s >> 8;
		case 0x1c: return sg;
		case 0x1d: return rd == 0;
		case 0x1e: return next_random() & 0xff;
		case 0x1f: return 0xa1;
		default:   return 0x00;
		}
	}

	// the 6502's read of the random register steps the generator, once
	void read_side_effects(unsigned offset)
	{
		if ((offset & 0x1f) == 0x1e)
			rx = next_random();
	}

	void write(unsigned offset, uint8_t data)
	{
		unsigned const wa = offset & 0x0f;
		if (!(offset & 0x10))
		{
			switch (wa)
			{
			case 0x0: tx = (tx & 0xff00) | data; break;
			case 0x1: tx = (tx & 0x00ff) | (data << 8); break;
			case 0x2: ty = (ty & 0xff00) | data; break;
			case 0x3: ty = (ty & 0x00ff) | (data << 8); break;
			case 0x4: tt = (tt & 0xff00) | data; break;
			case 0x5: tt = (tt & 0x00ff) | (data << 8); break;
			default:  return;
			}
			trig();
			return;
		}
		bool go_div = false, go_sqrt = false;
		switch (wa)
		{
		case 0x0: ra = (ra & 0xff00) | data; break;
		case 0x1: ra = (ra & 0x00ff) | (data << 8); break;
		case 0x2: rb = (rb & 0xff00) | data; break;
		case 0x3: rb = (rb & 0x00ff) | (data << 8); break;
		case 0x4: case 0x5: case 0x6: case 0x7:
			rn = (rn & ~(0xffU << (8 * (wa & 3)))) | (uint32_t(data) << (8 * (wa & 3)));
			go_div = go_sqrt = true;
			break;
		case 0x8: rd = (rd & 0xff00) | data; go_div = true; break;
		case 0x9: rd = (rd & 0x00ff) | (data << 8); go_div = true; break;
		case 0xa: sg = data & 1; go_div = true; break;
		case 0xb:
			switch (data)
			{
			case 1: acc = 0; break;
			case 2: acc += product(); break;
			case 3: acc -= product(); break;
			case 4: rn = acc; go_div = go_sqrt = true; break;
			default: break;
			}
			break;
		case 0xe:
			rx = (rx << 8) | data;
			if (rx == 0)
				rx = 1;
			break;
		default: break;
		}
		if (go_div)
			divide();
		if (go_sqrt)
			sqrt();
	}

	// the state, for save states
	uint16_t ra, rb, rd;
	uint32_t rn, acc, rx;
	uint8_t sg;
	uint16_t tx, ty, tt;
	uint32_t q;
	uint16_t r, s;
	uint16_t xr, yr, ang, len;

private:
	static int64_t sx(int64_t v, int n) { return int64_t(uint64_t(v) << (64 - n)) >> (64 - n); }

	// A x B: 17 x 17 signed, the operands sign- (signed mode) or zero-extended, low 32 bits
	uint32_t product() const
	{
		int64_t const a = sg ? int64_t(int16_t(ra)) : int64_t(ra);
		int64_t const b = sg ? int64_t(int16_t(rb)) : int64_t(rb);
		return uint32_t(a * b);
	}

	uint32_t next_random() const
	{
		uint32_t x = rx;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		return x;
	}

	// restoring division on the magnitudes: the quotient and remainder of |N| / |D|, then the signs
	void divide()
	{
		bool const n_neg = sg && (rn & 0x80000000U);
		bool const d_neg = sg && (rd & 0x8000);
		if (rd == 0)
		{
			q = 0xffffffffU;
			r = rn & 0xffff;
			return;
		}
		uint32_t const n = n_neg ? (0U - rn) : rn;
		uint32_t const d = d_neg ? ((0x10000U - rd) & 0xffff) : rd;
		uint32_t const dq = n / d, drem = n % d;
		q = (n_neg != d_neg) ? (0U - dq) : dq;
		r = (n_neg ? (0x10000U - drem) : drem) & 0xffff;
	}

	// the square root of N, unsigned, one bit at a time: floor(sqrt(N))
	void sqrt()
	{
		uint32_t v = rn, rem = 0, root = 0;
		for (int i = 0; i < 16; i++)
		{
			uint32_t const in = (rem << 2) | (v >> 30);
			uint32_t const test = (root << 2) | 1;
			v <<= 2;
			if (in >= test)
			{
				rem = (in - test) & 0x1ffff;
				root = (root << 1) | 1;
			}
			else
			{
				rem = in & 0x1ffff;
				root <<= 1;
			}
		}
		s = root & 0xffff;
	}

	// one CORDIC job: 18 steps on the 22-bit datapath, the angle in 21 bits (2^21 = a full turn)
	static void cordic(int64_t &x, int64_t &y, int64_t &z, bool rotate, bool noshift)
	{
		static constexpr int64_t ATAN[18] = {
				262144, 154753, 81767, 41506, 20834, 10427, 5215, 2608, 1304,
				652, 326, 163, 81, 41, 20, 10, 5, 3 };
		for (int i = 0; i < 18; i++)
		{
			int64_t const sx2 = noshift ? 0 : (y >> i);
			int64_t const sy2 = noshift ? 0 : (x >> i);
			bool const pos = rotate ? (z >= 0) : (y < 0);
			int64_t const xn = pos ? x - sx2 : x + sx2;
			int64_t const yn = pos ? y + sy2 : y - sy2;
			int64_t const zn = pos ? z - ATAN[i] : z + ATAN[i];
			x = sx(xn, 22);
			y = sx(yn, 22);
			z = sx(zn, 21);
		}
	}

	static uint16_t sat16(int64_t v)
	{
		return (v > 32767) ? 0x7fff : (v < -32768) ? 0x8000 : uint16_t(v);
	}

	// the trig block: (X, Y) turned by T, and the angle and length of (X, Y)
	void trig()
	{
		int64_t const x0 = int16_t(tx), y0 = int16_t(ty);

		// the vector job: (X, Y) x 8, turned half a turn if X < 0, a small one scaled up
		bool const cneg = tx & 0x8000;
		bool const czero = (tx == 0) && (ty == 0);
		int64_t const m = cneg ? -32768 : 32768;
		int64_t nx = sx((x0 * m) >> 12, 22), ny = sx((y0 * m) >> 12, 22);
		int cn = 0;
		auto small = [] (int64_t v) { return v >= -(1 << 18) && v < (1 << 18); };
		while (!czero && small(nx) && small(ny))
		{
			nx = sx(nx * 2, 22);
			ny = sx(ny * 2, 22);
			cn++;
		}
		int64_t vx = nx, vy = ny, vz = 0;
		cordic(vx, vy, vz, false, false);
		ang = czero ? 0 : uint16_t(((sx(vz + 16, 21) >> 5) & 0xffff) ^ (cneg ? 0x8000 : 0));
		uint64_t const m3a = (uint64_t(vx) >> 3) & 0x3ffff;
		uint64_t lr = ((m3a * 79594) >> 14) & 0x3fffff;
		lr >>= cn;
		len = czero ? 0 : uint16_t(((lr + 4) & 0x3fffff) >> 3);

		// the rotation: the nearest quarter turn by swapping and signs, the rest by CORDIC
		unsigned const qt = ((tt >> 14) + ((tt >> 13) & 1)) & 3;
		bool const remz = (tt & 0x3fff) == 0;
		bool const swp = qt & 1;
		bool const sgn1 = (qt == 1) || (qt == 2);
		bool const sgn2 = (qt == 2) || (qt == 3);
		int64_t const mag = remz ? 65536 : 39797;     // 2^16 / 1.646760, the CORDIC gain
		int64_t const a1 = swp ? y0 : x0, a2 = swp ? x0 : y0;
		int64_t rx_ = sx((a1 * (sgn1 ? -mag : mag)) >> 12, 22);
		int64_t ry_ = sx((a2 * (sgn2 ? -mag : mag)) >> 12, 22);
		// what is left of T after the quarter turns: tt[13:0], signed, in 2^21 a turn
		int64_t rz = ((tt & 0x2000) ? int64_t(tt & 0x3fff) - 0x4000 : int64_t(tt & 0x3fff)) * 32;
		cordic(rx_, ry_, rz, true, remz);
		xr = sat16(sx(rx_ + 8, 22) >> 4);
		yr = sat16(sx(ry_ + 8, 22) >> 4);
	}
};

#endif // MAME_BUS_A7800_ASTROMATH_H
