// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2015 MediaTek Inc.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/component.h>
#include <linux/iopoll.h>
#include <linux/irq.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/phy/phy.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/reset.h>
#include <linux/units.h>

#include <video/mipi_display.h>
#include <video/videomode.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_bridge.h>
#include <drm/drm_bridge_connector.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_of.h>
#include <drm/drm_panel.h>
#include <drm/drm_print.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_simple_kms_helper.h>

#include "mtk_ddp_comp.h"
#include "mtk_disp_drv.h"
#include "mtk_drm_drv.h"

#define DSI_START		0x00
#define VM_CMD_START			BIT(16)

#define DSI_INTEN		0x08

#define DSI_INTSTA		0x0c
#define LPRX_RD_RDY_INT_FLAG		BIT(0)
#define CMD_DONE_INT_FLAG		BIT(1)
#define TE_RDY_INT_FLAG			BIT(2)
#define VM_DONE_INT_FLAG		BIT(3)
#define EXT_TE_RDY_INT_FLAG		BIT(4)
#define FRAME_DONE_INT_FLAG		BIT(4)
#define VM_CMD_DONE_INT_FLAG		BIT(5)
#define DSI_BUSY			BIT(31)

#define DSI_CON_CTRL		0x10
#define DSI_RESET			BIT(0)
#define DSI_EN				BIT(1)
#define DPHY_RESET			BIT(2)
#define DSI_DUAL_EN			BIT(4)

#define DSI_MODE_CTRL		0x14
#define MODE				(3)
#define CMD_MODE			0
#define SYNC_PULSE_MODE			1
#define SYNC_EVENT_MODE			2
#define BURST_MODE			3
#define FRM_MODE			BIT(16)
#define MIX_MODE			BIT(17)

#define DSI_TXRX_CTRL		0x18
#define VC_NUM				BIT(1)
#define LANE_NUM			GENMASK(5, 2)
#define DIS_EOT				BIT(6)
#define NULL_EN				BIT(7)
#define TE_FREERUN			BIT(8)
#define EXT_TE_EN			BIT(9)
#define EXT_TE_EDGE			BIT(10)
#define MAX_RTN_SIZE			GENMASK(15, 12)
#define HSTX_CKLP_EN			BIT(16)

#define DSI_PSCTRL		0x1c
#define DSI_PS_WC			GENMASK(13, 0)
#define DSI_PS_SEL			GENMASK(19, 16)
#define PACKED_PS_16BIT_RGB565		0
#define PACKED_PS_18BIT_RGB666		1
#define LOOSELY_PS_24BIT_RGB666		2
#define PACKED_PS_24BIT_RGB888		3
#define COMPRESSED_PS_DSC		5

#define DSI_VSA_NL		0x20
#define DSI_VBP_NL		0x24
#define DSI_VFP_NL		0x28
#define DSI_VACT_NL		0x2C
#define VACT_NL				GENMASK(14, 0)
#define DSI_SIZE_CON		0x38
#define DSI_HEIGHT				GENMASK(30, 16)
#define DSI_WIDTH				GENMASK(14, 0)
#define DSI_HSA_WC		0x50
#define DSI_HBP_WC		0x54
#define DSI_HFP_WC		0x58
#define HFP_HS_VB_PS_WC		GENMASK(30, 16)
#define HFP_HS_EN			BIT(31)

#define DSI_CMDQ_SIZE		0x60
#define CMDQ_SIZE			0x3f
#define CMDQ_SIZE_SEL		BIT(15)

#define DSI_HSTX_CKL_WC		0x64
#define HSTX_CKL_WC			GENMASK(15, 2)

#define DSI_RX_DATA0		0x74
#define DSI_RX_DATA1		0x78
#define DSI_RX_DATA2		0x7c
#define DSI_RX_DATA3		0x80

#define DSI_RACK		0x84
#define RACK				BIT(0)

#define DSI_PHY_LCPAT		0x100
#define LC_PAT_DPHY			0x55

#define DSI_PHY_LCCON		0x104
#define LC_HS_TX_EN			BIT(0)
#define LC_ULPM_EN			BIT(1)
#define LC_WAKEUP_EN			BIT(2)

#define DSI_PHY_LD0CON		0x108
#define LD0_HS_TX_EN			BIT(0)
#define LD0_ULPM_EN			BIT(1)
#define LD0_WAKEUP_EN			BIT(2)

#define DSI_PHY_TIMECON0	0x110
#define LPX				GENMASK(7, 0)
#define HS_PREP				GENMASK(15, 8)
#define HS_ZERO				GENMASK(23, 16)
#define HS_TRAIL			GENMASK(31, 24)

#define DSI_PHY_TIMECON1	0x114
#define TA_GO				GENMASK(7, 0)
#define TA_SURE				GENMASK(15, 8)
#define TA_GET				GENMASK(23, 16)
#define DA_HS_EXIT			GENMASK(31, 24)

#define DSI_PHY_TIMECON2	0x118
#define CONT_DET			GENMASK(7, 0)
#define DA_HS_SYNC			GENMASK(15, 8)
#define CLK_ZERO			GENMASK(23, 16)
#define CLK_TRAIL			GENMASK(31, 24)

#define DSI_PHY_TIMECON3	0x11c
#define CLK_HS_PREP			GENMASK(7, 0)
#define CLK_HS_POST			GENMASK(15, 8)
#define CLK_HS_EXIT			GENMASK(23, 16)

#define DSI_RESERVED		0xf0
#define VDE_BLOCK_ULTRA			BIT(29)

#define DSI_DEBUG_SEL		0x170
#define MM_RST_SEL			BIT(10)

#define DSI_BUF_CON0		0x400
#define BUF_BUF_EN			BIT(0)
#define DSI_BUF_CON1		0x404
#define BUF_OUT_VALID_THRESH		GENMASK(14, 0)
#define DSI_TX_BUF_RW_TIMES	0x410
#define DSI_BUF_SODI_HIGH	0x414
#define DSI_BUF_SODI_LOW	0x418
#define DSI_BUF_PREULTRA_HIGH	0x424
#define DSI_BUF_PREULTRA_LOW	0x428
#define DSI_BUF_ULTRA_HIGH	0x42c
#define DSI_BUF_ULTRA_LOW	0x430
#define DSI_BUF_URGENT_HIGH	0x434
#define DSI_BUF_URGENT_LOW	0x438
#define BUF_THRESHOLD			GENMASK(19, 0)

/* DSI_VM_CMD_CON */
#define VM_CMD_EN			BIT(0)
#define VM_LONG_PACKET			BIT(1)
#define TS_VFP_EN			BIT(5)
#define VM_CMD_DATA_ID			GENMASK(15, 8)
#define VM_CMD_DATA_0			GENMASK(23, 16)
#define VM_CMD_DATA_1			GENMASK(31, 24)

/* From the start of DSI_VM_CMD_CON, for a long packet */
#define DSI_VM_CMD_DATA		0x8
#define VM_CMD_MAX_LEN		64

/* DSI_SHADOW_DEBUG */
#define FORCE_COMMIT			BIT(0)
#define BYPASS_SHADOW			BIT(1)

/* CMDQ related bits */
#define CONFIG				GENMASK(7, 0)
#define SHORT_PACKET			0
#define LONG_PACKET			2
#define BTA				BIT(2)
#define HSTX				BIT(3)
#define DATA_ID				GENMASK(15, 8)
#define DATA_0				GENMASK(23, 16)
#define DATA_1				GENMASK(31, 24)

#define NS_TO_CYCLE(n, c)    ((n) / (c) + (((n) % (c)) ? 1 : 0))

#define MTK_DSI_HOST_IS_READ(type) \
	((type == MIPI_DSI_GENERIC_READ_REQUEST_0_PARAM) || \
	(type == MIPI_DSI_GENERIC_READ_REQUEST_1_PARAM) || \
	(type == MIPI_DSI_GENERIC_READ_REQUEST_2_PARAM) || \
	(type == MIPI_DSI_DCS_READ))

struct mtk_phy_timing {
	u32 lpx;
	u32 da_hs_prepare;
	u32 da_hs_zero;
	u32 da_hs_trail;

	u32 ta_go;
	u32 ta_sure;
	u32 ta_get;
	u32 da_hs_exit;

	u32 clk_hs_zero;
	u32 clk_hs_trail;

	u32 clk_hs_prepare;
	u32 clk_hs_post;
	u32 clk_hs_exit;
};

struct phy;

/**
 * struct mtk_dsi_tx_buf_data - The TX buffer of the newer DSI hosts
 * @sram_lines:  Size of the SRAM of the buffer
 * @sram_unit:   Bytes in a line of the SRAM
 * @buffer_unit: Bytes the thresholds count in
 * @read_width:  Bytes the host reads from the buffer at a time
 * @urgent_lo_us: Time left in the buffer when the low urgent signal goes off
 * @urgent_hi_us: The same for the high urgent signal
 */
struct mtk_dsi_tx_buf_data {
	u16 sram_lines;
	u8 sram_unit;
	u8 buffer_unit;
	u8 read_width;
	u8 urgent_lo_us;
	u8 urgent_hi_us;
};

struct mtk_dsi_driver_data {
	const u32 reg_cmdq_off;
	const u32 reg_vm_cmd_off;
	const u32 reg_shadow_dbg_off;
	bool has_shadow_ctl;
	bool has_size_ctl;
	bool cmdq_long_packet_ctl;
	bool support_per_frame_lp;
	/* Round the horizontal porches up to whole words of four bytes */
	bool word_aligned_porches;
	/*
	 * Poll for the end of everything like the vendor does, and leave the interrupt
	 * off: it can come with the video running, when BUSY stays set, and a bootloader
	 * can leave it pending. The registers only answer while the host is on, so
	 * nothing may touch them before.
	 */
	bool polled;
	/* Send commands in the vertical front porch instead of stopping the video */
	bool video_mode_cmds;
	/* Compute the D-PHY timing and the buffer marks from this rate, not the real one */
	u16 nominal_rate_mhz;
	/* Leave the shadow registers in use, whatever the bootloader did */
	bool keep_shadow;
	const struct mtk_dsi_tx_buf_data *tx_buf;
};

struct mtk_dsi {
	struct device *dev;
	struct mipi_dsi_host host;
	struct drm_encoder encoder;
	struct drm_bridge bridge;
	struct drm_bridge *next_bridge;
	struct drm_connector *connector;
	struct drm_dsc_config *dsc;
	struct phy *phy;

	/* The second link of a dual-link panel, set on the first link */
	struct mtk_dsi *second_link;
	/* This is the second link: the first one runs it, and has the encoder */
	bool is_second_link;

	void __iomem *regs;

	struct clk *engine_clk;
	struct clk *digital_clk;
	struct clk *hs_clk;

	u32 data_rate;
	/* Lane rate the panel asks for */
	unsigned long hs_rate;

	unsigned long mode_flags;
	enum mipi_dsi_pixel_format format;
	unsigned int lanes;
	struct videomode vm;
	struct mtk_phy_timing phy_timing;
	int refcount;
	bool enabled;
	bool lanes_ready;
	/* The bridge has both links on: it only turns them off then */
	bool links_up;
	int irq;
	u32 irq_data;
	wait_queue_head_t irq_wait_queue;
	const struct mtk_dsi_driver_data *driver_data;
};

static inline struct mtk_dsi *bridge_to_dsi(struct drm_bridge *b)
{
	return container_of(b, struct mtk_dsi, bridge);
}

static inline struct mtk_dsi *host_to_dsi(struct mipi_dsi_host *h)
{
	return container_of(h, struct mtk_dsi, host);
}

static void mtk_dsi_mask(struct mtk_dsi *dsi, u32 offset, u32 mask, u32 data)
{
	u32 temp = readl(dsi->regs + offset);

	writel((temp & ~mask) | (data & mask), dsi->regs + offset);
}

/*
 * The way the vendor gets the timing of the N4 and N5 hosts. It takes the rate
 * its panel asks for, 1004 Mbps, not the one the PLL gets, so this has the cycle
 * of that rate instead of the real one. The upper limit of hs_prep is then off
 * by 5 ns, and the panel is known to work with these values.
 */
static void mtk_dsi_phy_timconfig_nominal(struct mtk_dsi *dsi)
{
	struct mtk_phy_timing *timing = &dsi->phy_timing;
	u32 rate_mhz = dsi->driver_data->nominal_rate_mhz;
	u32 ui = max_t(u32, 1000 / rate_mhz, 1);
	u32 cycle = 8000 / rate_mhz;
	u32 clk_prep = NS_TO_CYCLE(64, cycle);
	u32 clk_zero = NS_TO_CYCLE(350, cycle);
	u32 hs_prep = NS_TO_CYCLE(64 + 5 * ui, cycle) + 1;
	u32 hs_zero = NS_TO_CYCLE(200 + 10 * ui, cycle);
	u32 lpx = NS_TO_CYCLE(75, cycle) + 1;

	timing->lpx = lpx + lpx % 2;
	timing->da_hs_prepare = max(hs_prep + hs_prep % 2, 6U);
	/* Before the rounding up of hs_prep */
	timing->da_hs_zero = hs_zero > hs_prep ? hs_zero - hs_prep : hs_zero;
	timing->da_hs_trail = max(NS_TO_CYCLE(9 * ui, cycle),
				  NS_TO_CYCLE(80 + 5 * ui, cycle));

	/* Before the rounding up of lpx */
	timing->ta_go = 4 * lpx;
	timing->ta_sure = 3 * lpx / 2;
	timing->ta_get = 5 * lpx;
	timing->da_hs_exit = (NS_TO_CYCLE(125, cycle) + 1) | 1;

	timing->clk_hs_prepare = clk_prep;
	timing->clk_hs_zero = clk_zero > clk_prep ? clk_zero - clk_prep : clk_zero;
	timing->clk_hs_trail = NS_TO_CYCLE(80, cycle);
	timing->clk_hs_exit = NS_TO_CYCLE(125, cycle) + 1;
	timing->clk_hs_post = NS_TO_CYCLE(90 + 52 * ui, cycle);

	/* The pattern of the clock lane: the vendor always writes it for these hosts */
	writel(LC_PAT_DPHY, dsi->regs + DSI_PHY_LCPAT);
}

static void mtk_dsi_phy_timconfig(struct mtk_dsi *dsi)
{
	u32 timcon0, timcon1, timcon2, timcon3;
	u32 data_rate_mhz = DIV_ROUND_UP(dsi->data_rate, HZ_PER_MHZ);
	struct mtk_phy_timing *timing = &dsi->phy_timing;
	u32 cont_det = 0;

	if (dsi->driver_data->nominal_rate_mhz) {
		mtk_dsi_phy_timconfig_nominal(dsi);
		cont_det = 3;
		goto write_timing;
	}

	timing->lpx = (60 * data_rate_mhz / (8 * 1000)) + 1;
	timing->da_hs_prepare = (80 * data_rate_mhz + 4 * 1000) / 8000;
	timing->da_hs_zero = (170 * data_rate_mhz + 10 * 1000) / 8000 + 1 -
			     timing->da_hs_prepare;
	timing->da_hs_trail = timing->da_hs_prepare + 1;

	timing->ta_go = 4 * timing->lpx - 2;
	timing->ta_sure = timing->lpx + 2;
	timing->ta_get = 4 * timing->lpx;
	timing->da_hs_exit = 2 * timing->lpx + 1;

	timing->clk_hs_prepare = 70 * data_rate_mhz / (8 * 1000);
	timing->clk_hs_post = timing->clk_hs_prepare + 8;
	timing->clk_hs_trail = timing->clk_hs_prepare;
	timing->clk_hs_zero = timing->clk_hs_trail * 4;
	timing->clk_hs_exit = 2 * timing->clk_hs_trail;

write_timing:
	timcon0 = FIELD_PREP(LPX, timing->lpx) |
		  FIELD_PREP(HS_PREP, timing->da_hs_prepare) |
		  FIELD_PREP(HS_ZERO, timing->da_hs_zero) |
		  FIELD_PREP(HS_TRAIL, timing->da_hs_trail);

	timcon1 = FIELD_PREP(TA_GO, timing->ta_go) |
		  FIELD_PREP(TA_SURE, timing->ta_sure) |
		  FIELD_PREP(TA_GET, timing->ta_get) |
		  FIELD_PREP(DA_HS_EXIT, timing->da_hs_exit);

	timcon2 = FIELD_PREP(CONT_DET, cont_det) |
		  FIELD_PREP(DA_HS_SYNC, 1) |
		  FIELD_PREP(CLK_ZERO, timing->clk_hs_zero) |
		  FIELD_PREP(CLK_TRAIL, timing->clk_hs_trail);

	timcon3 = FIELD_PREP(CLK_HS_PREP, timing->clk_hs_prepare) |
		  FIELD_PREP(CLK_HS_POST, timing->clk_hs_post) |
		  FIELD_PREP(CLK_HS_EXIT, timing->clk_hs_exit);

	writel(timcon0, dsi->regs + DSI_PHY_TIMECON0);
	writel(timcon1, dsi->regs + DSI_PHY_TIMECON1);
	writel(timcon2, dsi->regs + DSI_PHY_TIMECON2);
	writel(timcon3, dsi->regs + DSI_PHY_TIMECON3);
}

static void mtk_dsi_enable(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DSI_EN, DSI_EN);
}

static void mtk_dsi_disable(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DSI_EN, 0);
}

static void mtk_dsi_reset_engine(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DSI_RESET, DSI_RESET);
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DSI_RESET, 0);
}

static void mtk_dsi_reset_dphy(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DPHY_RESET, DPHY_RESET);
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DPHY_RESET, 0);
}

/* The second link starts and stops along with the first one */
static void mtk_dsi_dual_enable(struct mtk_dsi *dsi, bool enable)
{
	mtk_dsi_mask(dsi, DSI_CON_CTRL, DSI_DUAL_EN, enable ? DSI_DUAL_EN : 0);
}

static void mtk_dsi_clk_ulp_mode_enter(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_HS_TX_EN, 0);
	mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_ULPM_EN, 0);
}

static void mtk_dsi_clk_ulp_mode_leave(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_ULPM_EN, 0);
	mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_WAKEUP_EN, LC_WAKEUP_EN);
	mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_WAKEUP_EN, 0);
}

static void mtk_dsi_lane0_ulp_mode_enter(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_PHY_LD0CON, LD0_HS_TX_EN, 0);
	mtk_dsi_mask(dsi, DSI_PHY_LD0CON, LD0_ULPM_EN, 0);
}

static void mtk_dsi_lane0_ulp_mode_leave(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, DSI_PHY_LD0CON, LD0_ULPM_EN, 0);
	mtk_dsi_mask(dsi, DSI_PHY_LD0CON, LD0_WAKEUP_EN, LD0_WAKEUP_EN);
	mtk_dsi_mask(dsi, DSI_PHY_LD0CON, LD0_WAKEUP_EN, 0);
}

static bool mtk_dsi_clk_hs_state(struct mtk_dsi *dsi)
{
	return readl(dsi->regs + DSI_PHY_LCCON) & LC_HS_TX_EN;
}

static void mtk_dsi_clk_hs_mode(struct mtk_dsi *dsi, bool enter)
{
	if (enter && !mtk_dsi_clk_hs_state(dsi))
		mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_HS_TX_EN, LC_HS_TX_EN);
	else if (!enter && mtk_dsi_clk_hs_state(dsi))
		mtk_dsi_mask(dsi, DSI_PHY_LCCON, LC_HS_TX_EN, 0);
}

static void mtk_dsi_set_mode(struct mtk_dsi *dsi)
{
	u32 vid_mode = CMD_MODE;

	if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO) {
		if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO_BURST)
			vid_mode = BURST_MODE;
		else if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO_SYNC_PULSE)
			vid_mode = SYNC_PULSE_MODE;
		else
			vid_mode = SYNC_EVENT_MODE;
	}

	writel(vid_mode, dsi->regs + DSI_MODE_CTRL);
}

static void mtk_dsi_set_vm_cmd(struct mtk_dsi *dsi)
{
	mtk_dsi_mask(dsi, dsi->driver_data->reg_vm_cmd_off, VM_CMD_EN, VM_CMD_EN);
	mtk_dsi_mask(dsi, dsi->driver_data->reg_vm_cmd_off, TS_VFP_EN, TS_VFP_EN);
}

static void mtk_dsi_rxtx_control(struct mtk_dsi *dsi)
{
	u32 regval, tmp_reg = 0;
	u8 i;

	/* Number of DSI lanes (max 4 lanes), each bit enables one DSI lane. */
	for (i = 0; i < dsi->lanes; i++)
		tmp_reg |= BIT(i);

	regval = FIELD_PREP(LANE_NUM, tmp_reg);

	if (dsi->mode_flags & MIPI_DSI_CLOCK_NON_CONTINUOUS)
		regval |= HSTX_CKLP_EN;

	if (dsi->mode_flags & MIPI_DSI_MODE_NO_EOT_PACKET)
		regval |= DIS_EOT;

	writel(regval, dsi->regs + DSI_TXRX_CTRL);
}

static void mtk_dsi_ps_control_dsc(struct mtk_dsi *dsi, bool config_vact)
{
	const struct mtk_dsi_driver_data *data = dsi->driver_data;
	const short dsi_buf_bpp = 3;
	u32 ps_wc;

	/* Word count */
	ps_wc = FIELD_PREP(DSI_PS_WC, dsi->dsc->slice_count * dsi->dsc->slice_chunk_size);

	if (config_vact) {
		writel(FIELD_PREP(VACT_NL, dsi->vm.vactive),
		       dsi->regs + DSI_VACT_NL);
		writel(ps_wc, dsi->regs + DSI_HSTX_CKL_WC);
	}

	/* Always use DSC Pixel Stream type */
	writel(ps_wc | FIELD_PREP(DSI_PS_SEL, COMPRESSED_PS_DSC),
	       dsi->regs + DSI_PSCTRL);

	if (data->has_size_ctl)
		writel(FIELD_PREP(DSI_HEIGHT, dsi->vm.vactive) |
		       FIELD_PREP(DSI_WIDTH, (ps_wc + dsi_buf_bpp - 1) / dsi_buf_bpp),
		       dsi->regs + DSI_SIZE_CON);
}

static void mtk_dsi_ps_control_uncompressed(struct mtk_dsi *dsi, bool config_vact)
{
	u32 dsi_buf_bpp, ps_val, ps_wc, size_val, vact_nl;

	if (dsi->format == MIPI_DSI_FMT_RGB565)
		dsi_buf_bpp = 2;
	else
		dsi_buf_bpp = 3;

	/* Word count */
	ps_wc = FIELD_PREP(DSI_PS_WC, dsi->vm.hactive * dsi_buf_bpp);
	ps_val = ps_wc;

	/* Pixel Stream type */
	switch (dsi->format) {
	default:
		fallthrough;
	case MIPI_DSI_FMT_RGB888:
		ps_val |= FIELD_PREP(DSI_PS_SEL, PACKED_PS_24BIT_RGB888);
		break;
	case MIPI_DSI_FMT_RGB666:
		ps_val |= FIELD_PREP(DSI_PS_SEL, LOOSELY_PS_24BIT_RGB666);
		break;
	case MIPI_DSI_FMT_RGB666_PACKED:
		ps_val |= FIELD_PREP(DSI_PS_SEL, PACKED_PS_18BIT_RGB666);
		break;
	case MIPI_DSI_FMT_RGB565:
		ps_val |= FIELD_PREP(DSI_PS_SEL, PACKED_PS_16BIT_RGB565);
		break;
	}

	if (config_vact) {
		vact_nl = FIELD_PREP(VACT_NL, dsi->vm.vactive);
		writel(vact_nl, dsi->regs + DSI_VACT_NL);
		writel(ps_wc, dsi->regs + DSI_HSTX_CKL_WC);
	}
	writel(ps_val, dsi->regs + DSI_PSCTRL);

	if (dsi->driver_data->has_size_ctl) {
		size_val = FIELD_PREP(DSI_HEIGHT, dsi->vm.vactive);
		size_val |= FIELD_PREP(DSI_WIDTH, dsi->vm.hactive);

		writel(size_val, dsi->regs + DSI_SIZE_CON);
	}
}

static void mtk_dsi_ps_control(struct mtk_dsi *dsi, bool config_vact)
{
	if (dsi->dsc)
		mtk_dsi_ps_control_dsc(dsi, config_vact);
	else
		mtk_dsi_ps_control_uncompressed(dsi, config_vact);
}

static void mtk_dsi_config_vdo_timing_per_frame_lp(struct mtk_dsi *dsi)
{
	u32 horizontal_sync_active_byte;
	u32 horizontal_backporch_byte;
	u32 horizontal_frontporch_byte;
	u32 hfp_byte_adjust, v_active_adjust;
	u32 cklp_wc_min_adjust, cklp_wc_max_adjust;
	u32 dsi_tmp_buf_bpp;
	unsigned int da_hs_trail;
	unsigned int ps_wc, hs_vb_ps_wc;
	u32 v_active_roundup, hstx_cklp_wc;
	u32 hstx_cklp_wc_max, hstx_cklp_wc_min;
	struct videomode *vm = &dsi->vm;

	if (dsi->format == MIPI_DSI_FMT_RGB565)
		dsi_tmp_buf_bpp = 2;
	else
		dsi_tmp_buf_bpp = 3;

	da_hs_trail = dsi->phy_timing.da_hs_trail;
	if (dsi->dsc)
		ps_wc = dsi->dsc->slice_count * dsi->dsc->slice_chunk_size;
	else
		ps_wc = vm->hactive * dsi_tmp_buf_bpp;

	if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO_SYNC_PULSE) {
		horizontal_sync_active_byte =
			vm->hsync_len * dsi_tmp_buf_bpp - 10;
		horizontal_backporch_byte =
			vm->hback_porch * dsi_tmp_buf_bpp - 10;
		hfp_byte_adjust = 12;
		v_active_adjust = 32 + horizontal_sync_active_byte;
		cklp_wc_min_adjust = 12 + 2 + 4 + horizontal_sync_active_byte;
		cklp_wc_max_adjust = 20 + 6 + 4 + horizontal_sync_active_byte;
	} else {
		horizontal_sync_active_byte = vm->hsync_len * dsi_tmp_buf_bpp - 4;
		horizontal_backporch_byte = (vm->hback_porch + vm->hsync_len) *
			dsi_tmp_buf_bpp - 10;
		cklp_wc_min_adjust = 4;
		cklp_wc_max_adjust = 12 + 4 + 4;
		if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO_BURST) {
			hfp_byte_adjust = 18;
			v_active_adjust = 28;
		} else {
			hfp_byte_adjust = 12;
			v_active_adjust = 22;
		}
	}
	horizontal_frontporch_byte = vm->hfront_porch * dsi_tmp_buf_bpp - hfp_byte_adjust;
	v_active_roundup = (v_active_adjust + horizontal_backporch_byte + ps_wc +
			   horizontal_frontporch_byte) % dsi->lanes;
	if (v_active_roundup)
		horizontal_backporch_byte += dsi->lanes - v_active_roundup;
	hstx_cklp_wc_min = (DIV_ROUND_UP(cklp_wc_min_adjust, dsi->lanes) + da_hs_trail + 1)
			   * dsi->lanes / 6 - 1;
	hstx_cklp_wc_max = (DIV_ROUND_UP((cklp_wc_max_adjust + horizontal_backporch_byte +
			   ps_wc), dsi->lanes) + da_hs_trail + 1) * dsi->lanes / 6 - 1;

	hstx_cklp_wc = FIELD_PREP(HSTX_CKL_WC, (hstx_cklp_wc_min + hstx_cklp_wc_max) / 2);
	writel(hstx_cklp_wc, dsi->regs + DSI_HSTX_CKL_WC);

	hs_vb_ps_wc = ps_wc - (dsi->phy_timing.lpx + dsi->phy_timing.da_hs_exit +
		      dsi->phy_timing.da_hs_prepare + dsi->phy_timing.da_hs_zero + 2) * dsi->lanes;
	horizontal_frontporch_byte |= FIELD_PREP(HFP_HS_EN, 1) |
				      FIELD_PREP(HFP_HS_VB_PS_WC, hs_vb_ps_wc);

	writel(horizontal_sync_active_byte, dsi->regs + DSI_HSA_WC);
	writel(horizontal_backporch_byte, dsi->regs + DSI_HBP_WC);
	writel(horizontal_frontporch_byte, dsi->regs + DSI_HFP_WC);
}

/* The horizontal timing of the vendor's N4 and N5 hosts, in whole words */
static void mtk_dsi_config_vdo_timing_aligned(struct mtk_dsi *dsi)
{
	struct mtk_phy_timing *timing = &dsi->phy_timing;
	struct videomode *vm = &dsi->vm;
	u32 hsa_byte, hbp_byte, hfp_byte;
	u32 ps_wc, hs_vb_ps_wc;
	u32 bpp;

	bpp = dsi->format == MIPI_DSI_FMT_RGB565 ? 2 : 3;

	if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO_SYNC_PULSE) {
		hsa_byte = ALIGN(vm->hsync_len * bpp - 10, 4);
		hbp_byte = ALIGN(vm->hback_porch * bpp - 10, 4);
	} else {
		hsa_byte = ALIGN(vm->hsync_len * bpp - 4, 4);
		hbp_byte = ALIGN((vm->hback_porch + vm->hsync_len) * bpp - 10, 4);
	}
	hfp_byte = ALIGN(vm->hfront_porch * bpp - 12, 4);

	if (dsi->dsc)
		ps_wc = dsi->dsc->slice_count * dsi->dsc->slice_chunk_size;
	else
		ps_wc = vm->hactive * bpp;

	hs_vb_ps_wc = ps_wc - (timing->lpx + timing->da_hs_exit +
			       timing->da_hs_prepare + timing->da_hs_zero + 2) *
			      dsi->lanes;

	writel(hsa_byte, dsi->regs + DSI_HSA_WC);
	writel(hbp_byte, dsi->regs + DSI_HBP_WC);
	writel(hfp_byte | FIELD_PREP(HFP_HS_EN, 1) |
	       FIELD_PREP(HFP_HS_VB_PS_WC, hs_vb_ps_wc),
	       dsi->regs + DSI_HFP_WC);
}

static void mtk_dsi_config_vdo_timing_per_line_lp(struct mtk_dsi *dsi)
{
	u32 horizontal_sync_active_byte;
	u32 horizontal_backporch_byte;
	u32 horizontal_frontporch_byte;
	u32 horizontal_front_back_byte;
	u32 data_phy_cycles_byte;
	u32 dsi_tmp_buf_bpp, data_phy_cycles;
	u32 delta;
	struct mtk_phy_timing *timing = &dsi->phy_timing;
	struct videomode *vm = &dsi->vm;
	struct drm_device *drm = dsi->bridge.dev;

	if (dsi->format == MIPI_DSI_FMT_RGB565)
		dsi_tmp_buf_bpp = 2;
	else
		dsi_tmp_buf_bpp = 3;

	horizontal_sync_active_byte = (vm->hsync_len * dsi_tmp_buf_bpp - 10);

	if (dsi->mode_flags & MIPI_DSI_MODE_VIDEO_SYNC_PULSE)
		horizontal_backporch_byte = vm->hback_porch * dsi_tmp_buf_bpp - 10;
	else
		horizontal_backporch_byte = (vm->hback_porch + vm->hsync_len) *
					    dsi_tmp_buf_bpp - 10;

	data_phy_cycles = timing->lpx + timing->da_hs_prepare +
			  timing->da_hs_zero + timing->da_hs_exit + 3;

	delta = dsi->mode_flags & MIPI_DSI_MODE_VIDEO_BURST ? 18 : 12;
	delta += dsi->mode_flags & MIPI_DSI_MODE_NO_EOT_PACKET ? 0 : 2;

	horizontal_frontporch_byte = vm->hfront_porch * dsi_tmp_buf_bpp;
	horizontal_front_back_byte = horizontal_frontporch_byte + horizontal_backporch_byte;
	data_phy_cycles_byte = data_phy_cycles * dsi->lanes + delta;

	if (horizontal_front_back_byte > data_phy_cycles_byte) {
		horizontal_frontporch_byte -= data_phy_cycles_byte *
					      horizontal_frontporch_byte /
					      horizontal_front_back_byte;

		horizontal_backporch_byte -= data_phy_cycles_byte *
					     horizontal_backporch_byte /
					     horizontal_front_back_byte;
	} else {
		drm_warn(drm, "HFP + HBP less than d-phy, FPS will under 60Hz\n");
	}

	if ((dsi->mode_flags & MIPI_DSI_HS_PKT_END_ALIGNED) &&
	    (dsi->lanes == 4)) {
		horizontal_sync_active_byte =
			roundup(horizontal_sync_active_byte, dsi->lanes) - 2;
		horizontal_frontporch_byte =
			roundup(horizontal_frontporch_byte, dsi->lanes) - 2;
		horizontal_backporch_byte =
			roundup(horizontal_backporch_byte, dsi->lanes) - 2;
		horizontal_backporch_byte -=
			(vm->hactive * dsi_tmp_buf_bpp + 2) % dsi->lanes;
	}

	writel(horizontal_sync_active_byte, dsi->regs + DSI_HSA_WC);
	writel(horizontal_backporch_byte, dsi->regs + DSI_HBP_WC);
	writel(horizontal_frontporch_byte, dsi->regs + DSI_HFP_WC);
}

static int mtk_dsi_set_dsc_params(struct mtk_dsi *dsi)
{
	struct drm_dsc_config *dsc = dsi->dsc;
	struct device *dev = dsi->host.dev;
	int ret;

	/*
	 * A panel can have filled in everything itself, when it does not expect
	 * the values of the helpers.
	 */
	if (dsc->rc_model_size && dsc->slice_chunk_size)
		return 0;

	if (dsc->bits_per_pixel & GENMASK(3, 0)) {
		dev_err(dev, "Fractional bits_per_pixel not supported\n");
		return -EINVAL;
	}

	if (dsc->bits_per_component != 8) {
		dev_err(dev, "%u bits per component is not supported\n",
			dsc->bits_per_component);
		return -EINVAL;
	}

	dsc->simple_422 = false;
	dsc->convert_rgb = true;
	dsc->vbr_enable = false;

	drm_dsc_set_const_params(dsc);
	drm_dsc_set_rc_buf_thresh(dsc);

	ret = drm_dsc_setup_rc_params(dsc, DRM_DSC_1_2_444);
	if (ret) {
		dev_err(dev, "Cannot find DSC RC params\n");
		return ret;
	}

	dsc->initial_scale_value = drm_dsc_initial_scale_value(dsc);
	dsc->line_buf_depth = dsc->bits_per_component + 1;

	return drm_dsc_compute_rc_parameters(dsc);
}

static int mtk_dsi_config_vdo_timing(struct mtk_dsi *dsi)
{
	struct videomode *vm = &dsi->vm;
	int ret;

	if (dsi->dsc) {
		ret = mtk_dsi_set_dsc_params(dsi);
		if (ret)
			return ret;
	}

	writel(vm->vsync_len, dsi->regs + DSI_VSA_NL);
	writel(vm->vback_porch, dsi->regs + DSI_VBP_NL);
	writel(vm->vfront_porch, dsi->regs + DSI_VFP_NL);
	writel(vm->vactive, dsi->regs + DSI_VACT_NL);

	if (dsi->driver_data->word_aligned_porches)
		mtk_dsi_config_vdo_timing_aligned(dsi);
	else if (dsi->driver_data->support_per_frame_lp)
		mtk_dsi_config_vdo_timing_per_frame_lp(dsi);
	else
		mtk_dsi_config_vdo_timing_per_line_lp(dsi);

	mtk_dsi_ps_control(dsi, !!dsi->dsc);

	return 0;
}

/*
 * The buffer between the display path and the lanes, with the marks for the bus
 * priority. In video mode the host starts from the frame timing, so it needs no
 * mark of its own to send data.
 */
static void mtk_dsi_config_tx_buf(struct mtk_dsi *dsi)
{
	const struct mtk_dsi_tx_buf_data *buf = dsi->driver_data->tx_buf;
	u32 data_rate_mhz = dsi->driver_data->nominal_rate_mhz;
	u32 clk_mhz = clk_get_rate(dsi->engine_clk) / HZ_PER_MHZ;
	u32 ps_wc, bpp, size, fill_rate, drain_rate, rw_lines;

	bpp = dsi->format == MIPI_DSI_FMT_RGB565 ? 2 : 3;

	if (dsi->dsc)
		ps_wc = dsi->dsc->slice_count * dsi->dsc->slice_chunk_size;
	else
		ps_wc = dsi->vm.hactive * bpp;
	rw_lines = ps_wc * dsi->vm.vactive;

#define DSI_TX_BUF_MARK(us)	((us) * data_rate_mhz * dsi->lanes / 8 / buf->buffer_unit)
	size = buf->sram_lines * buf->sram_unit / buf->buffer_unit;
	fill_rate = clk_mhz * bpp / buf->buffer_unit;
	drain_rate = data_rate_mhz * dsi->lanes / 8 / buf->buffer_unit;
	fill_rate = max(fill_rate, drain_rate);

	mtk_dsi_mask(dsi, DSI_BUF_CON1, BUF_OUT_VALID_THRESH, 0);
	mtk_dsi_mask(dsi, DSI_DEBUG_SEL, MM_RST_SEL, 0);
	mtk_dsi_mask(dsi, DSI_RESERVED, VDE_BLOCK_ULTRA, 0);

	writel(FIELD_PREP(BUF_THRESHOLD, size - 12 * (fill_rate - drain_rate) / 10),
	       dsi->regs + DSI_BUF_SODI_HIGH);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(23 + 5)),
	       dsi->regs + DSI_BUF_SODI_LOW);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(26)),
	       dsi->regs + DSI_BUF_PREULTRA_HIGH);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(25)),
	       dsi->regs + DSI_BUF_PREULTRA_LOW);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(25)),
	       dsi->regs + DSI_BUF_ULTRA_HIGH);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(23)),
	       dsi->regs + DSI_BUF_ULTRA_LOW);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(buf->urgent_hi_us)),
	       dsi->regs + DSI_BUF_URGENT_HIGH);
	writel(FIELD_PREP(BUF_THRESHOLD, DSI_TX_BUF_MARK(buf->urgent_lo_us)),
	       dsi->regs + DSI_BUF_URGENT_LOW);
#undef DSI_TX_BUF_MARK

	writel(DIV_ROUND_UP(rw_lines, buf->read_width),
	       dsi->regs + DSI_TX_BUF_RW_TIMES);
	mtk_dsi_mask(dsi, DSI_BUF_CON0, BUF_BUF_EN, BUF_BUF_EN);
}

static void mtk_dsi_start(struct mtk_dsi *dsi)
{
	writel(0, dsi->regs + DSI_START);
	writel(1, dsi->regs + DSI_START);
}

static void mtk_dsi_stop(struct mtk_dsi *dsi)
{
	writel(0, dsi->regs + DSI_START);
}

static void mtk_dsi_set_cmd_mode(struct mtk_dsi *dsi)
{
	writel(CMD_MODE, dsi->regs + DSI_MODE_CTRL);
}

static void mtk_dsi_set_interrupt_enable(struct mtk_dsi *dsi)
{
	u32 inten = LPRX_RD_RDY_INT_FLAG | CMD_DONE_INT_FLAG | VM_DONE_INT_FLAG;

	if (dsi->driver_data->polled) {
		inten = 0;
		writel(0, dsi->regs + DSI_INTSTA);
	}

	writel(inten, dsi->regs + DSI_INTEN);
}

static void mtk_dsi_irq_data_set(struct mtk_dsi *dsi, u32 irq_bit)
{
	dsi->irq_data |= irq_bit;
}

static void mtk_dsi_irq_data_clear(struct mtk_dsi *dsi, u32 irq_bit)
{
	dsi->irq_data &= ~irq_bit;
}

static s32 mtk_dsi_wait_for_irq_done(struct mtk_dsi *dsi, u32 irq_flag,
				     unsigned int timeout)
{
	s32 ret = 0;
	unsigned long jiffies = msecs_to_jiffies(timeout);
	struct drm_device *drm = dsi->bridge.dev;

	ret = wait_event_interruptible_timeout(dsi->irq_wait_queue,
					       dsi->irq_data & irq_flag,
					       jiffies);
	if (ret == 0) {
		drm_warn(drm, "Wait DSI IRQ(0x%08x) Timeout\n", irq_flag);

		mtk_dsi_enable(dsi);
		mtk_dsi_reset_engine(dsi);
	}

	return ret;
}

static irqreturn_t mtk_dsi_irq(int irq, void *dev_id)
{
	struct mtk_dsi *dsi = dev_id;
	u32 status, tmp;
	u32 flag = LPRX_RD_RDY_INT_FLAG | CMD_DONE_INT_FLAG | VM_DONE_INT_FLAG;

	status = readl(dsi->regs + DSI_INTSTA) & flag;

	if (status) {
		do {
			mtk_dsi_mask(dsi, DSI_RACK, RACK, RACK);
			tmp = readl(dsi->regs + DSI_INTSTA);
		} while (tmp & DSI_BUSY);

		mtk_dsi_mask(dsi, DSI_INTSTA, status, 0);
		mtk_dsi_irq_data_set(dsi, status);
		wake_up_interruptible(&dsi->irq_wait_queue);
	}

	return IRQ_HANDLED;
}

static s32 mtk_dsi_switch_to_cmd_mode(struct mtk_dsi *dsi, u8 irq_flag, u32 t)
{
	mtk_dsi_irq_data_clear(dsi, irq_flag);
	mtk_dsi_set_cmd_mode(dsi);
	struct drm_device *drm = dsi->bridge.dev;

	if (!mtk_dsi_wait_for_irq_done(dsi, irq_flag, t)) {
		drm_err(drm, "failed to switch cmd mode\n");
		return -ETIME;
	} else {
		return 0;
	}
}

static void mtk_dsi_lane_ready(struct mtk_dsi *dsi)
{
	if (!dsi->lanes_ready) {
		dsi->lanes_ready = true;
		mtk_dsi_rxtx_control(dsi);
		usleep_range(30, 100);
		mtk_dsi_reset_dphy(dsi);
		mtk_dsi_clk_ulp_mode_leave(dsi);
		mtk_dsi_lane0_ulp_mode_leave(dsi);
		mtk_dsi_clk_hs_mode(dsi, 0);
		usleep_range(1000, 3000);
		/* The reaction time after pulling up the mipi signal for dsi_rx */
	}
}

static void mtk_dsi_lanes_ready(struct mtk_dsi *dsi)
{
	mtk_dsi_lane_ready(dsi);
	if (dsi->second_link)
		mtk_dsi_lane_ready(dsi->second_link);
}

/*
 * The backlight of a panel sends commands whenever it wants to, also while the links
 * of its host go on or off.
 */
static DEFINE_MUTEX(mtk_dsi_link_lock);

static bool mtk_dsi_links_on(struct mtk_dsi *dsi)
{
	return dsi->refcount && (!dsi->second_link || dsi->second_link->refcount);
}

/* Only the hosts that compute everything from a nominal rate run at the panel's */
static unsigned long mtk_dsi_panel_rate(struct mtk_dsi *dsi)
{
	return dsi->driver_data->nominal_rate_mhz ? dsi->hs_rate : 0;
}

static int mtk_dsi_poll_idle(struct mtk_dsi *dsi)
{
	u32 val;
	int ret;

	ret = readl_poll_timeout(dsi->regs + DSI_INTSTA, val, !(val & DSI_BUSY),
				 4, 100 * USEC_PER_MSEC);
	if (ret)
		dev_warn(dsi->host.dev, "Still busy\n");

	return ret;
}

/*
 * Stop the video at the end of a frame, like the vendor, so nothing is in flight
 * behind the host. If no frame ends in the time of two frames at the lowest rate,
 * stopping now only costs that frame.
 */
static int mtk_dsi_stop_links(struct mtk_dsi *dsi, struct mtk_dsi *second)
{
	int ret, ret2 = 0;
	u32 val;

	mtk_dsi_mask(dsi, DSI_INTSTA, FRAME_DONE_INT_FLAG, 0);
	readl_poll_timeout(dsi->regs + DSI_INTSTA, val, val & FRAME_DONE_INT_FLAG,
			   100, 70 * USEC_PER_MSEC);

	mtk_dsi_set_cmd_mode(dsi);
	if (second)
		mtk_dsi_set_cmd_mode(second);

	writel(0, dsi->regs + DSI_START);
	if (second)
		writel(0, second->regs + DSI_START);

	ret = mtk_dsi_poll_idle(dsi);
	if (second) {
		ret2 = mtk_dsi_poll_idle(second);
		mtk_dsi_dual_enable(second, false);
	}

	return ret ?: ret2;
}

/* Stop the video on all links of the panel, and leave them in command mode */
static s32 mtk_dsi_stop_video(struct mtk_dsi *dsi, u32 timeout)
{
	if (!dsi->driver_data->polled) {
		mtk_dsi_stop(dsi);
		return mtk_dsi_switch_to_cmd_mode(dsi, VM_DONE_INT_FLAG, timeout);
	}

	/* This came first, before the panel got its last commands */
	if (!(readl(dsi->regs + DSI_MODE_CTRL) & MODE))
		return 0;

	return mtk_dsi_stop_links(dsi, dsi->second_link);
}

/*
 * The bootloader can leave the video running, if the power domain stays on through
 * the handover. It has to stop before anything in its way changes, the PHY first.
 */
static int mtk_dsi_stop_bootloader_video(struct mtk_dsi *dsi)
{
	int ret;

	ret = clk_prepare_enable(dsi->engine_clk);
	if (ret)
		return ret;

	ret = clk_prepare_enable(dsi->digital_clk);
	if (!ret) {
		if (readl(dsi->regs + DSI_MODE_CTRL) & MODE) {
			mtk_dsi_stop_links(dsi, NULL);
			if (dsi->is_second_link)
				mtk_dsi_dual_enable(dsi, false);
		}
		clk_disable_unprepare(dsi->digital_clk);
	}
	clk_disable_unprepare(dsi->engine_clk);

	return ret;
}

/* Start the video on all links of the panel, from the first one */
static void mtk_dsi_start_video(struct mtk_dsi *dsi)
{
	struct mtk_dsi *second = dsi->second_link;

	if (second)
		mtk_dsi_dual_enable(second, true);

	mtk_dsi_set_mode(dsi);
	mtk_dsi_clk_hs_mode(dsi, 1);

	if (second) {
		mtk_dsi_set_mode(second);
		mtk_dsi_clk_hs_mode(second, 1);
	}

	mtk_dsi_start(dsi);
}

static int mtk_dsi_poweron(struct mtk_dsi *dsi)
{
	struct device *dev = dsi->host.dev;
	int ret;
	u32 bit_per_pixel;

	if (++dsi->refcount != 1)
		return 0;

	/* The CRTC may have failed to get the domain, and an access would stop the bus */
	if (dsi->driver_data->polled) {
		ret = pm_runtime_resume_and_get(dev);
		if (ret < 0) {
			dev_err(dev, "Failed to power up: %d\n", ret);
			goto err_refcount;
		}

		ret = mtk_dsi_stop_bootloader_video(dsi);
		if (ret < 0) {
			dev_err(dev, "Failed to enable clocks: %d\n", ret);
			goto err_put;
		}
	}

	ret = mipi_dsi_pixel_format_to_bpp(dsi->format);
	if (ret < 0) {
		dev_err(dev, "Unknown MIPI DSI format %d\n", dsi->format);
		goto err_put;
	}
	bit_per_pixel = ret;

	if (mtk_dsi_panel_rate(dsi))
		dsi->data_rate = mtk_dsi_panel_rate(dsi);
	else
		dsi->data_rate = DIV_ROUND_UP_ULL(dsi->vm.pixelclock * bit_per_pixel,
						  dsi->lanes);

	ret = clk_set_rate(dsi->hs_clk, dsi->data_rate);
	if (ret < 0) {
		dev_err(dev, "Failed to set data rate: %d\n", ret);
		goto err_put;
	}

	phy_power_on(dsi->phy);

	ret = clk_prepare_enable(dsi->engine_clk);
	if (ret < 0) {
		dev_err(dev, "Failed to enable engine clock: %d\n", ret);
		goto err_phy_power_off;
	}

	ret = clk_prepare_enable(dsi->digital_clk);
	if (ret < 0) {
		dev_err(dev, "Failed to enable digital clock: %d\n", ret);
		goto err_disable_engine_clk;
	}

	mtk_dsi_enable(dsi);

	if (dsi->driver_data->has_shadow_ctl)
		writel(FORCE_COMMIT | BYPASS_SHADOW,
		       dsi->regs + dsi->driver_data->reg_shadow_dbg_off);
	else if (dsi->driver_data->keep_shadow)
		mtk_dsi_mask(dsi, dsi->driver_data->reg_shadow_dbg_off,
			     BYPASS_SHADOW, 0);

	mtk_dsi_reset_engine(dsi);

	/*
	 * mtk_dsi_reset_engine() leaves DSI_MODE_CTRL alone, so a video mode
	 * left there by a bootloader that handed the panel over still running
	 * would make the first command wait for a VM_DONE that never arrives.
	 * mtk_dsi_set_mode() programs the real mode when the stream starts.
	 */
	mtk_dsi_set_cmd_mode(dsi);

	mtk_dsi_phy_timconfig(dsi);

	if (dsi->driver_data->tx_buf)
		mtk_dsi_config_tx_buf(dsi);

	mtk_dsi_ps_control(dsi, true);
	mtk_dsi_set_vm_cmd(dsi);
	ret = mtk_dsi_config_vdo_timing(dsi);
	if (ret)
		goto err_disable_dsi_and_digital_clk;

	mtk_dsi_set_interrupt_enable(dsi);

	return 0;

err_disable_dsi_and_digital_clk:
	mtk_dsi_disable(dsi);
	clk_disable_unprepare(dsi->digital_clk);
err_disable_engine_clk:
	clk_disable_unprepare(dsi->engine_clk);
err_phy_power_off:
	phy_power_off(dsi->phy);
err_put:
	if (dsi->driver_data->polled)
		pm_runtime_put(dev);
err_refcount:
	dsi->refcount--;
	return ret;
}

static void mtk_dsi_poweroff(struct mtk_dsi *dsi)
{
	/* It stays off when it could not get its power domain */
	if (dsi->driver_data->polled && !dsi->refcount)
		return;

	if (WARN_ON(dsi->refcount == 0))
		return;

	if (--dsi->refcount != 0)
		return;

	/*
	 * mtk_dsi_stop() and mtk_dsi_start() is asymmetric, since
	 * mtk_dsi_stop() should be called after mtk_crtc_atomic_disable(),
	 * which needs irq for vblank, and mtk_dsi_stop() will disable irq.
	 * mtk_dsi_start() needs to be called in mtk_output_dsi_enable(),
	 * after dsi is fully set.
	 */
	/* The first link has stopped the second one along with itself */
	if (!dsi->is_second_link)
		mtk_dsi_stop_video(dsi, 500);
	else
		mtk_dsi_dual_enable(dsi, false);

	mtk_dsi_reset_engine(dsi);
	mtk_dsi_lane0_ulp_mode_enter(dsi);
	mtk_dsi_clk_ulp_mode_enter(dsi);
	/* set the lane number as 0 to pull down mipi */
	writel(0, dsi->regs + DSI_TXRX_CTRL);

	mtk_dsi_disable(dsi);

	clk_disable_unprepare(dsi->engine_clk);
	clk_disable_unprepare(dsi->digital_clk);

	phy_power_off(dsi->phy);

	if (dsi->driver_data->polled)
		pm_runtime_put(dsi->host.dev);

	dsi->lanes_ready = false;
}

static void mtk_output_dsi_enable(struct mtk_dsi *dsi)
{
	if (dsi->enabled)
		return;

	mtk_dsi_start_video(dsi);

	dsi->enabled = true;
}

static void mtk_output_dsi_disable(struct mtk_dsi *dsi)
{
	if (!dsi->enabled)
		return;

	/*
	 * Commands would go out in the front porch otherwise, and the last ones
	 * for the panel have to go out without video, like the vendor does. The
	 * CRTC does not wait for a vblank when this host stops first.
	 */
	if (dsi->driver_data->video_mode_cmds)
		mtk_dsi_stop_video(dsi, 500);

	dsi->enabled = false;
}

static int mtk_dsi_bridge_attach(struct drm_bridge *bridge,
				 struct drm_encoder *encoder,
				 enum drm_bridge_attach_flags flags)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);

	/* Attach the panel or bridge to the dsi bridge */
	return drm_bridge_attach(encoder, dsi->next_bridge,
				 &dsi->bridge, flags);
}

static void mtk_dsi_bridge_mode_set(struct drm_bridge *bridge,
				    const struct drm_display_mode *mode,
				    const struct drm_display_mode *adjusted)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);

	drm_display_mode_to_videomode(adjusted, &dsi->vm);

	/* The mode is the one of the panel, and each link has half of it */
	if (dsi->second_link) {
		dsi->vm.pixelclock /= 2;
		dsi->vm.hactive /= 2;
		dsi->vm.hfront_porch /= 2;
		dsi->vm.hback_porch /= 2;
		dsi->vm.hsync_len /= 2;

		dsi->second_link->vm = dsi->vm;
	}
}

static void mtk_dsi_bridge_atomic_disable(struct drm_bridge *bridge,
					  struct drm_atomic_commit *state)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);

	mutex_lock(&mtk_dsi_link_lock);
	mtk_output_dsi_disable(dsi);
	mutex_unlock(&mtk_dsi_link_lock);
}

static void mtk_dsi_bridge_atomic_enable(struct drm_bridge *bridge,
					 struct drm_atomic_commit *state)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);

	mutex_lock(&mtk_dsi_link_lock);
	if (mtk_dsi_links_on(dsi))
		mtk_output_dsi_enable(dsi);
	mutex_unlock(&mtk_dsi_link_lock);
}

static void mtk_dsi_bridge_atomic_pre_enable(struct drm_bridge *bridge,
					     struct drm_atomic_commit *state)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);
	struct drm_device *drm = bridge->dev;
	int ret;

	mutex_lock(&mtk_dsi_link_lock);

	ret = mtk_dsi_poweron(dsi);
	if (ret < 0) {
		drm_err(drm, "failed to power on dsi\n");
		if (dsi->driver_data->polled)
			goto out;
	}

	if (dsi->second_link) {
		ret = mtk_dsi_poweron(dsi->second_link);
		if (ret < 0) {
			drm_err(drm, "failed to power on the second dsi link\n");
			mtk_dsi_poweroff(dsi);
			goto out;
		}
	}

	dsi->links_up = true;

	mtk_dsi_lanes_ready(dsi);
	if (!(dsi->mode_flags & MIPI_DSI_MODE_LPM)) {
		mtk_dsi_clk_hs_mode(dsi, 1);
		if (dsi->second_link)
			mtk_dsi_clk_hs_mode(dsi->second_link, 1);
	}

out:
	mutex_unlock(&mtk_dsi_link_lock);
}

static void mtk_dsi_bridge_atomic_post_disable(struct drm_bridge *bridge,
					       struct drm_atomic_commit *state)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);

	mutex_lock(&mtk_dsi_link_lock);

	/* It did not come up if it could not get its power domain */
	if (!dsi->driver_data->polled || dsi->links_up) {
		mtk_dsi_poweroff(dsi);
		if (dsi->second_link)
			mtk_dsi_poweroff(dsi->second_link);
	}
	dsi->links_up = false;

	mutex_unlock(&mtk_dsi_link_lock);
}

static enum drm_mode_status
mtk_dsi_bridge_mode_valid(struct drm_bridge *bridge,
			  const struct drm_display_info *info,
			  const struct drm_display_mode *mode)
{
	struct mtk_dsi *dsi = bridge_to_dsi(bridge);
	int hdisplay = mode->hdisplay;
	int bpp;

	bpp = mipi_dsi_pixel_format_to_bpp(dsi->format);
	if (bpp < 0)
		return MODE_ERROR;

	if (dsi->second_link)
		hdisplay /= 2;

	if (mtk_dsi_panel_rate(dsi)) {
		/* The panel knows the rate it wants, whatever the mode says */
		if (mtk_dsi_panel_rate(dsi) > 1500000000)
			return MODE_CLOCK_HIGH;
	} else if (mode->clock * bpp / dsi->lanes > 1500000) {
		return MODE_CLOCK_HIGH;
	}

	if (dsi->dsc) {
		if (dsi->dsc->slice_width == 0 || dsi->dsc->slice_height == 0) {
			dev_err(dsi->host.dev,
				"DSC: Slice width %u height %u not valid!\n",
				dsi->dsc->slice_width, dsi->dsc->slice_height);
			return MODE_BAD;
		}

		if (hdisplay % dsi->dsc->slice_width) {
			dev_dbg(dsi->host.dev,
				"DSC: hdisplay %u is not a multiple of slice width %u\n",
				hdisplay, dsi->dsc->slice_width);
			return MODE_H_ILLEGAL;
		}
		if (mode->vdisplay % dsi->dsc->slice_height) {
			dev_dbg(dsi->host.dev,
				"DSC: vdisplay %u is not a multiple of slice height %u\n",
				dsi->dsc->slice_height, mode->vdisplay);
			return MODE_V_ILLEGAL;
		}
	}

	return MODE_OK;
}

static const struct drm_bridge_funcs mtk_dsi_bridge_funcs = {
	.attach = mtk_dsi_bridge_attach,
	.atomic_destroy_state = drm_atomic_helper_bridge_destroy_state,
	.atomic_disable = mtk_dsi_bridge_atomic_disable,
	.atomic_duplicate_state = drm_atomic_helper_bridge_duplicate_state,
	.atomic_enable = mtk_dsi_bridge_atomic_enable,
	.atomic_pre_enable = mtk_dsi_bridge_atomic_pre_enable,
	.atomic_post_disable = mtk_dsi_bridge_atomic_post_disable,
	.atomic_create_state = drm_atomic_helper_bridge_create_state,
	.mode_valid = mtk_dsi_bridge_mode_valid,
	.mode_set = mtk_dsi_bridge_mode_set,
};

void mtk_dsi_ddp_start(struct device *dev)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);

	mutex_lock(&mtk_dsi_link_lock);
	mtk_dsi_poweron(dsi);
	mutex_unlock(&mtk_dsi_link_lock);
}

void mtk_dsi_ddp_stop(struct device *dev)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);

	mutex_lock(&mtk_dsi_link_lock);
	mtk_dsi_poweroff(dsi);
	mutex_unlock(&mtk_dsi_link_lock);
}

struct drm_dsc_config *mtk_dsi_get_dsc_config(struct device *dev)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);

	return dsi->dsc;
}

void mtk_dsi_update_dual_vfp(struct device *dev, unsigned int vfp)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);
	struct mtk_dsi *second = dsi->second_link;

	mutex_lock(&mtk_dsi_link_lock);
	dsi->vm.vfront_porch = vfp;
	second->vm.vfront_porch = vfp;
	writel(vfp, second->regs + DSI_VFP_NL);
	writel(vfp, dsi->regs + DSI_VFP_NL);
	mutex_unlock(&mtk_dsi_link_lock);
}

/**
 * mtk_dsi_set_second_link() - Make a host the second link of another one
 * @dev:    The first link, with the encoder and the commands of the panel
 * @second: The second link
 *
 * The panel knows that it has two links, and the path of the CRTC knows which is
 * which. From here on the first link runs both of them.
 */
void mtk_dsi_set_second_link(struct device *dev, struct device *second)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);

	dsi->second_link = dev_get_drvdata(second);
}

static int mtk_dsi_encoder_init(struct drm_device *drm, struct mtk_dsi *dsi)
{
	int ret;

	ret = drm_simple_encoder_init(drm, &dsi->encoder,
				      DRM_MODE_ENCODER_DSI);
	if (ret) {
		drm_err(drm, "Failed to encoder init to drm\n");
		return ret;
	}

	ret = mtk_find_possible_crtcs(drm, dsi->host.dev);
	if (ret < 0)
		goto err_cleanup_encoder;
	dsi->encoder.possible_crtcs = ret;

	ret = drm_bridge_attach(&dsi->encoder, &dsi->bridge, NULL,
				DRM_BRIDGE_ATTACH_NO_CONNECTOR);
	if (ret)
		goto err_cleanup_encoder;

	dsi->connector = drm_bridge_connector_init(drm, &dsi->encoder);
	if (IS_ERR(dsi->connector)) {
		drm_err(drm, "Unable to create bridge connector\n");
		ret = PTR_ERR(dsi->connector);
		goto err_cleanup_encoder;
	}

	return 0;

err_cleanup_encoder:
	drm_encoder_cleanup(&dsi->encoder);
	return ret;
}

unsigned int mtk_dsi_encoder_index(struct device *dev)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);
	unsigned int encoder_index = drm_encoder_index(&dsi->encoder);

	dev_dbg(dev, "encoder index:%d\n", encoder_index);
	return encoder_index;
}

static int mtk_dsi_bind(struct device *dev, struct device *master, void *data)
{
	int ret;
	struct drm_device *drm = data;
	struct mtk_dsi *dsi = dev_get_drvdata(dev);

	if (!dsi->is_second_link) {
		ret = mtk_dsi_encoder_init(drm, dsi);
		if (ret)
			return ret;
	}

	ret = device_reset_optional(dev);
	if (ret) {
		if (!dsi->is_second_link)
			drm_encoder_cleanup(&dsi->encoder);
		return ret;
	}

	if (!dsi->driver_data->polled)
		enable_irq(dsi->irq);

	return 0;
}

static void mtk_dsi_unbind(struct device *dev, struct device *master,
			   void *data)
{
	struct mtk_dsi *dsi = dev_get_drvdata(dev);

	if (!dsi->driver_data->polled)
		disable_irq(dsi->irq);

	if (!dsi->is_second_link)
		drm_encoder_cleanup(&dsi->encoder);
}

static const struct component_ops mtk_dsi_component_ops = {
	.bind = mtk_dsi_bind,
	.unbind = mtk_dsi_unbind,
};

static int mtk_dsi_host_attach(struct mipi_dsi_host *host,
			       struct mipi_dsi_device *device)
{
	struct mtk_dsi *dsi = host_to_dsi(host);
	struct device *dev = host->dev;
	struct drm_device *drm = dsi->bridge.dev;
	int ret;

	dsi->lanes = device->lanes;
	dsi->format = device->format;
	dsi->mode_flags = device->mode_flags;
	dsi->hs_rate = device->hs_rate;

	if (device->dsc)
		dsi->dsc = device->dsc;

	/* The panel behind the first link is all the encoder needs */
	if (dsi->is_second_link)
		goto add_component;

	dsi->next_bridge = devm_drm_of_get_bridge(dev, dev->of_node, 1, 0);
	if (IS_ERR(dsi->next_bridge)) {
		ret = PTR_ERR(dsi->next_bridge);
		if (ret == -EPROBE_DEFER)
			return ret;

		/* Old devicetree has only one endpoint */
		dsi->next_bridge = devm_drm_of_get_bridge(dev, dev->of_node, 0, 0);
		if (IS_ERR(dsi->next_bridge))
			return PTR_ERR(dsi->next_bridge);
	}

	drm_bridge_add(&dsi->bridge);

add_component:
	ret = component_add(host->dev, &mtk_dsi_component_ops);
	if (ret) {
		drm_err(drm, "failed to add dsi_host component: %d\n", ret);
		if (!dsi->is_second_link)
			drm_bridge_remove(&dsi->bridge);
		dsi->dsc = NULL;
		return ret;
	}

	return 0;
}

static int mtk_dsi_host_detach(struct mipi_dsi_host *host,
			       struct mipi_dsi_device *device)
{
	struct mtk_dsi *dsi = host_to_dsi(host);

	component_del(host->dev, &mtk_dsi_component_ops);
	if (!dsi->is_second_link)
		drm_bridge_remove(&dsi->bridge);
	dsi->dsc = NULL;

	return 0;
}

static void mtk_dsi_wait_for_idle(struct mtk_dsi *dsi)
{
	int ret;
	u32 val;
	struct drm_device *drm = dsi->bridge.dev;

	ret = readl_poll_timeout(dsi->regs + DSI_INTSTA, val, !(val & DSI_BUSY),
				 4, 2000000);
	if (ret) {
		drm_warn(drm, "polling dsi wait not busy timeout!\n");

		mtk_dsi_enable(dsi);
		mtk_dsi_reset_engine(dsi);
	}
}

static u32 mtk_dsi_recv_cnt(u8 type, u8 *read_data)
{
	switch (type) {
	case MIPI_DSI_RX_GENERIC_SHORT_READ_RESPONSE_1BYTE:
	case MIPI_DSI_RX_DCS_SHORT_READ_RESPONSE_1BYTE:
		return 1;
	case MIPI_DSI_RX_GENERIC_SHORT_READ_RESPONSE_2BYTE:
	case MIPI_DSI_RX_DCS_SHORT_READ_RESPONSE_2BYTE:
		return 2;
	case MIPI_DSI_RX_GENERIC_LONG_READ_RESPONSE:
	case MIPI_DSI_RX_DCS_LONG_READ_RESPONSE:
		return read_data[1] + read_data[2] * 16;
	case MIPI_DSI_RX_ACKNOWLEDGE_AND_ERROR_REPORT:
		DRM_INFO("type is 0x02, try again\n");
		break;
	default:
		DRM_INFO("type(0x%x) not recognized\n", type);
		break;
	}

	return 0;
}

static void mtk_dsi_cmdq(struct mtk_dsi *dsi, const struct mipi_dsi_msg *msg)
{
	const char *tx_buf = msg->tx_buf;
	u8 config, cmdq_size, cmdq_off, type = msg->type;
	u32 reg_val, cmdq_mask, i;
	u32 reg_cmdq_off = dsi->driver_data->reg_cmdq_off;

	if (MTK_DSI_HOST_IS_READ(type))
		config = BTA;
	else
		config = (msg->tx_len > 2) ? LONG_PACKET : SHORT_PACKET;

	if (!(msg->flags & MIPI_DSI_MSG_USE_LPM))
		config |= HSTX;

	if (msg->tx_len > 2) {
		cmdq_size = 1 + (msg->tx_len + 3) / 4;
		cmdq_off = 4;
		cmdq_mask = CONFIG | DATA_ID | DATA_0 | DATA_1;
		reg_val = (msg->tx_len << 16) | (type << 8) | config;
	} else {
		cmdq_size = 1;
		cmdq_off = 2;
		cmdq_mask = CONFIG | DATA_ID;
		reg_val = (type << 8) | config;
	}

	for (i = 0; i < msg->tx_len; i++)
		mtk_dsi_mask(dsi, (reg_cmdq_off + cmdq_off + i) & (~0x3U),
			     (0xffUL << (((i + cmdq_off) & 3U) * 8U)),
			     tx_buf[i] << (((i + cmdq_off) & 3U) * 8U));

	mtk_dsi_mask(dsi, reg_cmdq_off, cmdq_mask, reg_val);
	mtk_dsi_mask(dsi, DSI_CMDQ_SIZE, CMDQ_SIZE, cmdq_size);
	if (dsi->driver_data->cmdq_long_packet_ctl) {
		/* Disable setting cmdq_size automatically for long packets */
		mtk_dsi_mask(dsi, DSI_CMDQ_SIZE, CMDQ_SIZE_SEL, CMDQ_SIZE_SEL);
	}
}

static void mtk_dsi_vm_cmdq(struct mtk_dsi *dsi, const struct mipi_dsi_msg *msg)
{
	u32 reg_vm_cmd = dsi->driver_data->reg_vm_cmd_off;
	const u8 *tx_buf = msg->tx_buf;
	u32 con = FIELD_PREP(VM_CMD_DATA_ID, msg->type) | VM_CMD_EN | TS_VFP_EN;
	u32 i, j;

	if (msg->tx_len > 2) {
		for (i = 0; i < msg->tx_len; i += 4) {
			u32 val = 0;

			for (j = 0; j < 4 && i + j < msg->tx_len; j++)
				val |= tx_buf[i + j] << (j * 8);

			writel(val, dsi->regs + reg_vm_cmd + DSI_VM_CMD_DATA + i);
		}

		con |= (msg->tx_len << 16) | VM_LONG_PACKET;
	} else {
		if (msg->tx_len > 0)
			con |= FIELD_PREP(VM_CMD_DATA_0, tx_buf[0]);
		if (msg->tx_len > 1)
			con |= FIELD_PREP(VM_CMD_DATA_1, tx_buf[1]);
	}

	writel(con, dsi->regs + reg_vm_cmd);
	mtk_dsi_mask(dsi, DSI_INTSTA, VM_CMD_DONE_INT_FLAG, 0);
	mtk_dsi_mask(dsi, DSI_START, VM_CMD_START, 0);
}

/*
 * Send a command in the vertical front porch of the running video, on all links
 * of the panel at once. The vendor waits for this by polling too, and two frames
 * of the lowest rate are the longest it can take.
 */
static ssize_t mtk_dsi_host_send_vm_cmd(struct mtk_dsi *dsi,
					const struct mipi_dsi_msg *msg)
{
	struct mtk_dsi *second = dsi->second_link;
	u32 val;
	int ret;

	mtk_dsi_vm_cmdq(dsi, msg);
	if (second)
		mtk_dsi_vm_cmdq(second, msg);

	mtk_dsi_mask(dsi, DSI_START, VM_CMD_START, VM_CMD_START);
	if (second)
		mtk_dsi_mask(second, DSI_START, VM_CMD_START, VM_CMD_START);

	ret = readl_poll_timeout(dsi->regs + DSI_INTSTA, val,
				 val & VM_CMD_DONE_INT_FLAG, 100, 70000);
	if (!ret && second)
		ret = readl_poll_timeout(second->regs + DSI_INTSTA, val,
					 val & VM_CMD_DONE_INT_FLAG, 100, 70000);

	mtk_dsi_mask(dsi, DSI_INTSTA, VM_CMD_DONE_INT_FLAG, 0);
	mtk_dsi_mask(dsi, DSI_START, VM_CMD_START, 0);
	if (second) {
		mtk_dsi_mask(second, DSI_INTSTA, VM_CMD_DONE_INT_FLAG, 0);
		mtk_dsi_mask(second, DSI_START, VM_CMD_START, 0);
	}

	return ret;
}

/*
 * Send a command, on both links at once if it is not a read: that only comes back
 * on the link that asked. The second link takes its start from the first one, like
 * the video does.
 */
static ssize_t mtk_dsi_host_send_cmd_polled(struct mtk_dsi *dsi,
					    const struct mipi_dsi_msg *msg)
{
	bool is_read = MTK_DSI_HOST_IS_READ(msg->type);
	struct mtk_dsi *second = is_read ? NULL : dsi->second_link;
	int ret, ret2 = 0;
	u32 val;

	mtk_dsi_wait_for_idle(dsi);
	mtk_dsi_cmdq(dsi, msg);

	if (second) {
		mtk_dsi_wait_for_idle(second);
		mtk_dsi_cmdq(second, msg);
		mtk_dsi_dual_enable(second, true);
	}

	mtk_dsi_start(dsi);
	/* Clear the start right away, as it holds both of them */
	writel(0, dsi->regs + DSI_START);

	if (is_read) {
		ret = readl_poll_timeout(dsi->regs + DSI_INTSTA, val,
					 val & LPRX_RD_RDY_INT_FLAG, 100, USEC_PER_SEC);
		mtk_dsi_mask(dsi, DSI_INTSTA, LPRX_RD_RDY_INT_FLAG, 0);
		mtk_dsi_mask(dsi, DSI_RACK, RACK, RACK);
		if (ret)
			return ret;
	}

	ret = mtk_dsi_poll_idle(dsi);
	if (second) {
		ret2 = mtk_dsi_poll_idle(second);
		mtk_dsi_dual_enable(second, false);
	}

	return ret ?: ret2;
}

static ssize_t mtk_dsi_host_send_cmd(struct mtk_dsi *dsi,
				     const struct mipi_dsi_msg *msg, u8 flag)
{
	mtk_dsi_wait_for_idle(dsi);
	mtk_dsi_irq_data_clear(dsi, flag);
	mtk_dsi_cmdq(dsi, msg);
	mtk_dsi_start(dsi);

	if (!mtk_dsi_wait_for_irq_done(dsi, flag, 2000))
		return -ETIME;
	else
		return 0;
}

static ssize_t mtk_dsi_do_transfer(struct mtk_dsi *dsi, const struct mipi_dsi_msg *msg)
{
	struct drm_device *drm = dsi->bridge.dev;
	ssize_t recv_cnt;
	u8 read_data[16];
	void *src_addr;
	u8 irq_flag = CMD_DONE_INT_FLAG;
	bool is_read = MTK_DSI_HOST_IS_READ(msg->type);
	u32 dsi_mode;
	int ret, i;

	dsi_mode = readl(dsi->regs + DSI_MODE_CTRL);

	/* Dimming should not stop the picture */
	if ((dsi_mode & MODE) && !is_read &&
	    dsi->driver_data->video_mode_cmds && msg->tx_len <= VM_CMD_MAX_LEN) {
		ret = mtk_dsi_host_send_vm_cmd(dsi, msg);
		return ret < 0 ? ret : 0;
	}

	if (dsi_mode & MODE) {
		ret = mtk_dsi_stop_video(dsi, 500);
		if (ret)
			goto restore_dsi_mode;
	}

	if (is_read)
		irq_flag |= LPRX_RD_RDY_INT_FLAG;

	mtk_dsi_lanes_ready(dsi);

	if (dsi->driver_data->polled)
		ret = mtk_dsi_host_send_cmd_polled(dsi, msg);
	else
		ret = mtk_dsi_host_send_cmd(dsi, msg, irq_flag);
	if (ret)
		goto restore_dsi_mode;

	if (!MTK_DSI_HOST_IS_READ(msg->type)) {
		recv_cnt = 0;
		goto restore_dsi_mode;
	}

	if (!msg->rx_buf) {
		drm_err(drm, "dsi receive buffer size may be NULL\n");
		ret = -EINVAL;
		goto restore_dsi_mode;
	}

	for (i = 0; i < 16; i++)
		*(read_data + i) = readb(dsi->regs + DSI_RX_DATA0 + i);

	recv_cnt = mtk_dsi_recv_cnt(read_data[0], read_data);

	if (recv_cnt > 2)
		src_addr = &read_data[4];
	else
		src_addr = &read_data[1];

	if (recv_cnt > 10)
		recv_cnt = 10;

	if (recv_cnt > msg->rx_len)
		recv_cnt = msg->rx_len;

	if (recv_cnt)
		memcpy(msg->rx_buf, src_addr, recv_cnt);

	drm_info(drm, "dsi get %zd byte data from the panel address(0x%x)\n",
		 recv_cnt, *((u8 *)(msg->tx_buf)));

restore_dsi_mode:
	if (dsi_mode & MODE)
		mtk_dsi_start_video(dsi);

	return ret < 0 ? ret : recv_cnt;
}

static ssize_t mtk_dsi_host_transfer(struct mipi_dsi_host *host,
				     const struct mipi_dsi_msg *msg)
{
	struct mtk_dsi *dsi = host_to_dsi(host);
	ssize_t ret;

	if (!dsi->driver_data->polled)
		return mtk_dsi_do_transfer(dsi, msg);

	/* The first link sends everything the panel gets */
	if (dsi->is_second_link)
		return -EOPNOTSUPP;

	mutex_lock(&mtk_dsi_link_lock);
	ret = mtk_dsi_links_on(dsi) ? mtk_dsi_do_transfer(dsi, msg) : -ENODEV;
	mutex_unlock(&mtk_dsi_link_lock);

	return ret;
}

static const struct mipi_dsi_host_ops mtk_dsi_ops = {
	.attach = mtk_dsi_host_attach,
	.detach = mtk_dsi_host_detach,
	.transfer = mtk_dsi_host_transfer,
};

static int mtk_dsi_probe(struct platform_device *pdev)
{
	struct mtk_dsi *dsi;
	struct device *dev = &pdev->dev;
	int ret;

	dsi = devm_drm_bridge_alloc(dev, struct mtk_dsi, bridge,
				    &mtk_dsi_bridge_funcs);
	if (IS_ERR(dsi))
		return PTR_ERR(dsi);

	dsi->driver_data = of_device_get_match_data(dev);
	dsi->is_second_link = of_property_read_bool(dev->of_node,
						    "mediatek,dual-dsi-slave");

	dsi->engine_clk = devm_clk_get(dev, "engine");
	if (IS_ERR(dsi->engine_clk))
		return dev_err_probe(dev, PTR_ERR(dsi->engine_clk),
				     "Failed to get engine clock\n");


	dsi->digital_clk = devm_clk_get(dev, "digital");
	if (IS_ERR(dsi->digital_clk))
		return dev_err_probe(dev, PTR_ERR(dsi->digital_clk),
				     "Failed to get digital clock\n");

	dsi->hs_clk = devm_clk_get(dev, "hs");
	if (IS_ERR(dsi->hs_clk))
		return dev_err_probe(dev, PTR_ERR(dsi->hs_clk), "Failed to get hs clock\n");

	dsi->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(dsi->regs))
		return dev_err_probe(dev, PTR_ERR(dsi->regs), "Failed to ioremap memory\n");

	dsi->phy = devm_phy_get(dev, "dphy");
	if (IS_ERR(dsi->phy))
		return dev_err_probe(dev, PTR_ERR(dsi->phy), "Failed to get MIPI-DPHY\n");

	dsi->irq = platform_get_irq(pdev, 0);
	if (dsi->irq < 0)
		return dsi->irq;

	dsi->host.ops = &mtk_dsi_ops;
	dsi->host.dev = dev;

	init_waitqueue_head(&dsi->irq_wait_queue);

	platform_set_drvdata(pdev, dsi);

	ret = devm_request_irq(&pdev->dev, dsi->irq, mtk_dsi_irq,
			       IRQF_NO_AUTOEN, dev_name(&pdev->dev), dsi);
	if (ret)
		return dev_err_probe(&pdev->dev, ret, "Failed to request DSI irq\n");

	ret = devm_pm_runtime_enable(dev);
	if (ret)
		return ret;

	ret = mipi_dsi_host_register(&dsi->host);
	if (ret < 0)
		return dev_err_probe(dev, ret, "Failed to register DSI host\n");

	dsi->bridge.of_node = dev->of_node;
	dsi->bridge.type = DRM_MODE_CONNECTOR_DSI;

	return 0;
}

static void mtk_dsi_remove(struct platform_device *pdev)
{
	struct mtk_dsi *dsi = platform_get_drvdata(pdev);

	mtk_output_dsi_disable(dsi);
	mipi_dsi_host_unregister(&dsi->host);
}

static const struct mtk_dsi_driver_data mt8173_dsi_driver_data = {
	.reg_cmdq_off = 0x200,
	.reg_vm_cmd_off = 0x130,
	.reg_shadow_dbg_off = 0x190
};

static const struct mtk_dsi_driver_data mt2701_dsi_driver_data = {
	.reg_cmdq_off = 0x180,
	.reg_vm_cmd_off = 0x130,
	.reg_shadow_dbg_off = 0x190
};

static const struct mtk_dsi_driver_data mt8183_dsi_driver_data = {
	.reg_cmdq_off = 0x200,
	.reg_vm_cmd_off = 0x130,
	.reg_shadow_dbg_off = 0x190,
	.has_shadow_ctl = true,
	.has_size_ctl = true,
};

static const struct mtk_dsi_driver_data mt8186_dsi_driver_data = {
	.reg_cmdq_off = 0xd00,
	.reg_vm_cmd_off = 0x200,
	.reg_shadow_dbg_off = 0xc00,
	.has_shadow_ctl = true,
	.has_size_ctl = true,
};

static const struct mtk_dsi_driver_data mt8188_dsi_driver_data = {
	.reg_cmdq_off = 0xd00,
	.reg_vm_cmd_off = 0x200,
	.reg_shadow_dbg_off = 0xc00,
	.has_shadow_ctl = true,
	.has_size_ctl = true,
	.cmdq_long_packet_ctl = true,
	.support_per_frame_lp = true,
};

static const struct mtk_dsi_tx_buf_data mt6897_dsi_tx_buf = {
	.sram_lines = 2426,
	.sram_unit = 18,
	.buffer_unit = 32,
	.read_width = 9,
	.urgent_lo_us = 14,
	.urgent_hi_us = 15,
};

static const struct mtk_dsi_driver_data mt6897_dsi_driver_data = {
	.reg_cmdq_off = 0xd00,
	.reg_vm_cmd_off = 0x200,
	.reg_shadow_dbg_off = 0xc00,
	.has_size_ctl = true,
	.cmdq_long_packet_ctl = true,
	.support_per_frame_lp = true,
	.word_aligned_porches = true,
	.polled = true,
	.video_mode_cmds = true,
	.nominal_rate_mhz = 1004,
	.keep_shadow = true,
	.tx_buf = &mt6897_dsi_tx_buf,
};

static const struct of_device_id mtk_dsi_of_match[] = {
	{ .compatible = "mediatek,mt2701-dsi", .data = &mt2701_dsi_driver_data },
	{ .compatible = "mediatek,mt6897-dsi", .data = &mt6897_dsi_driver_data },
	{ .compatible = "mediatek,mt8167-dsi", .data = &mt2701_dsi_driver_data },
	{ .compatible = "mediatek,mt8173-dsi", .data = &mt8173_dsi_driver_data },
	{ .compatible = "mediatek,mt8183-dsi", .data = &mt8183_dsi_driver_data },
	{ .compatible = "mediatek,mt8186-dsi", .data = &mt8186_dsi_driver_data },
	{ .compatible = "mediatek,mt8188-dsi", .data = &mt8188_dsi_driver_data },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, mtk_dsi_of_match);

struct platform_driver mtk_dsi_driver = {
	.probe = mtk_dsi_probe,
	.remove = mtk_dsi_remove,
	.driver = {
		.name = "mtk-dsi",
		.of_match_table = mtk_dsi_of_match,
	},
};
