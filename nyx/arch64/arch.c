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

#include <bdk.h>
#include <soc/nyx64.h>
#include <arch64.h>

#define PTE_BLOCK     1ull
#define PTE_TABLE     3ull
#define PTE_AF        BIT(10)
#define PTE_SH_IN     (3ull << 8)
#define PTE_ATTR(x)   ((u64)(x) << 2)
#define PTE_XN        (1ull << 54)

#define MAIR_DEVICE   0x00
#define MAIR_NORMAL   0xFF
#define MAIR_NC       0x44
#define ATTR_DEVICE   0
#define ATTR_NORMAL   1
#define ATTR_NC       2

#define TCR_T0SZ(x)   ((u64)(x))
#define TCR_IRGN_WB   BIT(8)
#define TCR_ORGN_WB   BIT(10)
#define TCR_SH_IN     (3ull << 12)
#define TCR_PS_36     BIT(16)
#define TCR_RES1      (BIT(23) | BIT(31))

#define SCTLR_M       BIT(0)
#define SCTLR_C       BIT(2)
#define SCTLR_I       BIT(12)

#define EXCP_EN_ADDR   0x4003FF1C
#define EXCP_MAGIC     0x30505645
#define EXCP_TYPE_ADDR 0x4003FF18
#define EXCP_TYPE_UNDEF 0x464455
#define EXCP_TYPE_PABRT 0x54424150
#define EXCP_TYPE_DABRT 0x54424144
#define EXCP_LR_ADDR   0x4003FF14

static u64 pt_l1[4]   __attribute__((aligned(4096)));
static u64 pt_l2[512] __attribute__((aligned(4096)));

static u32 mbox_seq;


static inline void _dsb() { __asm__ volatile("dsb sy" ::: "memory"); }
static inline void _isb() { __asm__ volatile("isb" ::: "memory"); }

static void _cache_all(bool clean)
{
	u64 clidr;
	__asm__ volatile("mrs %0, clidr_el1" : "=r"(clidr));

	for (u32 level = 0; level < 7; level++)
	{
		u32 ctype = (clidr >> (level * 3)) & 7;
		if (ctype < 2)
			continue;

		u64 ccsidr;
		__asm__ volatile("msr csselr_el1, %0" :: "r"((u64)level << 1));
		_isb();
		__asm__ volatile("mrs %0, ccsidr_el1" : "=r"(ccsidr));

		u32 line_shift = (ccsidr & 7) + 4;
		u32 ways = ((ccsidr >> 3) & 0x3FF) + 1;
		u32 sets = ((ccsidr >> 13) & 0x7FFF) + 1;
		u32 way_shift = __builtin_clz(ways - 1);

		for (u32 way = 0; way < ways; way++)
		{
			for (u32 set = 0; set < sets; set++)
			{
				u64 op = ((u64)way << way_shift) | ((u64)set << line_shift) | ((u64)level << 1);
				if (clean)
					__asm__ volatile("dc cisw, %0" :: "r"(op));
				else
					__asm__ volatile("dc isw, %0" :: "r"(op));
			}
		}
	}

	_dsb();
	_isb();
}

static void _mmu_init()
{
	// Only DRAM is executable.
	pt_l1[0] = 0x00000000ull | PTE_BLOCK | PTE_AF | PTE_ATTR(ATTR_DEVICE) | PTE_XN;
	pt_l1[1] = (u64)(uptr)pt_l2 | PTE_TABLE;
	pt_l1[2] = 0x80000000ull | PTE_BLOCK | PTE_AF | PTE_ATTR(ATTR_NORMAL) | PTE_SH_IN;
	pt_l1[3] = 0xC0000000ull | PTE_BLOCK | PTE_AF | PTE_ATTR(ATTR_NORMAL) | PTE_SH_IN;

	for (u32 i = 0; i < 512; i++)
	{
		u64 base = 0x40000000ull + ((u64)i << 21);
		u32 attr = base < 0x40200000ull ? ATTR_NC : ATTR_DEVICE;
		pt_l2[i] = base | PTE_BLOCK | PTE_AF | PTE_ATTR(attr) | PTE_XN;
	}
	_dsb();

	u64 mair = MAIR_DEVICE | ((u64)MAIR_NORMAL << 8) | ((u64)MAIR_NC << 16);
	u64 tcr  = TCR_RES1 | TCR_PS_36 | TCR_SH_IN | TCR_ORGN_WB | TCR_IRGN_WB | TCR_T0SZ(32);
	__asm__ volatile("msr mair_el3, %0" :: "r"(mair));
	__asm__ volatile("msr tcr_el3, %0" :: "r"(tcr));
	__asm__ volatile("msr ttbr0_el3, %0" :: "r"((u64)(uptr)pt_l1));
	_isb();
	__asm__ volatile("tlbi alle3");
	__asm__ volatile("ic iallu");
	_dsb();
	_isb();

	u64 sctlr;
	__asm__ volatile("mrs %0, sctlr_el3" : "=r"(sctlr));
	sctlr |= SCTLR_M | SCTLR_C | SCTLR_I;
	__asm__ volatile("msr sctlr_el3, %0" :: "r"(sctlr));
	_isb();
}

static void _counter_init();

void arch_init()
{
	_cache_all(false);
	_mmu_init();
	nyx64_mbox->magic = NYX64_MBOX_MAGIC;
	_counter_init();
}

void arch_cache_clean(const void *addr, u64 len)
{
	uptr p   = (uptr)addr & ~63ull;
	uptr end = (uptr)addr + len;

	for (; p < end; p += 64)
		__asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
	_dsb();
}

void arch_cache_invalidate(const void *addr, u64 len)
{
	uptr start = (uptr)addr;
	uptr end   = start + len;
	uptr p     = start & ~63ull;

	if (!len)
		return;

	for (; p < end; p += 64)
	{
		if (p < start || p + 64 > end)
			__asm__ volatile("dc civac, %0" :: "r"(p) : "memory");
		else
			__asm__ volatile("dc ivac, %0" :: "r"(p) : "memory");
	}
	_dsb();
}

// Maintenance by address goes to the point of coherency per line, set/way is far cheaper past small buffers.
#define CACHE_RANGE_MAX SZ_64K

void bpmp_cache_clean_range(const void *buf, u32 len)
{
	if (len > CACHE_RANGE_MAX)
		_cache_all(true);
	else
		arch_cache_clean(buf, len);
}

void bpmp_cache_invalidate_range(const void *buf, u32 len)
{
	if (len > CACHE_RANGE_MAX)
		_cache_all(true);
	else
		arch_cache_invalidate(buf, len);
}

static void _mbox_send(u32 cmd, u32 arg)
{
	nyx64_mbox->magic = NYX64_MBOX_MAGIC;
	nyx64_mbox->arg   = arg;
	nyx64_mbox->cmd   = cmd;
	_dsb();
	nyx64_mbox->seq   = ++mbox_seq;
	_dsb();

	while (nyx64_mbox->ack != mbox_seq)
		;
}

void nyx64_jump(u32 entry)
{
	_cache_all(true);
	_mbox_send(NYX64_CMD_JUMP, entry);
	nyx64_mbox->parked = 1;
	_dsb();

	while (true)
		__asm__ volatile("wfi");
}

extern char __bss_end[];

static u32 _hex_u32(const char *p)
{
	u32 v = 0;
	for (u32 i = 0; i < 8; i++)
	{
		char c = p[i];
		v = (v << 4) | (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
	}

	return v;
}

// The build appends "NSYM" and sorted "addr name" lines past the zeroed region.
static void _sym_lookup(u64 pc, char *out, u32 out_sz)
{
	const char *p   = __bss_end;
	const char *end = p + SZ_512K;
	const char *best = NULL;
	u32 best_addr = 0;

	out[0] = 0;
	if (p[0] != 'N' || p[1] != 'S' || p[2] != 'Y' || p[3] != 'M')
		return;
	p += 4;

	while (p < end && *p)
	{
		u32 addr = _hex_u32(p);
		if (addr > pc)
			break;
		best = p + 9;
		best_addr = addr;
		while (p < end && *p && *p != '\n')
			p++;
		p++;
	}

	if (!best)
		return;

	u32 i = 0;
	while (i < out_sz - 12 && best[i] && best[i] != '\n')
	{
		out[i] = best[i];
		i++;
	}
	s_printf(out + i, "+0x%X", (u32)(pc - best_addr));
}

void arch_exception(u32 id, u64 esr, u64 elr, u64 far, u64 sp)
{
	u32 ec = (esr >> 26) & 0x3F;
	u32 type = EXCP_TYPE_UNDEF;
	if (ec == 0x24 || ec == 0x25)
		type = EXCP_TYPE_DABRT;
	else if (ec == 0x20 || ec == 0x21)
		type = EXCP_TYPE_PABRT;

	u32 *regs = (u32 *)EXCP_REGS_ADDR;
	regs[0] = id;
	regs[1] = (u32)esr;
	regs[2] = (u32)far;
	regs[3] = (u32)(far >> 32);
	regs[4] = (u32)sp;
	regs[5] = (u32)elr;

	*(vu32 *)EXCP_LR_ADDR   = (u32)elr;
	*(vu32 *)EXCP_TYPE_ADDR = type;
	*(vu32 *)EXCP_EN_ADDR   = EXCP_MAGIC;

	_sym_lookup(elr, (char *)nyx64_mbox->sym, sizeof(nyx64_mbox->sym));

	_cache_all(true);
	_mbox_send(NYX64_CMD_EXCEPTION, 0);
	nyx64_mbox->parked = 1;
	_dsb();
}

void bpmp_mmu_maintenance(u32 op, bool force)
{
	_cache_all(true);
}

void bpmp_mmu_enable() {}
void bpmp_mmu_disable() {}
void bpmp_clk_rate_relaxed(bool enable) {}
void bpmp_clk_rate_get() {}
void bpmp_clk_rate_set(bpmp_freq_t fid) {}
void bpmp_state_set(bpmp_state_t state) {}

void bpmp_usleep(u32 us)
{
	u32 start = get_tmr_us();
	while (get_tmr_us() - start <= us)
		;
}

void bpmp_msleep(u32 ms)
{
	bpmp_usleep(ms * 1000);
}

void bpmp_halt()
{
	while (true)
		__asm__ volatile("wfi");
}

void (*minerva_cfg)(mtc_config_t *mtc_cfg, void *) = (void *)1;

int minerva_init(minerva_str_t *mtc_str)
{
	return 0;
}

void minerva_deinit() {}

void minerva_change_freq(minerva_freq_t freq)
{
	if (hw_get_chip_id() == GP_HIDREV_MAJOR_T210B01)
		return;

	_mbox_send(NYX64_CMD_MINERVA_FREQ, freq);
}

void minerva_sdmmc_la_program(void *table, bool t210b01) {}
void minerva_prep_boot_hos() {}
void minerva_prep_boot_l4t(u32 oc_freq, u32 opt_custom, bool prg_sdmmc_la) {}
void minerva_periodic_training() {}

emc_table_t *minerva_get_mtc_table()
{
	return NULL;
}

int minerva_get_mtc_table_entries()
{
	return 0;
}

int tsec_query(void *tsec_keys, tsec_ctxt_t *tsec_ctxt)
{
	return -1;
}

void *smmu_page_zalloc(u32 num)
{
	return NULL;
}

void smmu_init() {}
void smmu_enable() {}
void smmu_disable() {}
void smmu_reset_heap() {}
void smmu_flush_all() {}

void *smmu_domain_init(u32 dev_base, u32 asid)
{
	return NULL;
}

void smmu_domain_deinit(u32 dev_base, u32 asid) {}
void smmu_domain_bypass(u32 dev_base, bool bypass) {}
void smmu_map(void *ptb, u32 iova, u64 iopa, u32 pages, u32 attr) {}
void smmu_map_huge(void *ptb, u32 iova, u64 iopa, u32 regions, u32 attr) {}

static bool cpu_fast = true;


void arch_cpu_boost(bool fast)
{
	if (fast == cpu_fast)
		return;

	CLOCK(CLK_RST_CONTROLLER_SUPER_CCLK_DIVIDER) = BIT(31) | (fast ? 0 : 3);
	cpu_fast = fast;
}

static bool idle_ready;
static bool counter_ready;

static u64 _cntpct()
{
	u64 v;
	__asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v));
	return v;
}

static bool _cntpct_running()
{
	u64 c0 = _cntpct();
	u32 start = get_tmr_us();
	while (get_tmr_us() - start < 20)
		;

	return _cntpct() != c0;
}

static void _counter_init()
{
	if (!_cntpct_running())
	{
		SYSCTR0(SYSCTR0_CNTCR) |= BIT(0) | BIT(1);
		if (!_cntpct_running())
			return;
	}

	__asm__ volatile("msr cntfrq_el0, %0" :: "r"((u64)19200000));
	counter_ready = true;
}

// Time from the local counter.
u32 arch_timer_ms()
{
	return counter_ready ? _cntpct() / 19200 : get_tmr_us() / 1000;
}

void arch_idle_init()
{
	if (!counter_ready)
		return;

	// Event stream on counter bit 8, a WFE wake about every 27us.
	u64 evnt = (8 << 4) | BIT(2);
	__asm__ volatile("msr cntkctl_el1, %0" :: "r"(evnt));
	__asm__ volatile("msr cnthctl_el2, %0" :: "r"(evnt | BIT(0) | BIT(1)));
	_isb();

	idle_ready = true;
}

bool arch_idle_us(u32 us)
{
	if (!idle_ready)
		return false;

	u32 start = get_tmr_us();
	while (get_tmr_us() - start < us)
		__asm__ volatile("wfe");

	return true;
}
