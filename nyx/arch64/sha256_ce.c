/*
 * Copyright (C) 2026 SylveonDeko
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <string.h>
#include <arm_neon.h>

#include <sec/se.h>
#include <utils/types.h>

static const u32 sha256_k[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static uint32x4_t sha_state[2];
static u8 sha_pending[SE_SHA_256_SIZE];

static void _sha256_blocks(uint32x4_t *state, const u8 *data, u64 blocks)
{
	uint32x4_t s0 = state[0], s1 = state[1];

	while (blocks--)
	{
		uint32x4_t a0 = s0, a1 = s1;
		uint32x4_t m0 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data)));
		uint32x4_t m1 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 16)));
		uint32x4_t m2 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 32)));
		uint32x4_t m3 = vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(data + 48)));
		uint32x4_t t0, t1;

		for (u32 i = 0; i < 64; i += 4)
		{
			t0 = vaddq_u32(m0, vld1q_u32(sha256_k + i));
			t1 = a0;
			a0 = vsha256hq_u32(a0, a1, t0);
			a1 = vsha256h2q_u32(a1, t1, t0);
			uint32x4_t r = i < 48 ? vsha256su1q_u32(vsha256su0q_u32(m0, m1), m2, m3) : m0;
			m0 = m1; m1 = m2; m2 = m3; m3 = r;
		}

		s0 = vaddq_u32(s0, a0);
		s1 = vaddq_u32(s1, a1);
		data += 64;
	}

	state[0] = s0;
	state[1] = s1;
}

static void _sha256_init()
{
	static const u32 init[8] = {
		0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
		0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
	};

	sha_state[0] = vld1q_u32(init);
	sha_state[1] = vld1q_u32(init + 4);
}

static void _sha256_digest(void *hash)
{
	u8 *out = hash;

	vst1q_u8(out,      vrev32q_u8(vreinterpretq_u8_u32(sha_state[0])));
	vst1q_u8(out + 16, vrev32q_u8(vreinterpretq_u8_u32(sha_state[1])));
}

static void _sha256_tail(const u8 *src, u32 size, u64 total_size)
{
	u8 tail[128] = {0};
	u32 full = size & ~63u;
	u32 rem  = size - full;

	_sha256_blocks(sha_state, src, full / 64);

	memcpy(tail, src + full, rem);
	tail[rem] = 0x80;
	u32 tail_len = rem < 56 ? 64 : 128;
	u64 bits = total_size * 8;
	for (u32 i = 0; i < 8; i++)
		tail[tail_len - 1 - i] = bits >> (8 * i);

	_sha256_blocks(sha_state, tail, tail_len / 64);
}

int se_sha_hash_256_oneshot(void *hash, const void *src, u32 size)
{
	_sha256_init();
	_sha256_tail(src, size, size);
	_sha256_digest(hash);

	return 0;
}

int se_sha_hash_256_async(void *hash, const void *src, u32 size)
{
	return se_sha_hash_256_oneshot(sha_pending, src, size);
}

int se_sha_hash_256_finalize(void *hash)
{
	memcpy(hash, sha_pending, SE_SHA_256_SIZE);

	return 0;
}

int se_sha_hash_256_partial_start(void *hash, const void *src, u32 size, bool is_oneshot)
{
	if (size % SE_SHA2_MIN_BLOCK_SIZE)
		return 1;

	_sha256_init();
	_sha256_blocks(sha_state, src, size / 64);
	if (is_oneshot)
		_sha256_digest(hash);

	return 0;
}

int se_sha_hash_256_partial_update(void *hash, const void *src, u32 size, bool is_oneshot)
{
	if (size % SE_SHA2_MIN_BLOCK_SIZE)
		return 1;

	_sha256_blocks(sha_state, src, size / 64);
	if (is_oneshot)
		_sha256_digest(hash);

	return 0;
}

int se_sha_hash_256_partial_end(void *hash, u64 total_size, const void *src, u32 src_size, bool is_oneshot)
{
	_sha256_tail(src, src_size, total_size);
	_sha256_digest(hash);

	return 0;
}
