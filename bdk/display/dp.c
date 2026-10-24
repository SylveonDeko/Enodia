/*
 * DisplayPort driver for Tegra X1 SOR1
 *
 * Copyright (C) 2013 NVIDIA Corporation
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
 *
 * The SOR voltage swing, pre-emphasis, post cursor and TX pull-up tables and the
 * T210 SOR crossbar map are from Linux drivers/gpu/drm/tegra/sor.c.
 */

#include <string.h>

#include "dp.h"
#include "di.h"
#include <power/max7762x.h>
#include <soc/clock.h>
#include <soc/hw_init.h>
#include <soc/pmc.h>
#include <soc/t210.h>
#include <soc/timer.h>

// SOR registers, word indices.
#define SOR_SUPER_STATE0         0x01
#define SOR_SUPER_STATE1         0x02
#define  SUPER_STATE_ATTACHED    BIT(3)
#define  SUPER_STATE_MODE_NORMAL BIT(2)
#define  SUPER_STATE_HEAD_AWAKE  (2 << 0)
#define SOR_STATE0               0x03
#define SOR_STATE1               0x04
#define  STATE_PIXELDEPTH_MASK   (0xF << 17)
#define  STATE_PIXELDEPTH_24_444 (0x5 << 17)
#define  STATE_VSYNCPOL          BIT(13)
#define  STATE_HSYNCPOL          BIT(12)
#define  STATE_PROTOCOL_MASK     (0xF << 8)
#define  STATE_PROTOCOL_DP_A     (0x8 << 8)
#define  STATE_CRC_MODE_MASK     (0x3 << 6)
#define  STATE_CRC_MODE_COMPLETE (0x1 << 6)
#define  STATE_OWNER_MASK        0xF
#define SOR_HEAD_STATE1          0x07
#define SOR_HEAD_STATE2          0x09
#define SOR_HEAD_STATE3          0x0B
#define SOR_HEAD_STATE4          0x0D
#define SOR_HEAD_STATE5          0x0F
#define SOR_CLK_CNTRL            0x13
#define  CLK_LINK_SPEED_MASK     (0x1F << 2)
#define  CLK_LINK_SPEED(x)       (((x) & 0x1F) << 2)
#define  CLK_DP_CLK_SEL_MASK     (3 << 0)
#define  CLK_DP_CLK_SEL_DIFF_DP  (3 << 0)
#define SOR_PWR                  0x15
#define  PWR_TRIGGER             BIT(31)
#define  PWR_NORMAL_STATE_PU     BIT(0)
#define SOR_TEST                 0x16
#define  TEST_ATTACHED           BIT(10)
#define  TEST_HEAD_MODE_MASK     (3 << 8)
#define  TEST_HEAD_MODE_AWAKE    (2 << 8)
#define SOR_PLL0                 0x17
#define  PLL0_ICHPMP_MASK        (0xF << 24)
#define  PLL0_ICHPMP(x)          (((x) & 0xF) << 24)
#define  PLL0_VCOCAP_MASK        (0xF << 8)
#define  PLL0_VCOCAP(x)          (((x) & 0xF) << 8)
#define  PLL0_RESISTOR_EXT       BIT(4)
#define  PLL0_VCOPD              BIT(2)
#define  PLL0_PWR                BIT(0)
#define SOR_PLL1                 0x18
#define  PLL1_LOADADJ_MASK       (0xF << 20)
#define  PLL1_LOADADJ(x)         (((x) & 0xF) << 20)
#define  PLL1_TERM_COMPOUT       BIT(15)
#define  PLL1_TERMADJ_MASK       (0xF << 9)
#define  PLL1_TERMADJ(x)         (((x) & 0xF) << 9)
#define  PLL1_TMDS_TERM          BIT(8)
#define SOR_PLL2                 0x19
#define  PLL2_SEQ_PLLCAPPD_FORCE BIT(24)
#define  PLL2_PORT_POWERDOWN     BIT(23)
#define  PLL2_BANDGAP_POWERDOWN  BIT(22)
#define  PLL2_POWERDOWN_OVERRIDE BIT(18)
#define  PLL2_SEQ_PLLCAPPD       BIT(17)
#define SOR_PLL3                 0x1A
#define  PLL3_PLL_VDD_MODE_3V3   BIT(13)
#define SOR_LVDS                 0x1C
#define SOR_LANE_SEQ_CTL         0x21
#define  LANE_SEQ_TRIGGER        BIT(31)
#define  LANE_SEQ_SEQUENCE_DOWN  BIT(20)
#define  LANE_SEQ_POWER_DOWN     BIT(16)
#define SOR_XBAR_CTRL            0x4A
#define SOR_XBAR_POL             0x4B
#define SOR_DP_LINKCTL0          0x4C
#define  LINKCTL_LANE_COUNT_MASK (0x1F << 16)
#define  LINKCTL_LANE_COUNT(x)   (((1 << (x)) - 1) << 16)
#define  LINKCTL_ENHANCED_FRAME  BIT(14)
#define  LINKCTL_TU_SIZE_MASK    (0x7F << 2)
#define  LINKCTL_TU_SIZE(x)      (((x) & 0x7F) << 2)
#define  LINKCTL_ENABLE          BIT(0)
#define SOR_LANE_DRIVE_CURRENT0  0x4E
#define SOR_LANE_PREEMPHASIS0    0x52
#define SOR_LANE_POSTCURSOR0     0x56
#define SOR_DP_CONFIG0           0x58
#define  CONFIG_DISPARITY_NEG    BIT(31)
#define  CONFIG_ACTIVE_SYM_EN    BIT(26)
#define  CONFIG_ACTIVE_SYM_POL   BIT(24)
#define  CONFIG_ACTIVE_FRAC(x)   (((x) & 0xF) << 16)
#define  CONFIG_ACTIVE_COUNT(x)  (((x) & 0x7F) << 8)
#define  CONFIG_WATERMARK(x)     (((x) & 0x3F) << 0)
#define SOR_DP_PADCTL0           0x5C
#define  PADCTL_PAD_CAL_PD       BIT(23)
#define  PADCTL_TX_PU_ENABLE     BIT(22)
#define  PADCTL_TX_PU_MASK       (0xFF << 8)
#define  PADCTL_TX_PU(x)         (((x) & 0xFF) << 8)
#define  PADCTL_CM_TXD(x)        BIT(4 + (x))
#define  PADCTL_CM_TXD_ALL       (0xF << 4)
#define  PADCTL_PD_TXD(x)        BIT(x)
#define  PADCTL_PD_TXD_ALL       (0xF << 0)
#define SOR_DP_SPARE0            0x60
#define  SPARE_PANEL_INTERNAL    BIT(1)
#define  SPARE_SEQ_ENABLE        BIT(0)
#define SOR_DP_AUDIO_HBLANK_SYMS 0x63
#define SOR_DP_AUDIO_VBLANK_SYMS 0x64
#define SOR_DP_TPG               0x6D
#define  TPG_CHANNEL_CODING      BIT(6)
#define  TPG_SCRAMBLER_GALIOS    (1 << 4)

// DPAUX registers, word indices.
#define DPAUX_INTR_AUX           0x05
#define  INTR_AUX_DONE           BIT(3)
#define DPAUX_AUXDATA_WRITE(x)   (0x09 + ((x) << 2))
#define DPAUX_AUXDATA_READ(x)    (0x19 + ((x) << 2))
#define DPAUX_AUXADDR            0x29
#define DPAUX_AUXCTL             0x2D
#define  AUXCTL_TRANSACTREQ      BIT(16)
#define  AUXCTL_CMD_AUX_RD       (9 << 12)
#define  AUXCTL_CMD_AUX_WR       (8 << 12)
#define  AUXCTL_CMD_MOT_RD       (5 << 12)
#define  AUXCTL_CMD_MOT_WR       (4 << 12)
#define  AUXCTL_CMD_I2C_RD       (1 << 12)
#define  AUXCTL_ADDRESS_ONLY     BIT(8)
#define DPAUX_AUXSTAT            0x31
#define  AUXSTAT_HPD             BIT(28)
#define  AUXSTAT_ERRORS          (0xF << 8)
#define  AUXSTAT_TIMEOUT         BIT(8)
#define DPAUX_HYBRID_PADCTL      0x49
#define DPAUX_HYBRID_SPARE       0x4D
#define  SPARE_PAD_POWER_DOWN    BIT(0)

// DPCD addresses.
#define DPCD_REV                 0x000
#define DPCD_MAX_LINK_RATE       0x001
#define DPCD_MAX_LANE_COUNT      0x002
#define DPCD_MAIN_LINK_CODING    0x006
#define DPCD_AUX_RD_INTERVAL     0x00E
#define DPCD_LINK_BW_SET         0x100
#define DPCD_TRAINING_PATTERN    0x102
#define DPCD_TRAINING_LANE0_SET  0x103
#define DPCD_CHANNEL_CODING_SET  0x108
#define DPCD_LANE0_1_STATUS      0x202
#define DPCD_SET_POWER           0x600

#define DP_BW_1_62               0x06
#define DP_BW_2_7                0x0A
#define DP_BW_5_4                0x14

#define DC_B(off)  DISPLAY_B(off)

// 1920x1080@60, CEA-861 timing with positive syncs.
#define MODE_WIDTH     1920
#define MODE_HEIGHT    1080
#define MODE_PCLK_KHZ  148500
#define MODE_HFP       88
#define MODE_HSYNC     44
#define MODE_HBP       148
#define MODE_VFP       4
#define MODE_VSYNC     5
#define MODE_VBP       36
#define MODE_HTOTAL    (MODE_WIDTH  + MODE_HFP + MODE_HSYNC + MODE_HBP)
#define MODE_VTOTAL    (MODE_HEIGHT + MODE_VFP + MODE_VSYNC + MODE_VBP)

// Window scaling step, 20.12 fixed point.
#define DDA_INC(in, out) ((((in) - 1) << 12) / ((out) - 1))

// Default 6-tap horizontal filter from the TRM, 16 phases.
static const u32 win_h_filter[16] = {
	0x00008000, 0x3E087CE1, 0x3B117AC1, 0x591B73AA, 0x57256D9A, 0x552F668B, 0x73385E8B, 0x72435583,
	0x714C4C8B, 0x70554393, 0x715E389B, 0x71662FAA, 0x536D25BA, 0x55731BCA, 0x387A11D9, 0x3C7C08F1
};

#define DC_PIPE        1 // Display controller B.

// Tegra210 output crossbar: lanes 0 and 2 swapped.
static const u8 xbar_cfg[5] = { 2, 1, 0, 3, 4 };

// Drive settings indexed [post cursor][voltage swing][pre-emphasis].
static const u8 drive_current[4][4][4] = {
	{ { 0x13, 0x19, 0x1E, 0x28 }, { 0x1E, 0x25, 0x2D }, { 0x28, 0x32 }, { 0x3C } },
	{ { 0x12, 0x17, 0x1B, 0x25 }, { 0x1C, 0x23, 0x2A }, { 0x25, 0x2F }, { 0x39 } },
	{ { 0x12, 0x16, 0x1A, 0x22 }, { 0x1B, 0x20, 0x27 }, { 0x24, 0x2D }, { 0x36 } },
	{ { 0x11, 0x14, 0x17, 0x1F }, { 0x19, 0x1E, 0x24 }, { 0x22, 0x2A }, { 0x32 } },
};
static const u8 pre_emphasis[4][4][4] = {
	{ { 0x00, 0x09, 0x13, 0x25 }, { 0x00, 0x0F, 0x1E }, { 0x00, 0x14 }, { 0x00 } },
	{ { 0x00, 0x0A, 0x14, 0x28 }, { 0x00, 0x0F, 0x1E }, { 0x00, 0x14 }, { 0x00 } },
	{ { 0x00, 0x0A, 0x14, 0x28 }, { 0x00, 0x0F, 0x1E }, { 0x00, 0x14 }, { 0x00 } },
	{ { 0x00, 0x0A, 0x14, 0x28 }, { 0x00, 0x0F, 0x1E }, { 0x00, 0x14 }, { 0x00 } },
};
static const u8 post_cursor[4][4][4] = {
	{ { 0x00, 0x00, 0x00, 0x00 }, { 0x00, 0x00, 0x00 }, { 0x00, 0x00 }, { 0x00 } },
	{ { 0x02, 0x02, 0x04, 0x05 }, { 0x02, 0x04, 0x05 }, { 0x04, 0x05 }, { 0x05 } },
	{ { 0x04, 0x05, 0x08, 0x0B }, { 0x05, 0x09, 0x0B }, { 0x08, 0x0A }, { 0x0B } },
	{ { 0x05, 0x09, 0x0B, 0x12 }, { 0x09, 0x0D, 0x12 }, { 0x0B, 0x0F }, { 0x12 } },
};
static const u8 tx_pu[4][4][4] = {
	{ { 0x20, 0x30, 0x40, 0x60 }, { 0x30, 0x40, 0x60 }, { 0x40, 0x60 }, { 0x60 } },
	{ { 0x20, 0x20, 0x30, 0x50 }, { 0x30, 0x40, 0x50 }, { 0x40, 0x50 }, { 0x60 } },
	{ { 0x20, 0x20, 0x30, 0x40 }, { 0x30, 0x30, 0x40 }, { 0x40, 0x50 }, { 0x60 } },
	{ { 0x20, 0x20, 0x20, 0x40 }, { 0x30, 0x30, 0x40 }, { 0x40, 0x40 }, { 0x60 } },
};

typedef struct _dp_link_t
{
	u8   rev;
	u32  max_bw;
	u32  max_lanes;
	bool enhanced;
	bool tps3;
	bool channel_coding;
	u32  cr_us;
	u32  ce_us;

	u32  bw;
	u32  lanes;
	u32  pattern;
	u8   vs[4];
	u8   pe[4];
	u8   pc[4];
} dp_link_t;

static dp_link_t link;
static bool dp_enabled;

static u32  _sor_rd(u32 reg)          { return SOR1(reg << 2); }
static void _sor_wr(u32 reg, u32 val) { SOR1(reg << 2) = val; }
static u32  _aux_rd(u32 reg)          { return DPAUX1(reg << 2); }
static void _aux_wr(u32 reg, u32 val) { DPAUX1(reg << 2) = val; }

static void _sor_rmw(u32 reg, u32 clear, u32 set)
{
	_sor_wr(reg, (_sor_rd(reg) & ~clear) | set);
}

static int _sor_poll(u32 reg, u32 mask, u32 value, u32 timeout_us)
{
	u32 start = get_tmr_us();
	while ((_sor_rd(reg) & mask) != value)
	{
		if (get_tmr_us() - start > timeout_us)
			return 1;
		usleep(25);
	}

	return 0;
}

/*
 * AUX channel. Replies: 0 ack, 1 nack, 2 defer for native, 4 nack and 8 defer for I2C.
 * Returns 0 on success, 1 to retry, -1 on failure.
 */
static int _aux_xfer(u32 cmd, u32 addr, u8 *buf, u32 size)
{
	if (size > 16)
		return -1;

	u32 ctl = cmd | (size ? (size - 1) : AUXCTL_ADDRESS_ONLY);

	_aux_wr(DPAUX_INTR_AUX, _aux_rd(DPAUX_INTR_AUX));
	_aux_wr(DPAUX_AUXADDR, addr);
	_aux_wr(DPAUX_AUXCTL, ctl);

	bool is_read = cmd == AUXCTL_CMD_AUX_RD || cmd == AUXCTL_CMD_MOT_RD || cmd == AUXCTL_CMD_I2C_RD;
	if (!is_read)
	{
		for (u32 i = 0; i < 4; i++)
		{
			u32 word = 0;
			for (u32 j = 0; j < 4 && i * 4 + j < size; j++)
				word |= buf[i * 4 + j] << (j * 8);
			_aux_wr(DPAUX_AUXDATA_WRITE(i), word);
		}
	}

	_aux_wr(DPAUX_AUXCTL, _aux_rd(DPAUX_AUXCTL) | AUXCTL_TRANSACTREQ);

	u32 start = get_tmr_us();
	while (!(_aux_rd(DPAUX_INTR_AUX) & INTR_AUX_DONE))
	{
		if (get_tmr_us() - start > 250000)
			return 1;
		usleep(10);
	}
	_aux_wr(DPAUX_INTR_AUX, INTR_AUX_DONE);

	u32 stat = _aux_rd(DPAUX_AUXSTAT);
	_aux_wr(DPAUX_AUXSTAT, AUXSTAT_ERRORS);

	if (stat & AUXSTAT_ERRORS)
		return 1;

	switch ((stat >> 16) & 0xF)
	{
	case 0:
		break;
	case 2:
	case 8:
		return 1;
	default:
		return -1;
	}

	if (is_read && size)
	{
		if ((stat & 0xFF) != size)
			return 1;

		for (u32 i = 0; i < size; i += 4)
		{
			u32 word = _aux_rd(DPAUX_AUXDATA_READ(i / 4));
			for (u32 j = 0; j < 4 && i + j < size; j++)
				buf[i + j] = word >> (j * 8);
		}
	}

	return 0;
}

static int _aux(u32 cmd, u32 addr, u8 *buf, u32 size)
{
	for (u32 retry = 0; retry < 32; retry++)
	{
		int res = _aux_xfer(cmd, addr, buf, size);
		if (res <= 0)
			return res;
		usleep(500);
	}

	return -1;
}

static int _dpcd_read(u32 addr, u8 *buf, u32 size)
{
	for (u32 off = 0; off < size; off += 16)
		if (_aux(AUXCTL_CMD_AUX_RD, addr + off, buf + off, MIN(size - off, 16u)))
			return 1;

	return 0;
}

static int _dpcd_write(u32 addr, const u8 *buf, u32 size)
{
	for (u32 off = 0; off < size; off += 16)
		if (_aux(AUXCTL_CMD_AUX_WR, addr + off, (u8 *)buf + off, MIN(size - off, 16u)))
			return 1;

	return 0;
}

static int _dpcd_writeb(u32 addr, u8 val)
{
	return _dpcd_write(addr, &val, 1);
}

// Partitions, rails and pads the external output needs.
static int _dp_power_on()
{
	u32 gates = PMC(APBDEV_PMC_PWRGATE_STATUS);

	if (!(gates & BIT(POWER_RAIL_SOR)))
		return 1;

	if (!(gates & BIT(POWER_RAIL_DISB)))
	{
		// Ungate with the clock running in reset, then drop the clamps.
		CLOCK(CLK_RST_CONTROLLER_RST_DEV_L_SET) = BIT(CLK_L_DISP2);
		CLOCK(CLK_RST_CONTROLLER_CLK_ENB_L_SET) = BIT(CLK_L_DISP2);
		if (pmc_domain_pwrgate_set(POWER_RAIL_DISB, 1))
			return 1;
		usleep(10);
		PMC(APBDEV_PMC_REMOVE_CLAMPING_CMD) = BIT(POWER_RAIL_DISB);
		usleep(10);
		CLOCK(CLK_RST_CONTROLLER_RST_DEV_L_CLR) = BIT(CLK_L_DISP2);
	}

	// DP pad and PLL supplies.
	max7762x_regulator_set_voltage(REGULATOR_LDO8, 1050000);
	max7762x_regulator_enable(REGULATOR_LDO8, true);

	// Take the LVDS (SOR) IO pads out of deep power down.
	PMC(APBDEV_PMC_DPD_SAMPLE) = 1;
	PMC(APBDEV_PMC_SEL_DPD_TIM) = 0x40;
	PMC(APBDEV_PMC_IO_DPD2_REQ) = PMC_IO_DPD_REQ_DPD_OFF | BIT(25);
	u32 start = get_tmr_us();
	while (PMC(APBDEV_PMC_IO_DPD2_STATUS) & BIT(25))
	{
		if (get_tmr_us() - start > 250000)
			break;
		usleep(10);
	}
	PMC(APBDEV_PMC_DPD_SAMPLE) = 0;

	return 0;
}

static int _dp_aux_init(bool tegra_t210)
{
	clock_enable_sor_safe();

	if (clock_enable_plldp(tegra_t210))
		return 1;

	clock_enable_dpaux1();
	usleep(2000);

	// AUX mode: CMH 2, DRVZ 4, DRVI 0x30, input receiver on.
	_aux_wr(DPAUX_HYBRID_PADCTL, (2 << 12) | (4 << 8) | (0x30 << 2) | BIT(1));
	_aux_wr(DPAUX_HYBRID_SPARE, _aux_rd(DPAUX_HYBRID_SPARE) & ~SPARE_PAD_POWER_DOWN);
	usleep(100);

	return 0;
}

static int _dp_probe(u32 max_lanes)
{
	u8 caps[16];
	if (_dpcd_read(DPCD_REV, caps, sizeof(caps)))
		return 1;

	memset(&link, 0, sizeof(link));
	link.rev            = caps[DPCD_REV];
	link.max_bw         = caps[DPCD_MAX_LINK_RATE];
	link.max_lanes      = MIN(caps[DPCD_MAX_LANE_COUNT] & 0x1F, max_lanes);
	link.enhanced       = caps[DPCD_MAX_LANE_COUNT] & BIT(7);
	link.tps3           = caps[DPCD_MAX_LANE_COUNT] & BIT(6);
	link.channel_coding = caps[DPCD_MAIN_LINK_CODING] & BIT(0);

	u32 interval = MIN(caps[DPCD_AUX_RD_INTERVAL] & 0x7F, 4u) * 4000;
	link.cr_us = (!interval || link.rev >= 0x14) ? 100 : interval;
	link.ce_us = !interval ? 400 : interval;

	// Every lane the alt mode configured, the dock converter expects them all. Lowest rate that carries 24 bpp,
	// each 10 bit symbol carries 8 bits.
	static const u32 rates[3] = { DP_BW_1_62, DP_BW_2_7, DP_BW_5_4 };
	u32 need = MODE_PCLK_KHZ * 24;

	link.lanes = link.max_lanes >= 4 ? 4 : (link.max_lanes >= 2 ? 2 : 1);
	for (u32 j = 0; j < 3 && rates[j] <= link.max_bw; j++)
		if (link.lanes * rates[j] * 27000 * 8 >= need)
		{
			link.bw = rates[j];
			break;
		}

	if (!link.bw)
		return 1;

	return 0;
}

static void _dp_dc_init(void *fb)
{
	DC_B(DC_CMD_STATE_ACCESS) = READ_MUX_ASSEMBLY | WRITE_MUX_ASSEMBLY;
	DC_B(DC_CMD_REG_ACT_CONTROL) = WIN_A_ACT_HCNTR_SEL | WIN_B_ACT_HCNTR_SEL | WIN_C_ACT_HCNTR_SEL | WIN_D_ACT_HCNTR_SEL;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_UPDATE;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_ACT_REQ;
	DC_B(DC_DISP_DC_MCCIF_FIFOCTRL) = 0;
	DC_B(DC_DISP_DISP_MEM_HIGH_PRIORITY) = 0;
	DC_B(DC_DISP_DISP_MEM_HIGH_PRIORITY_TIMER) = 0;
	DC_B(DC_CMD_DISPLAY_POWER_CONTROL) = PW0_ENABLE | PW1_ENABLE | PW2_ENABLE | PW3_ENABLE | PW4_ENABLE | PM0_ENABLE | PM1_ENABLE;

	DC_B(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT | WINDOW_B_SELECT | WINDOW_C_SELECT | WINDOW_D_SELECT;
	DC_B(DC_WIN_WIN_OPTIONS) = 0;
	DC_B(DC_WIN_DV_CONTROL) = 0;

	DC_B(DC_DISP_DISP_COLOR_CONTROL) = BASE_COLOR_SIZE_888;
	DC_B(DC_DISP_DISP_INTERFACE_CONTROL) = DISP_DATA_FORMAT_DF1P1C;
	DC_B(DC_DISP_BLEND_BACKGROUND_COLOR) = 0;
	DC_B(DC_COM_CRC_CONTROL) = 0;
	DC_B(DC_WINBUF_BLEND_LAYER_CONTROL) = WIN_BLEND_BYPASS | WIN_BLEND_DEPTH(255);
	DC_B(DC_CMD_DISPLAY_COMMAND_OPTION0) = 0;
	DC_B(DC_DISP_DISP_WIN_OPTIONS) = 0;

	// Timing. The pixel clock comes straight from PLLD2.
	DC_B(DC_DISP_DISP_CLOCK_CONTROL) = PIXEL_CLK_DIVIDER_PCD1 | SHIFT_CLK_DIVIDER(0);
	DC_B(DC_DISP_DISP_TIMING_OPTIONS) = 0;
	DC_B(DC_DISP_REF_TO_SYNC) = V_REF_TO_SYNC(1) | H_REF_TO_SYNC(1);
	DC_B(DC_DISP_SYNC_WIDTH)  = V_SYNC_WIDTH(MODE_VSYNC) | H_SYNC_WIDTH(MODE_HSYNC);
	DC_B(DC_DISP_BACK_PORCH)  = V_BACK_PORCH(MODE_VBP)   | H_BACK_PORCH(MODE_HBP);
	DC_B(DC_DISP_FRONT_PORCH) = V_FRONT_PORCH(MODE_VFP)  | H_FRONT_PORCH(MODE_HFP);
	DC_B(DC_DISP_ACTIVE)      = V_DISP_ACTIVE(MODE_HEIGHT) | H_DISP_ACTIVE(MODE_WIDTH);

	// Window A scales the 720p landscape framebuffer up to the output mode.
	DC_B(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT;
	DC_B(DC_WIN_COLOR_DEPTH) = WIN_COLOR_DEPTH_B8G8R8A8;
	DC_B(DC_WIN_POSITION) = 0;
	DC_B(DC_WIN_H_INITIAL_DDA) = 0;
	DC_B(DC_WIN_V_INITIAL_DDA) = 0;
	DC_B(DC_WIN_PRESCALED_SIZE) = V_PRESCALED_SIZE(DP_HEIGHT) | H_PRESCALED_SIZE(DP_WIDTH * 4);
	DC_B(DC_WIN_DDA_INC) = V_DDA_INC(DDA_INC(DP_HEIGHT, MODE_HEIGHT)) | H_DDA_INC(DDA_INC(DP_WIDTH, MODE_WIDTH));
	DC_B(DC_WIN_SIZE) = V_SIZE(MODE_HEIGHT) | H_SIZE(MODE_WIDTH);
	DC_B(DC_WIN_LINE_STRIDE) = UV_LINE_STRIDE(DP_WIDTH * 2) | LINE_STRIDE(DP_WIDTH * 4);
	DC_B(DC_WIN_BUFFER_CONTROL) = BUFFER_CONTROL_HOST;
	DC_B(DC_WINBUF_SURFACE_KIND) = PITCH;
	DC_B(DC_WINBUF_START_ADDR) = (u32)(uptr)fb;
	DC_B(DC_WINBUF_ADDR_H_OFFSET) = 0;
	DC_B(DC_WINBUF_ADDR_V_OFFSET) = 0;
	// Filter the upscale, plain DDA repeats every other pixel at 1.5x. The vertical 2-tap filter is linear.
	for (u32 i = 0; i < 16; i++)
	{
		DC_B(DC_WINC_H_FILTER_P(i)) = win_h_filter[i];
		DC_B(DC_WINC_V_FILTER_P(i)) = 128 - i * 8;
	}
	DC_B(DC_WIN_WIN_OPTIONS) = WIN_ENABLE | H_FILTER_ENABLE | V_FILTER_ENABLE;

	DC_B(DC_CMD_DISPLAY_COMMAND) = DISP_CTRL_MODE_C_DISPLAY;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_UPDATE  | WIN_A_UPDATE;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
}

static int _dp_power_lanes(u32 lanes)
{
	_sor_rmw(SOR_DP_PADCTL0, PADCTL_PD_TXD_ALL, 0);
	_sor_wr(SOR_LANE_SEQ_CTL, LANE_SEQ_TRIGGER | LANE_SEQ_POWER_DOWN);
	if (_sor_poll(SOR_LANE_SEQ_CTL, LANE_SEQ_TRIGGER, 0, 250000))
		return 1;

	// The PD_TXD bits enable a lane when set.
	u32 used = 0;
	for (u32 i = 0; i < lanes; i++)
		used |= PADCTL_PD_TXD(i);
	_sor_rmw(SOR_DP_PADCTL0, PADCTL_PD_TXD_ALL, used);
	_sor_wr(SOR_LANE_SEQ_CTL, LANE_SEQ_TRIGGER | LANE_SEQ_SEQUENCE_DOWN);
	if (_sor_poll(SOR_LANE_SEQ_CTL, LANE_SEQ_TRIGGER, 0, 250000))
		return 1;

	// Pre-charge the used lanes.
	u32 cm = 0;
	for (u32 i = 0; i < lanes; i++)
		cm |= PADCTL_CM_TXD(i);
	_sor_rmw(SOR_DP_PADCTL0, PADCTL_CM_TXD_ALL, cm);
	usleep(20);
	_sor_rmw(SOR_DP_PADCTL0, PADCTL_CM_TXD_ALL, 0);

	return 0;
}

static int _dp_link_configure()
{
	_sor_rmw(SOR_CLK_CNTRL, CLK_LINK_SPEED_MASK, CLK_LINK_SPEED(link.bw));
	_sor_rmw(SOR_DP_LINKCTL0, LINKCTL_LANE_COUNT_MASK | LINKCTL_ENHANCED_FRAME,
		LINKCTL_LANE_COUNT(link.lanes) | (link.enhanced ? LINKCTL_ENHANCED_FRAME : 0));
	usleep(500);

	u32 loadadj = link.bw == DP_BW_1_62 ? 3 : (link.bw == DP_BW_2_7 ? 4 : 6);
	_sor_rmw(SOR_PLL1, PLL1_LOADADJ_MASK, PLL1_LOADADJ(loadadj));
	_sor_rmw(SOR_DP_SPARE0, SPARE_PANEL_INTERNAL, 0);

	if (_dp_power_lanes(link.lanes))
		return 1;

	u8 bw_set[2] = { link.bw, link.lanes | (link.enhanced ? BIT(7) : 0) };
	if (_dpcd_write(DPCD_LINK_BW_SET, bw_set, 2))
		return 1;

	return _dpcd_writeb(DPCD_CHANNEL_CODING_SET, link.channel_coding ? 1 : 0);
}

static int _dp_apply_training()
{
	u32 swing = 0, emph = 0, post = 0, pu = 0, pattern = 0;

	for (u32 i = 0; i < link.lanes; i++)
	{
		u8 vs = link.vs[i], pe = link.pe[i], pc = link.pc[i];
		u32 shift = i << 3;

		swing |= drive_current[pc][vs][pe] << shift;
		emph  |= pre_emphasis[pc][vs][pe] << shift;
		post  |= post_cursor[pc][vs][pe] << shift;
		pu = MAX(pu, (u32)tx_pu[pc][vs][pe]);

		u32 value = link.pattern ? link.pattern : TPG_SCRAMBLER_GALIOS;
		if (link.channel_coding)
			value |= TPG_CHANNEL_CODING;
		pattern = (pattern << 8) | value;
	}

	_sor_wr(SOR_LANE_DRIVE_CURRENT0, swing);
	_sor_wr(SOR_LANE_PREEMPHASIS0, emph);
	if (link.tps3)
		_sor_wr(SOR_LANE_POSTCURSOR0, post);
	_sor_wr(SOR_DP_TPG, pattern);
	_sor_rmw(SOR_DP_PADCTL0, PADCTL_TX_PU_MASK, PADCTL_TX_PU_ENABLE | PADCTL_TX_PU(pu));
	usleep(50);

	u8 set[4];
	for (u32 i = 0; i < link.lanes; i++)
		set[i] = link.vs[i] | (link.pe[i] << 3);
	if (_dpcd_write(DPCD_TRAINING_LANE0_SET, set, link.lanes))
		return 1;

	// Scrambling stays off while a training pattern is on.
	return _dpcd_writeb(DPCD_TRAINING_PATTERN, link.pattern ? (link.pattern | BIT(5)) : 0);
}

static bool _dp_lanes_ok(const u8 *status, u32 mask)
{
	for (u32 i = 0; i < link.lanes; i++)
		if (((status[i / 2] >> ((i & 1) * 4)) & mask) != mask)
			return false;

	return true;
}

static void _dp_take_adjustments(const u8 *status)
{
	for (u32 i = 0; i < link.lanes; i++)
	{
		u8 req = status[4 + i / 2] >> ((i & 1) * 4);
		link.vs[i] = req & 3;
		link.pe[i] = (req >> 2) & 3;

		// Swing plus pre-emphasis is limited to level 3.
		if (link.vs[i] + link.pe[i] > 3)
			link.pe[i] = 3 - link.vs[i];
	}
}

// Full training: clock recovery with pattern 1, then equalization with 2 or 3.
static int _dp_train()
{
	while (true)
	{
		memset(link.vs, 0, sizeof(link.vs));
		memset(link.pe, 0, sizeof(link.pe));
		memset(link.pc, 0, sizeof(link.pc));

		if (_dp_link_configure())
			return 1;

		u8 status[6];
		bool cr_ok = false, eq_ok = false;

		link.pattern = 1;
		for (u32 tries = 0; tries < 5 && !cr_ok; tries++)
		{
			if (_dp_apply_training())
				return 1;
			usleep(link.cr_us);
			if (_dpcd_read(DPCD_LANE0_1_STATUS, status, sizeof(status)))
				return 1;

			cr_ok = _dp_lanes_ok(status, BIT(0));
			if (!cr_ok)
				_dp_take_adjustments(status);
		}

		if (cr_ok)
		{
			link.pattern = link.tps3 ? 3 : 2;
			for (u32 tries = 0; tries < 5 && !eq_ok; tries++)
			{
				if (_dp_apply_training())
					return 1;
				usleep(link.ce_us);
				if (_dpcd_read(DPCD_LANE0_1_STATUS, status, sizeof(status)))
					return 1;

				if (!_dp_lanes_ok(status, BIT(0)))
					break;

				eq_ok = _dp_lanes_ok(status, BIT(0) | BIT(1) | BIT(2)) && (status[2] & BIT(0));
				if (!eq_ok)
					_dp_take_adjustments(status);
			}
		}

		link.pattern = 0;
		_dp_apply_training();

		if (eq_ok)
			return 0;

		if (link.bw == DP_BW_5_4)
			link.bw = DP_BW_2_7;
		else if (link.bw == DP_BW_2_7)
			link.bw = DP_BW_1_62;
		else
			return 1;
	}
}

static void _dp_term_calibrate()
{
	u32 adj = 0;

	_sor_rmw(SOR_DP_PADCTL0, PADCTL_PAD_CAL_PD, 0);
	_sor_rmw(SOR_PLL1, 0, PLL1_TMDS_TERM);

	for (u32 mask = 8; mask; mask >>= 1)
	{
		adj |= mask;
		_sor_rmw(SOR_PLL1, PLL1_TERMADJ_MASK, PLL1_TERMADJ(adj));
		usleep(150);
		if (_sor_rd(SOR_PLL1) & PLL1_TERM_COMPOUT)
			adj &= ~mask;
	}

	_sor_rmw(SOR_PLL1, PLL1_TERMADJ_MASK, PLL1_TERMADJ(adj));
	_sor_rmw(SOR_DP_PADCTL0, 0, PADCTL_PAD_CAL_PD);
}

// Transfer unit size and blanking symbols.
static void _dp_apply_config()
{
	const u64 f = 100000;
	const u64 link_rate = (u64)link.bw * 27000 * 1000;
	const u64 pclk = (u64)MODE_PCLK_KHZ * 1000;
	const u32 bpp = 24;

	u64 ratio = (pclk * bpp * f) / (link_rate * 8 * link.lanes);
	u64 num_clocks = (link_rate * MODE_WIDTH) / pclk;

	u32 best_tu = 64, best_count = 0, best_frac = 0, best_pol = 0;
	u64 best_error = 64 * f;

	for (u32 tu = 64; tu >= 32; tu--)
	{
		u64 active_sym = ratio * tu;
		u64 active_count = (active_sym / f) * f;
		u64 frac = active_sym - active_count;
		u32 pol = 0, active_frac = 0;

		if (frac >= f / 2)
		{
			pol = 1;
			frac = f - frac;
		}

		if (frac)
		{
			frac = (f * f) / frac;
			if (frac <= 15 * f)
			{
				active_frac = frac / f;
				if (pol)
					active_frac++;
			}
			else
				active_frac = pol ? 1 : 15;
		}

		if (active_frac == 1)
			pol = 0;

		u64 approx;
		if (pol)
			approx = active_frac ? (active_count + (active_frac * (f - 1)) * f) / (active_frac * f) : active_count + f;
		else
			approx = active_frac ? active_count + f / active_frac : active_count;

		s64 error = ((s64)active_sym - (s64)approx) / (s64)tu * (s64)num_clocks;
		u64 abs_error = error < 0 ? -error : error;

		if (error <= 0 && abs_error < best_error)
		{
			best_count = active_count / f;
			best_pol = pol;
			best_frac = active_frac;
			best_error = abs_error;
			best_tu = tu;

			if (!error)
				break;
		}
	}

	if (!best_frac)
	{
		if (!best_pol)
			best_count--;
		best_pol = 0;
		best_frac = 1;
	}

	u64 watermark = (ratio * best_tu * (f - ratio)) / f;
	watermark = (watermark + best_error) / f + bpp / 8 + 2;
	if (watermark > 30)
		watermark = 30;

	u32 hblank = (((MODE_HTOTAL - MODE_WIDTH) - 7) * link_rate) / pclk;
	if (link.enhanced)
		hblank -= 3;
	hblank -= 12 / link.lanes;

	u32 vblank = ((MODE_WIDTH - 25) * link_rate) / pclk;
	vblank -= 36 / link.lanes + 4;

	_sor_rmw(SOR_DP_LINKCTL0, LINKCTL_TU_SIZE_MASK, LINKCTL_TU_SIZE(best_tu));
	// Keep the reset defaults in the upper bits, only touch these fields.
	_sor_rmw(SOR_DP_CONFIG0, CONFIG_WATERMARK(0x3F) | CONFIG_ACTIVE_COUNT(0x7F) | CONFIG_ACTIVE_FRAC(0xF) | CONFIG_ACTIVE_SYM_POL,
		CONFIG_WATERMARK(watermark) | CONFIG_ACTIVE_COUNT(best_count) | CONFIG_ACTIVE_FRAC(best_frac) |
		(best_pol ? CONFIG_ACTIVE_SYM_POL : 0) | CONFIG_ACTIVE_SYM_EN | CONFIG_DISPARITY_NEG);
	_sor_rmw(SOR_DP_AUDIO_HBLANK_SYMS, 0xFFFF, hblank & 0xFFFF);
	_sor_rmw(SOR_DP_AUDIO_VBLANK_SYMS, 0xFFFF, vblank & 0xFFFF);
}

static void _dp_mode_set()
{
	_sor_rmw(SOR_STATE1, STATE_PIXELDEPTH_MASK | STATE_CRC_MODE_MASK | STATE_OWNER_MASK | STATE_HSYNCPOL | STATE_VSYNCPOL,
		STATE_PIXELDEPTH_24_444 | STATE_CRC_MODE_COMPLETE | (DC_PIPE + 1));

	u32 vse = MODE_VSYNC - 1;
	u32 hse = MODE_HSYNC - 1;
	u32 vbe = vse + MODE_VBP;
	u32 hbe = hse + MODE_HBP;

	_sor_wr(SOR_HEAD_STATE1 + DC_PIPE, (MODE_VTOTAL << 16) | MODE_HTOTAL);
	_sor_wr(SOR_HEAD_STATE2 + DC_PIPE, (vse << 16) | hse);
	_sor_wr(SOR_HEAD_STATE3 + DC_PIPE, (vbe << 16) | hbe);
	_sor_wr(SOR_HEAD_STATE4 + DC_PIPE, ((vbe + MODE_HEIGHT) << 16) | (hbe + MODE_WIDTH));
	_sor_wr(SOR_HEAD_STATE5 + DC_PIPE, 1);
}

static void _sor_update(u32 reg)
{
	_sor_wr(reg, 0);
	_sor_wr(reg, 1);
	_sor_wr(reg, 0);
}

int dp_init(u32 max_lanes, void *fb)
{
	bool tegra_t210 = hw_get_chip_id() == GP_HIDREV_MAJOR_T210;

	if (_dp_power_on() || _dp_aux_init(tegra_t210))
		goto error;

	if (_dp_probe(max_lanes))
		goto error;

	// Pixel clock on PLLD2: 38.4 * (23 + 1/2 - 2432/8192) / 6 = 148.5 MHz.
	if (clock_enable_plld2(23, 5, 0xF680, tegra_t210))
		goto error;
	clock_enable_disp2();
	_dp_dc_init(fb);

	// SOR1 starts on the safe clock.
	clock_enable_sor1();
	usleep(2000);

	_sor_rmw(SOR_PLL2, PLL2_BANDGAP_POWERDOWN, 0);
	usleep(40);
	_sor_rmw(SOR_PLL3, 0, PLL3_PLL_VDD_MODE_3V3);
	_sor_rmw(SOR_PLL0, PLL0_VCOPD | PLL0_PWR, 0);
	_sor_rmw(SOR_PLL2, PLL2_SEQ_PLLCAPPD_FORCE, PLL2_SEQ_PLLCAPPD);
	usleep(400);
	_sor_rmw(SOR_PLL2, PLL2_POWERDOWN_OVERRIDE | PLL2_PORT_POWERDOWN, 0);
	_sor_rmw(SOR_CLK_CNTRL, CLK_DP_CLK_SEL_MASK, CLK_DP_CLK_SEL_DIFF_DP);
	usleep(400);

	_sor_rmw(SOR_DP_SPARE0, SPARE_PANEL_INTERNAL, SPARE_SEQ_ENABLE);
	_sor_wr(SOR_LVDS, 0);
	_sor_rmw(SOR_PLL0, PLL0_ICHPMP_MASK | PLL0_VCOCAP_MASK, PLL0_ICHPMP(1) | PLL0_VCOCAP(3) | PLL0_RESISTOR_EXT);

	u32 xbar = 0;
	for (u32 i = 0; i < 5; i++)
		xbar |= (xbar_cfg[i] << (i * 3 + 2)) | (i << (i * 3 + 17));
	_sor_wr(SOR_XBAR_POL, 0);
	_sor_wr(SOR_XBAR_CTRL, xbar);

	// Move SOR1 to its pad clock, then feed it the pixel clock from PLLD2.
	CLOCK(CLK_RST_CONTROLLER_CLK_ENB_X_CLR) = BIT(CLK_X_SOR1);
	CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SOR1) = (CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SOR1) & ~(3 << 14)) | (1 << 14);
	CLOCK(CLK_RST_CONTROLLER_CLK_ENB_X_SET) = BIT(CLK_X_SOR1);
	CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SOR1) = (5 << 29) | (1 << 14);

	// Program the crossbar and charge pump again now that SOR1 runs on its pad clock.
	if (_sor_rd(SOR_XBAR_CTRL) != xbar || ((_sor_rd(SOR_PLL0) >> 24) & 0xF) != 1)
	{
		_sor_rmw(SOR_PLL0, PLL0_ICHPMP_MASK | PLL0_VCOCAP_MASK, PLL0_ICHPMP(1) | PLL0_VCOCAP(3) | PLL0_RESISTOR_EXT);
		_sor_wr(SOR_XBAR_POL, 0);
		_sor_wr(SOR_XBAR_CTRL, xbar);
	}

	_sor_rmw(SOR_STATE1, STATE_PROTOCOL_MASK, STATE_PROTOCOL_DP_A);
	_sor_rmw(SOR_DP_LINKCTL0, 0, LINKCTL_ENABLE);

	_dp_term_calibrate();

	if (link.rev >= 0x11)
	{
		_dpcd_writeb(DPCD_SET_POWER, 1);
		usleep(2000);
	}

	if (_dp_train())
		goto error;

	_dp_apply_config();
	_dp_mode_set();
	_sor_update(SOR_STATE0);

	_sor_rmw(SOR_PWR, 0, PWR_TRIGGER | PWR_NORMAL_STATE_PU);
	_sor_poll(SOR_PWR, PWR_TRIGGER, 0, 250000);

	_sor_rmw(SOR_SUPER_STATE1, 0, SUPER_STATE_HEAD_AWAKE | SUPER_STATE_MODE_NORMAL);
	_sor_update(SOR_SUPER_STATE0);
	_sor_rmw(SOR_SUPER_STATE1, 0, SUPER_STATE_ATTACHED);
	_sor_update(SOR_SUPER_STATE0);
	_sor_poll(SOR_TEST, TEST_ATTACHED, TEST_ATTACHED, 250000);

	DC_B(DC_DISP_DISP_WIN_OPTIONS) |= SOR1_ENABLE;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_UPDATE;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_ACT_REQ;

	if (_sor_poll(SOR_TEST, TEST_HEAD_MODE_MASK, TEST_HEAD_MODE_AWAKE, 250000))
		goto error;

	dp_enabled = true;

	return 0;

error:
	dp_end();

	return 1;
}

void dp_set_framebuffer(void *fb)
{
	if (!dp_enabled)
		return;

	// Swap during vertical blanking.
	DC_B(DC_CMD_INT_STATUS) = DC_CMD_INT_V_BLANK_INT;
	u32 start = get_tmr_us();
	while (!(DC_B(DC_CMD_INT_STATUS) & DC_CMD_INT_V_BLANK_INT))
		if (get_tmr_us() - start > 20000)
			break;

	DC_B(DC_CMD_DISPLAY_WINDOW_HEADER) = WINDOW_A_SELECT;
	DC_B(DC_WINBUF_START_ADDR) = (u32)(uptr)fb;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_UPDATE  | WIN_A_UPDATE;
	DC_B(DC_CMD_STATE_CONTROL) = GENERAL_ACT_REQ | WIN_A_ACT_REQ;
}

void dp_end()
{
	dp_enabled = false;

	// Stop scanout before the clocks go away.
	if (CLOCK(CLK_RST_CONTROLLER_CLK_OUT_ENB_L) & BIT(CLK_L_DISP2))
	{
		DC_B(DC_DISP_DISP_WIN_OPTIONS) = 0;
		DC_B(DC_CMD_DISPLAY_COMMAND) = DISP_CTRL_MODE_STOP;
		DC_B(DC_CMD_STATE_CONTROL) = GENERAL_UPDATE;
		DC_B(DC_CMD_STATE_CONTROL) = GENERAL_ACT_REQ;
	}

	if (CLOCK(CLK_RST_CONTROLLER_CLK_OUT_ENB_X) & BIT(CLK_X_SOR1))
		_sor_rmw(SOR_DP_PADCTL0, PADCTL_PD_TXD_ALL | PADCTL_TX_PU_ENABLE, 0);

	if (CLOCK(CLK_RST_CONTROLLER_CLK_OUT_ENB_Y) & BIT(CLK_Y_DPAUX1))
		_aux_wr(DPAUX_HYBRID_SPARE, _aux_rd(DPAUX_HYBRID_SPARE) | SPARE_PAD_POWER_DOWN);

	clock_disable_sor1();
	clock_disable_disp2();
	clock_disable_dpaux1();
	clock_disable_plld2();
	clock_disable_plldp();
}

bool dp_is_enabled()
{
	return dp_enabled;
}

// Checks every lane for clock recovery, equalization, symbol lock and interlane alignment.
bool dp_link_ok()
{
	u8 status[3];
	if (!dp_enabled || _dpcd_read(DPCD_LANE0_1_STATUS, status, sizeof(status)))
		return false;

	return _dp_lanes_ok(status, BIT(0) | BIT(1) | BIT(2)) && (status[2] & BIT(0));
}
