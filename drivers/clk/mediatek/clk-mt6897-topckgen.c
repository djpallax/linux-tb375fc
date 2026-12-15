// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2023 MediaTek Inc.
 * Author: Benjamin Chao <benjamin.chao@mediatek.com>
 *
 * Copyright (c) 2026 buntOS contributors
 */
#include <dt-bindings/clock/mediatek,mt6897-clock.h>

#include <linux/clk.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>

#include "clk-mtk.h"
#include "clk-mux.h"

/* MUX SEL REG */
#define CLK_CFG_UPDATE		0x0004
#define CLK_CFG_UPDATE1		0x0008
#define CLK_CFG_UPDATE2		0x000c
#define CLK_CFG_0		0x0010
#define CLK_CFG_0_SET		0x0014
#define CLK_CFG_0_CLR		0x0018
#define CLK_CFG_1		0x0020
#define CLK_CFG_1_SET		0x0024
#define CLK_CFG_1_CLR		0x0028
#define CLK_CFG_2		0x0030
#define CLK_CFG_2_SET		0x0034
#define CLK_CFG_2_CLR		0x0038
#define CLK_CFG_3		0x0040
#define CLK_CFG_3_SET		0x0044
#define CLK_CFG_3_CLR		0x0048
#define CLK_CFG_4		0x0050
#define CLK_CFG_4_SET		0x0054
#define CLK_CFG_4_CLR		0x0058
#define CLK_CFG_5		0x0060
#define CLK_CFG_5_SET		0x0064
#define CLK_CFG_5_CLR		0x0068
#define CLK_CFG_6		0x0070
#define CLK_CFG_6_SET		0x0074
#define CLK_CFG_6_CLR		0x0078
#define CLK_CFG_7		0x0080
#define CLK_CFG_7_SET		0x0084
#define CLK_CFG_7_CLR		0x0088
#define CLK_CFG_8		0x0090
#define CLK_CFG_8_SET		0x0094
#define CLK_CFG_8_CLR		0x0098
#define CLK_CFG_9		0x00a0
#define CLK_CFG_9_SET		0x00a4
#define CLK_CFG_9_CLR		0x00a8
#define CLK_CFG_10		0x00b0
#define CLK_CFG_10_SET		0x00b4
#define CLK_CFG_10_CLR		0x00b8
#define CLK_CFG_11		0x00c0
#define CLK_CFG_11_SET		0x00c4
#define CLK_CFG_11_CLR		0x00c8
#define CLK_CFG_12		0x00d0
#define CLK_CFG_12_SET		0x00d4
#define CLK_CFG_12_CLR		0x00d8
#define CLK_CFG_13		0x00e0
#define CLK_CFG_13_SET		0x00e4
#define CLK_CFG_13_CLR		0x00e8
#define CLK_CFG_14		0x00f0
#define CLK_CFG_14_SET		0x00f4
#define CLK_CFG_14_CLR		0x00f8
#define CLK_CFG_15		0x0100
#define CLK_CFG_15_SET		0x0104
#define CLK_CFG_15_CLR		0x0108
#define CLK_CFG_16		0x0110
#define CLK_CFG_16_SET		0x0114
#define CLK_CFG_16_CLR		0x0118
#define CLK_CFG_17		0x0120
#define CLK_CFG_17_SET		0x0124
#define CLK_CFG_17_CLR		0x0128
#define CLK_CFG_18		0x0130
#define CLK_CFG_18_SET		0x0134
#define CLK_CFG_18_CLR		0x0138
#define CLK_CFG_19		0x0140
#define CLK_CFG_19_SET		0x0144
#define CLK_CFG_19_CLR		0x0148
#define CLK_CFG_20		0x0150
#define CLK_CFG_20_SET		0x0154
#define CLK_CFG_20_CLR		0x0158
#define CLK_CFG_21		0x0160
#define CLK_CFG_21_SET		0x0164
#define CLK_CFG_21_CLR		0x0168
#define CLK_AUDDIV_0		0x0320
#define CLK_AUDDIV_2		0x0328
#define CLK_AUDDIV_3		0x0334
#define CLK_AUDDIV_4		0x0338
#define CLK_AUDDIV_5		0x033c

/* MUX SHIFT */
#define TOP_MUX_AXI_SHIFT			0
#define TOP_MUX_PERI_FAXI_SHIFT			1
#define TOP_MUX_UFS_FAXI_SHIFT			2
#define TOP_MUX_BUS_AXIMEM_SHIFT		3
#define TOP_MUX_DISP0_SHIFT			4
#define TOP_MUX_DISP1_SHIFT			5
#define TOP_MUX_OVL0_SHIFT			6
#define TOP_MUX_OVL1_SHIFT			7
#define TOP_MUX_MDP0_SHIFT			8
#define TOP_MUX_MDP1_SHIFT			9
#define TOP_MUX_MMINFRA_SHIFT			10
#define TOP_MUX_DSP_SHIFT			11
#define TOP_MUX_MFG_REF_SHIFT			12
#define TOP_MUX_MFGSC_REF_SHIFT			13
#define TOP_MUX_CAMTG2_SHIFT			14
#define TOP_MUX_CAMTG3_SHIFT			15
#define TOP_MUX_CAMTG4_SHIFT			16
#define TOP_MUX_CAMTG5_SHIFT			17
#define TOP_MUX_CAMTG6_SHIFT			18
#define TOP_MUX_CAMTG7_SHIFT			19
#define TOP_MUX_CAMTG8_SHIFT			20
#define TOP_MUX_UART_SHIFT			21
#define TOP_MUX_MSDC_MACRO_1P_SHIFT		22
#define TOP_MUX_MSDC_MACRO_2P_SHIFT		23
#define TOP_MUX_MSDC30_1_SHIFT			24
#define TOP_MUX_MSDC30_2_SHIFT			25
#define TOP_MUX_AUD_INTBUS_SHIFT		26
#define TOP_MUX_ATB_SHIFT			27
#define TOP_MUX_DP_SHIFT			28
#define TOP_MUX_DISP_PWM_SHIFT			29
#define TOP_MUX_USB_TOP_SHIFT			30
#define TOP_MUX_SSUSB_XHCI_SHIFT		0
#define TOP_MUX_I2C_SHIFT			1
#define TOP_MUX_SENINF_SHIFT			2
#define TOP_MUX_SENINF1_SHIFT			3
#define TOP_MUX_SENINF2_SHIFT			4
#define TOP_MUX_SENINF3_SHIFT			5
#define TOP_MUX_SENINF4_SHIFT			6
#define TOP_MUX_SENINF5_SHIFT			7
#define TOP_MUX_AUD_ENGEN1_SHIFT		9
#define TOP_MUX_AUD_ENGEN2_SHIFT		10
#define TOP_MUX_AES_UFSFDE_SHIFT		11
#define TOP_MUX_UFS_SHIFT			12
#define TOP_MUX_PEXTP_MBIST_SHIFT		14
#define TOP_MUX_AUD_1_SHIFT			15
#define TOP_MUX_AUD_2_SHIFT			16
#define TOP_MUX_ADSP_SHIFT			17
#define TOP_MUX_AUDIO_LOCAL_BUS_SHIFT		18
#define TOP_MUX_DPMAIF_MAIN_SHIFT		19
#define TOP_MUX_VENC_SHIFT			20
#define TOP_MUX_VDEC_SHIFT			21
#define TOP_MUX_PWM_SHIFT			22
#define TOP_MUX_AUDIO_H_SHIFT			23
#define TOP_MUX_MCUPM_SHIFT			24
#define TOP_MUX_MEM_SUB_SHIFT			25
#define TOP_MUX_PERI_FMEM_SUB_SHIFT		26
#define TOP_MUX_UFS_FMEM_SUB_SHIFT		27
#define TOP_MUX_EMI_N_SHIFT			28
#define TOP_MUX_EMI_S_SHIFT			29
#define TOP_MUX_CCU_AHB_SHIFT			30
#define TOP_MUX_AP2CONN_HOST_SHIFT		0
#define TOP_MUX_IMG1_SHIFT			1
#define TOP_MUX_IPE_SHIFT			2
#define TOP_MUX_MCU_ACP_SHIFT			3
#define TOP_MUX_MCU_L3GIC_SHIFT			4
#define TOP_MUX_MCU_INFRA_SHIFT			5
#define TOP_MUX_TL_SHIFT			7
#define TOP_MUX_PEXTP_FAXI_SHIFT		8
#define TOP_MUX_PEXTP_FMEM_SUB_SHIFT		9
#define TOP_MUX_EMI_INTERFACE_546_SHIFT		10
#define TOP_MUX_SPI0_SHIFT			11
#define TOP_MUX_SPI1_SHIFT			12
#define TOP_MUX_SPI2_SHIFT			13
#define TOP_MUX_SPI3_SHIFT			14
#define TOP_MUX_SPI4_SHIFT			15
#define TOP_MUX_SPI5_SHIFT			16
#define TOP_MUX_SPI6_SHIFT			17
#define TOP_MUX_SPI7_SHIFT			18
#define TOP_MUX_MMUP_SHIFT			19
#define TOP_MUX_DBGAO_26M_SHIFT			20
#define TOP_MUX_CAM_SHIFT			22
#define TOP_MUX_CAMTM_SHIFT			23
#define TOP_MUX_DPE_SHIFT			24

/* HW Voter REG */
#define HWV_CG_18_SET	0x0090
#define HWV_CG_18_CLR	0x0094
#define HWV_CG_18_DONE	0x1c48
#define HWV_CG_19_SET	0x0098
#define HWV_CG_19_CLR	0x009c
#define HWV_CG_19_DONE	0x1c4c
#define HWV_CG_20_SET	0x00a0
#define HWV_CG_20_CLR	0x00a4
#define HWV_CG_20_DONE	0x1c50
#define HWV_CG_21_SET	0x00a8
#define HWV_CG_21_CLR	0x00ac
#define HWV_CG_21_DONE	0x1c54
#define HWV_CG_22_SET	0x00b0
#define HWV_CG_22_CLR	0x00b4
#define HWV_CG_22_DONE	0x1c58

static DEFINE_SPINLOCK(mt6897_top_clk_lock);

static const struct mtk_fixed_factor top_divs[] = {
	FACTOR(CLK_TOP_MAINPLL_D3, "mainpll_d3", "mainpll", 1, 3),
	FACTOR(CLK_TOP_MAINPLL_D4, "mainpll_d4", "mainpll", 1, 4),
	FACTOR(CLK_TOP_MAINPLL_D4_D2, "mainpll_d4_d2", "mainpll", 1, 8),
	FACTOR(CLK_TOP_MAINPLL_D4_D4, "mainpll_d4_d4", "mainpll", 1, 16),
	FACTOR(CLK_TOP_MAINPLL_D4_D8, "mainpll_d4_d8", "mainpll", 1, 32),
	FACTOR(CLK_TOP_MAINPLL_D5, "mainpll_d5", "mainpll", 1, 5),
	FACTOR(CLK_TOP_MAINPLL_D5_D2, "mainpll_d5_d2", "mainpll", 1, 10),
	FACTOR(CLK_TOP_MAINPLL_D5_D4, "mainpll_d5_d4", "mainpll", 1, 20),
	FACTOR(CLK_TOP_MAINPLL_D6, "mainpll_d6", "mainpll", 1, 6),
	FACTOR(CLK_TOP_MAINPLL_D6_D2, "mainpll_d6_d2", "mainpll", 1, 12),
	FACTOR(CLK_TOP_MAINPLL_D7, "mainpll_d7", "mainpll", 1, 7),
	FACTOR(CLK_TOP_MAINPLL_D7_D2, "mainpll_d7_d2", "mainpll", 1, 14),
	FACTOR(CLK_TOP_MAINPLL_D7_D4, "mainpll_d7_d4", "mainpll", 1, 28),
	FACTOR(CLK_TOP_MAINPLL_D7_D8, "mainpll_d7_d8", "mainpll", 1, 56),
	FACTOR(CLK_TOP_MAINPLL_D9, "mainpll_d9", "mainpll", 1, 9),
	FACTOR(CLK_TOP_UNIVPLL_D3, "univpll_d3", "univpll", 1, 3),
	FACTOR(CLK_TOP_UNIVPLL_D4, "univpll_d4", "univpll", 1, 4),
	FACTOR(CLK_TOP_UNIVPLL_D4_D2, "univpll_d4_d2", "univpll", 1, 8),
	FACTOR(CLK_TOP_UNIVPLL_D4_D4, "univpll_d4_d4", "univpll", 1, 16),
	FACTOR(CLK_TOP_UNIVPLL_D4_D8, "univpll_d4_d8", "univpll", 1, 32),
	FACTOR(CLK_TOP_UNIVPLL_D5, "univpll_d5", "univpll", 1, 5),
	FACTOR(CLK_TOP_UNIVPLL_D5_D2, "univpll_d5_d2", "univpll", 1, 10),
	FACTOR(CLK_TOP_UNIVPLL_D5_D4, "univpll_d5_d4", "univpll", 1, 20),
	FACTOR(CLK_TOP_UNIVPLL_D6, "univpll_d6", "univpll", 1, 6),
	FACTOR(CLK_TOP_UNIVPLL_D6_D2, "univpll_d6_d2", "univpll", 1, 12),
	FACTOR(CLK_TOP_UNIVPLL_D6_D4, "univpll_d6_d4", "univpll", 1, 24),
	FACTOR(CLK_TOP_UNIVPLL_D6_D8, "univpll_d6_d8", "univpll", 1, 48),
	FACTOR(CLK_TOP_UNIVPLL_D6_D16, "univpll_d6_d16", "univpll", 1, 96),
	FACTOR(CLK_TOP_UNIVPLL_D7, "univpll_d7", "univpll", 1, 7),
	FACTOR(CLK_TOP_UNIVPLL_D7_D2, "univpll_d7_d2", "univpll", 1, 14),
	FACTOR(CLK_TOP_UNIVPLL_192M_D4, "univpll_192m_d4", "univpll", 1, 52),
	FACTOR(CLK_TOP_UNIVPLL_192M_D8, "univpll_192m_d8", "univpll", 1, 104),
	FACTOR(CLK_TOP_UNIVPLL_192M_D10, "univpll_192m_d10", "univpll", 1, 130),
	FACTOR(CLK_TOP_UNIVPLL_192M_D16, "univpll_192m_d16", "univpll", 1, 208),
	FACTOR(CLK_TOP_UNIVPLL_192M_D32, "univpll_192m_d32", "univpll", 1, 416),
	FACTOR(CLK_TOP_UNIVPLL_192M, "univpll_192m", "univpll", 1, 13),
	FACTOR(CLK_TOP_APLL1_D2, "apll1_d2", "apll1", 1, 2),
	FACTOR(CLK_TOP_APLL1_D4, "apll1_d4", "apll1", 1, 4),
	FACTOR(CLK_TOP_APLL1_D8, "apll1_d8", "apll1", 1, 8),
	FACTOR(CLK_TOP_APLL2_D2, "apll2_d2", "apll2", 1, 2),
	FACTOR(CLK_TOP_APLL2_D4, "apll2_d4", "apll2", 1, 4),
	FACTOR(CLK_TOP_APLL2_D8, "apll2_d8", "apll2", 1, 8),
	FACTOR(CLK_TOP_IMGPLL_D2, "imgpll_d2", "imgpll", 1, 2),
	FACTOR(CLK_TOP_IMGPLL_D5, "imgpll_d5", "imgpll", 1, 5),
	FACTOR(CLK_TOP_MMPLL_D3, "mmpll_d3", "mmpll", 1, 3),
	FACTOR(CLK_TOP_MMPLL_D4, "mmpll_d4", "mmpll", 1, 4),
	FACTOR(CLK_TOP_MMPLL_D4_D2, "mmpll_d4_d2", "mmpll", 1, 8),
	FACTOR(CLK_TOP_MMPLL_D5, "mmpll_d5", "mmpll", 1, 5),
	FACTOR(CLK_TOP_MMPLL_D5_D2, "mmpll_d5_d2", "mmpll", 1, 10),
	FACTOR(CLK_TOP_MMPLL_D6, "mmpll_d6", "mmpll", 1, 6),
	FACTOR(CLK_TOP_MMPLL_D6_D2, "mmpll_d6_d2", "mmpll", 1, 12),
	FACTOR(CLK_TOP_MMPLL_D7, "mmpll_d7", "mmpll", 1, 7),
	FACTOR(CLK_TOP_MMPLL_D9, "mmpll_d9", "mmpll", 1, 9),
	FACTOR(CLK_TOP_TVDPLL_D2, "tvdpll_d2", "tvdpll", 1, 2),
	FACTOR(CLK_TOP_TVDPLL_D4, "tvdpll_d4", "tvdpll", 1, 4),
	FACTOR(CLK_TOP_TVDPLL_D8, "tvdpll_d8", "tvdpll", 1, 8),
	FACTOR(CLK_TOP_TVDPLL_D16, "tvdpll_d16", "tvdpll", 1, 16),
	FACTOR(CLK_TOP_MSDCPLL_D2, "msdcpll_d2", "msdcpll", 1, 2),
	FACTOR(CLK_TOP_F26M_D2, "f26m_d2", "clk26m", 1, 2),
	FACTOR(CLK_TOP_OSC_D2, "osc_d2", "ulposc", 1, 2),
	FACTOR(CLK_TOP_OSC_D3, "osc_d3", "ulposc", 1, 3),
	FACTOR(CLK_TOP_OSC_D4, "osc_d4", "ulposc", 1, 4),
	FACTOR(CLK_TOP_OSC_D5, "osc_d5", "ulposc", 1, 5),
	FACTOR(CLK_TOP_OSC_D6, "osc_d6", "ulposc", 1, 6),
	FACTOR(CLK_TOP_OSC_D7, "osc_d7", "ulposc", 1, 7),
	FACTOR(CLK_TOP_OSC_D8, "osc_d8", "ulposc", 1, 8),
	FACTOR(CLK_TOP_OSC_D10, "osc_d10", "ulposc", 1, 10),
	FACTOR(CLK_TOP_OSC_D14, "osc_d14", "ulposc", 1, 14),
	FACTOR(CLK_TOP_OSC_D16, "osc_d16", "ulposc", 1, 16),
	FACTOR(CLK_TOP_OSC_D20, "osc_d20", "ulposc", 1, 20),
	FACTOR(CLK_TOP_OSC_D32, "osc_d32", "ulposc", 1, 32),
	FACTOR(CLK_TOP_OSC_D40, "osc_d40", "ulposc", 1, 40),
};

static const char * const axi_parents[] = {
	"clk26m",
	"mainpll_d4_d4",
	"mainpll_d7_d2",
	"osc_d4",
	"osc_d8",
	"osc_d20"
};

static const char * const faxi_parents[] = {
	"clk26m",
	"mainpll_d4_d4",
	"mainpll_d7_d2",
	"osc_d8"
};

static const char * const ufs_faxi_parents[] = {
	"clk26m",
	"mainpll_d7_d4",
	"osc_d8"
};

static const char * const bus_aximem_parents[] = {
	"clk26m",
	"osc_d20",
	"osc_d4",
	"mainpll_d7_d2",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6"
};

static const char * const disp_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d9",
	"univpll_d5_d2",
	"mainpll_d4_d2",
	"univpll_d4_d2",
	"mainpll_d6",
	"mmpll_d7",
	"univpll_d6",
	"mainpll_d5",
	"mmpll_d6",
	"mainpll_d4",
	"univpll_d4",
	"mmpll_d4"
};

static const char * const mdp_parents[] = {
	"clk26m",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d9",
	"univpll_d5_d2",
	"mainpll_d4_d2",
	"univpll_d4_d2",
	"mmpll_d4_d2",
	"univpll_d7",
	"mainpll_d6",
	"univpll_d6",
	"mainpll_d5",
	"mmpll_d6",
	"mainpll_d4",
	"univpll_d4",
	"mmpll_d4"
};

static const char * const mminfra_parents[] = {
	"clk26m",
	"osc_d4",
	"univpll_d6_d2",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d9",
	"mainpll_d4_d2",
	"mmpll_d4_d2",
	"univpll_d6",
	"mainpll_d5",
	"mmpll_d6",
	"univpll_d5",
	"mainpll_d4",
	"univpll_d4",
	"mmpll_d4"
};

static const char * const dsp_parents[] = {
	"clk26m",
	"osc_d5",
	"osc_d4",
	"osc_d3",
	"univpll_d6_d2",
	"osc_d2",
	"univpll_d4_d2",
	"ulposc"
};

static const char * const mfg_ref_parents[] = {
	"clk26m",
	"univpll_d6",
	"mainpll_d5_d2"
};

static const char * const camtg_parents[] = {
	"clk26m",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"tvdpll_d16",
	"osc_d40",
	"osc_d32",
	"osc_d20"
};

static const char * const uart_parents[] = {
	"clk26m",
	"univpll_d6_d8",
	"univpll_d6_d4"
};

static const char * const msdc_macro_parents[] = {
	"clk26m",
	"univpll_d6",
	"mainpll_d6",
	"univpll_d6_d2",
	"msdcpll"
};

static const char * const msdc30_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"mainpll_d6_d2",
	"univpll_d6_d4",
	"msdcpll_d2"
};

static const char * const aud_intbus_parents[] = {
	"clk26m",
	"mainpll_d4_d4",
	"mainpll_d7_d4"
};

static const char * const atb_parents[] = {
	"clk26m",
	"mainpll_d4_d2",
	"mainpll_d5_d2"
};

static const char * const dp_parents[] = {
	"clk26m",
	"tvdpll_d4",
	"tvdpll_d8",
	"tvdpll_d16"
};

static const char * const disp_pwm_parents[] = {
	"clk26m",
	"univpll_d6_d4",
	"osc_d4",
	"osc_d8",
	"osc_d32",
	"univpll_d5_d4",
	"mainpll_d4_d4"
};

static const char * const usb_parents[] = {
	"clk26m",
	"univpll_d5_d4",
	"univpll_d6_d4"
};

static const char * const i2c_parents[] = {
	"clk26m",
	"mainpll_d4_d8",
	"univpll_d5_d4",
	"mainpll_d4_d4"
};

static const char * const seninf_parents[] = {
	"clk26m",
	"mainpll_d4_d2",
	"univpll_d4_d2",
	"univpll_d7",
	"univpll_d6",
	"univpll_d5",
	"osc_d10",
	"osc_d8",
	"osc_d5",
	"osc_d4",
	"osc_d2"
};

static const char * const aud_engen1_parents[] = {
	"clk26m",
	"apll1_d4",
	"apll1_d8"
};

static const char * const aud_engen2_parents[] = {
	"clk26m",
	"apll2_d4",
	"apll2_d8"
};

static const char * const aes_ufsfde_parents[] = {
	"clk26m",
	"mainpll_d4",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mainpll_d4_d4",
	"univpll_d4_d2",
	"univpll_d6"
};

static const char * const ufs_parents[] = {
	"clk26m",
	"mainpll_d4_d2",
	"mainpll_d4_d4",
	"univpll_d4_d2",
	"mainpll_d6",
	"mainpll_d5",
	"univpll_d6",
	"mmpll_d6"
};

static const char * const pextp_mbist_parents[] = {
	"clk26m",
	"mmpll_d6_d2",
	"mainpll_d9",
	"univpll_d5_d2"
};

static const char * const aud_1_parents[] = {
	"clk26m",
	"apll1"
};

static const char * const aud_2_parents[] = {
	"clk26m",
	"apll2"
};

static const char * const adsp_parents[] = {
	"clk26m",
	"mainpll_d6",
	"mainpll_d5_d2",
	"univpll_d4_d4",
	"univpll_d4",
	"univpll_d6",
	"osc_d2",
	"adsppll"
};

static const char * const audio_local_bus_parents[] = {
	"clk26m",
	"mainpll_d5_d2",
	"univpll_d4",
	"univpll_d7_d2",
	"univpll_d6",
	"univpll_d5",
	"osc_d2"
};

static const char * const dpmaif_main_parents[] = {
	"clk26m",
	"univpll_d5",
	"mainpll_d5",
	"univpll_d6",
	"mainpll_d6",
	"mainpll_d4_d2",
	"univpll_d5_d2",
	"univpll_d4_d2"
};

static const char * const venc_parents[] = {
	"clk26m",
	"mmpll_d4_d2",
	"mainpll_d6",
	"univpll_d4_d2",
	"mainpll_d4_d2",
	"univpll_d6",
	"mmpll_d6",
	"mainpll_d5_d2",
	"mainpll_d3",
	"mmpll_d9",
	"mmpll_d4",
	"mainpll_d4",
	"univpll_d4",
	"univpll_d5",
	"univpll_d5_d2",
	"mainpll_d5"
};

static const char * const vdec_parents[] = {
	"clk26m",
	"mainpll_d7_d2",
	"mainpll_d6_d2",
	"mainpll_d4",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d4_d2",
	"univpll_d5_d2",
	"mainpll_d7",
	"univpll_d7",
	"mmpll_d7",
	"univpll_d6",
	"mainpll_d5",
	"tvdpll",
	"imgpll_d2"
};

static const char * const pwm_parents[] = {
	"clk26m",
	"univpll_d4_d8"
};

static const char * const audio_h_parents[] = {
	"clk26m",
	"apll1_d2",
	"apll2_d2"
};

static const char * const mcupm_parents[] = {
	"clk26m",
	"mainpll_d5_d2",
	"univpll_d6_d2",
	"mainpll_d6_d2"
};

static const char * const mem_sub_parents[] = {
	"clk26m",
	"osc_d20",
	"univpll_d4_d4",
	"osc_d4",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mmpll_d7",
	"mainpll_d5",
	"mmpll_d6",
	"univpll_d5",
	"mainpll_d4",
	"univpll_d4",
	"emipll",
	"mainpll_d4",
	"mainpll_d3"
};

static const char * const peri_fmem_sub_parents[] = {
	"clk26m",
	"univpll_d4_d4",
	"osc_d4",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mmpll_d7",
	"mainpll_d5",
	"mmpll_d6",
	"univpll_d5",
	"mainpll_d4",
	"univpll_d4"
};

static const char * const fmem_sub_parents[] = {
	"clk26m",
	"univpll_d4_d4",
	"osc_d4",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mmpll_d7",
	"mainpll_d5",
	"mmpll_d6",
	"univpll_d5",
	"mainpll_d4"
};

static const char * const emi_parents[] = {
	"clk26m",
	"mainpll_d6_d2",
	"osc_d4",
	"emipll"
};

static const char * const ccu_ahb_parents[] = {
	"clk26m",
	"osc_d3",
	"tvdpll",
	"mainpll_d4",
	"univpll_d5",
	"univpll_d6",
	"univpll_d4_d2",
	"mmpll_d5_d2"
};

static const char * const ap2conn_host_parents[] = {
	"clk26m",
	"mainpll_d7_d4"
};

static const char * const img1_parents[] = {
	"clk26m",
	"imgpll_d2",
	"univpll_d4",
	"mainpll_d4",
	"univpll_d5",
	"mmpll_d6",
	"univpll_d6",
	"mmpll_d7",
	"mmpll_d4_d2",
	"univpll_d4_d2",
	"mainpll_d4_d2",
	"imgpll_d5",
	"osc_d4",
	"osc_d3",
	"mmpll_d6_d2"
};

static const char * const ipe_parents[] = {
	"clk26m",
	"imgpll_d2",
	"mainpll_d4",
	"univpll_d6",
	"mainpll_d6",
	"mmpll_d4_d2",
	"univpll_d4_d2",
	"mmpll_d5_d2",
	"osc_d4",
	"osc_d3",
	"mmpll_d6_d2"
};

static const char * const mcu_acp_parents[] = {
	"clk26m",
	"mainpll_d7_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mainpll_d4",
	"univpll_d4"
};

static const char * const mcu_l3gic_parents[] = {
	"clk26m",
	"mainpll_d7_d2"
};

static const char * const mcu_infra_parents[] = {
	"clk26m",
	"mainpll_d7_d2",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6"
};

static const char * const tl_parents[] = {
	"clk26m",
	"univpll_d5_d4",
	"mainpll_d4_d4"
};

static const char * const emi_if_546_parents[] = {
	"clk26m",
	"mainpll_d4"
};

static const char * const spi0_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"univpll_192m",
	"mainpll_d6_d2",
	"univpll_d4_d4",
	"mainpll_d4_d4",
	"univpll_d5_d4",
	"univpll_d6_d4"
};

static const char * const spi_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"mainpll_d6_d2",
	"univpll_d4_d4",
	"mainpll_d4_d4",
	"univpll_d5_d4",
	"univpll_d6_d4",
	"mainpll_d7_d4"
};

static const char * const mmup_parents[] = {
	"clk26m",
	"mainpll_d5_d2",
	"mmpll_d4_d2",
	"univpll_d4",
	"mmpll_d4",
	"mainpll_d3"
};

static const char * const dbgao_26m_parents[] = {
	"clk26m",
	"osc_d20"
};

static const char * const cam_parents[] = {
	"clk26m",
	"mmpll_d4",
	"univpll_d4",
	"mainpll_d4",
	"univpll_d5",
	"mmpll_d6",
	"univpll_d6",
	"mmpll_d7",
	"univpll_d7",
	"univpll_d4_d2",
	"mmpll_d5_d2",
	"osc_d3",
	"osc_d4",
	"osc_d6",
	"osc_d8",
	"osc_d10"
};

static const char * const camtm_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"univpll_d6_d4",
	"osc_d3",
	"osc_d4"
};

static const char * const dpe_parents[] = {
	"clk26m",
	"imgpll_d2",
	"mmpll_d5",
	"univpll_d5",
	"mmpll_d6",
	"univpll_d6",
	"mmpll_d7",
	"univpll_d4_d2",
	"mmpll_d5_d2"
};

static const char * const apll_mck_parents[] = {
	"aud_1",
	"aud_2"
};

static const struct mtk_mux top_muxes[] = {
	/* CLK_CFG_0 */
	MUX_CLR_SET_UPD(CLK_TOP_AXI, "axi",
		axi_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 0, 3,
		CLK_CFG_UPDATE, TOP_MUX_AXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_PERI_FAXI, "peri_faxi",
		faxi_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 8, 2,
		CLK_CFG_UPDATE, TOP_MUX_PERI_FAXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_UFS_FAXI, "ufs_faxi",
		ufs_faxi_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 16, 2,
		CLK_CFG_UPDATE, TOP_MUX_UFS_FAXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_BUS_AXIMEM, "bus_aximem",
		bus_aximem_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 24, 3,
		CLK_CFG_UPDATE, TOP_MUX_BUS_AXIMEM_SHIFT),
	/* CLK_CFG_1 */
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_DISP0, "disp0", disp_parents,
		CLK_CFG_1, CLK_CFG_1_SET, CLK_CFG_1_CLR,
		HWV_CG_18_DONE, HWV_CG_18_SET, HWV_CG_18_CLR,
		0, 4, 7, CLK_CFG_UPDATE, TOP_MUX_DISP0_SHIFT),
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_DISP1, "disp1", disp_parents,
		CLK_CFG_1, CLK_CFG_1_SET, CLK_CFG_1_CLR,
		HWV_CG_18_DONE, HWV_CG_18_SET, HWV_CG_18_CLR,
		8, 4, 15, CLK_CFG_UPDATE, TOP_MUX_DISP1_SHIFT),
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_OVL0, "ovl0", disp_parents,
		CLK_CFG_1, CLK_CFG_1_SET, CLK_CFG_1_CLR,
		HWV_CG_18_DONE, HWV_CG_18_SET, HWV_CG_18_CLR,
		16, 4, 23, CLK_CFG_UPDATE, TOP_MUX_OVL0_SHIFT),
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_OVL1, "ovl1", disp_parents,
		CLK_CFG_1, CLK_CFG_1_SET, CLK_CFG_1_CLR,
		HWV_CG_18_DONE, HWV_CG_18_SET, HWV_CG_18_CLR,
		24, 4, 31, CLK_CFG_UPDATE, TOP_MUX_OVL1_SHIFT),
	/* CLK_CFG_2 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MDP0, "mdp0",
		mdp_parents, CLK_CFG_2, CLK_CFG_2_SET,
		CLK_CFG_2_CLR, 0, 4,
		7, CLK_CFG_UPDATE, TOP_MUX_MDP0_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MDP1, "mdp1",
		mdp_parents, CLK_CFG_2, CLK_CFG_2_SET,
		CLK_CFG_2_CLR, 8, 4,
		15, CLK_CFG_UPDATE, TOP_MUX_MDP1_SHIFT),
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_MMINFRA, "mminfra", mminfra_parents,
		CLK_CFG_2, CLK_CFG_2_SET, CLK_CFG_2_CLR,
		HWV_CG_19_DONE, HWV_CG_19_SET, HWV_CG_19_CLR,
		16, 4, 23, CLK_CFG_UPDATE, TOP_MUX_MMINFRA_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_DSP, "dsp",
		dsp_parents, CLK_CFG_2, CLK_CFG_2_SET,
		CLK_CFG_2_CLR, 24, 3,
		CLK_CFG_UPDATE, TOP_MUX_DSP_SHIFT),
	/* CLK_CFG_3 */
	MUX_GATE_CLR_SET_UPD_FLAGS(CLK_TOP_MFG_REF, "mfg_ref",
		mfg_ref_parents, CLK_CFG_3, CLK_CFG_3_SET,
		CLK_CFG_3_CLR, 0, 2,
		7, CLK_CFG_UPDATE, TOP_MUX_MFG_REF_SHIFT,
		CLK_SET_RATE_PARENT | CLK_IGNORE_UNUSED),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MFGSC_REF, "mfgsc_ref",
		mfg_ref_parents, CLK_CFG_3, CLK_CFG_3_SET,
		CLK_CFG_3_CLR, 8, 2,
		15, CLK_CFG_UPDATE, TOP_MUX_MFGSC_REF_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG2, "camtg2",
		camtg_parents, CLK_CFG_3, CLK_CFG_3_SET,
		CLK_CFG_3_CLR, 16, 4,
		23, CLK_CFG_UPDATE, TOP_MUX_CAMTG2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG3, "camtg3",
		camtg_parents, CLK_CFG_3, CLK_CFG_3_SET,
		CLK_CFG_3_CLR, 24, 4,
		31, CLK_CFG_UPDATE, TOP_MUX_CAMTG3_SHIFT),
	/* CLK_CFG_4 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG4, "camtg4",
		camtg_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 0, 4,
		7, CLK_CFG_UPDATE, TOP_MUX_CAMTG4_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG5, "camtg5",
		camtg_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 8, 4,
		15, CLK_CFG_UPDATE, TOP_MUX_CAMTG5_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG6, "camtg6",
		camtg_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 16, 4,
		23, CLK_CFG_UPDATE, TOP_MUX_CAMTG6_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG7, "camtg7",
		camtg_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 24, 4,
		31, CLK_CFG_UPDATE, TOP_MUX_CAMTG7_SHIFT),
	/* CLK_CFG_5 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG8, "camtg8",
		camtg_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 0, 4,
		7, CLK_CFG_UPDATE, TOP_MUX_CAMTG8_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_UART, "uart",
		uart_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 8, 2,
		15, CLK_CFG_UPDATE, TOP_MUX_UART_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC_MACRO_1P, "msdc_macro_1p",
		msdc_macro_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 16, 3,
		23, CLK_CFG_UPDATE, TOP_MUX_MSDC_MACRO_1P_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC_MACRO_2P, "msdc_macro_2p",
		msdc_macro_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 24, 3,
		31, CLK_CFG_UPDATE, TOP_MUX_MSDC_MACRO_2P_SHIFT),
	/* CLK_CFG_6 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC30_1, "msdc30_1",
		msdc30_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 0, 3,
		7, CLK_CFG_UPDATE, TOP_MUX_MSDC30_1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC30_2, "msdc30_2",
		msdc30_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 8, 3,
		15, CLK_CFG_UPDATE, TOP_MUX_MSDC30_2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_INTBUS, "aud_intbus",
		aud_intbus_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 16, 2,
		23, CLK_CFG_UPDATE, TOP_MUX_AUD_INTBUS_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_ATB, "atb",
		atb_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 24, 2,
		CLK_CFG_UPDATE, TOP_MUX_ATB_SHIFT),
	/* CLK_CFG_7 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_DP, "dp",
		dp_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 0, 2,
		7, CLK_CFG_UPDATE, TOP_MUX_DP_SHIFT),
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_DISP_PWM, "disp_pwm", disp_pwm_parents,
		CLK_CFG_7, CLK_CFG_7_SET, CLK_CFG_7_CLR,
		HWV_CG_20_DONE, HWV_CG_20_SET, HWV_CG_20_CLR,
		8, 3, 15, CLK_CFG_UPDATE, TOP_MUX_DISP_PWM_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_USB_TOP, "usb_top",
		usb_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 16, 2,
		23, CLK_CFG_UPDATE, TOP_MUX_USB_TOP_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SSUSB_XHCI, "ssusb_xhci",
		usb_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 24, 2,
		31, CLK_CFG_UPDATE1, TOP_MUX_SSUSB_XHCI_SHIFT),
	/* CLK_CFG_8 */
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_I2C, "i2c", i2c_parents,
		CLK_CFG_8, CLK_CFG_8_SET, CLK_CFG_8_CLR,
		HWV_CG_21_DONE, HWV_CG_21_SET, HWV_CG_21_CLR,
		0, 2, 7, CLK_CFG_UPDATE1, TOP_MUX_I2C_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF, "seninf",
		seninf_parents, CLK_CFG_8, CLK_CFG_8_SET,
		CLK_CFG_8_CLR, 8, 4,
		15, CLK_CFG_UPDATE1, TOP_MUX_SENINF_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF1, "seninf1",
		seninf_parents, CLK_CFG_8, CLK_CFG_8_SET,
		CLK_CFG_8_CLR, 16, 4,
		23, CLK_CFG_UPDATE1, TOP_MUX_SENINF1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF2, "seninf2",
		seninf_parents, CLK_CFG_8, CLK_CFG_8_SET,
		CLK_CFG_8_CLR, 24, 4,
		31, CLK_CFG_UPDATE1, TOP_MUX_SENINF2_SHIFT),
	/* CLK_CFG_9 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF3, "seninf3",
		seninf_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 0, 4,
		7, CLK_CFG_UPDATE1, TOP_MUX_SENINF3_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF4, "seninf4",
		seninf_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 8, 4,
		15, CLK_CFG_UPDATE1, TOP_MUX_SENINF4_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF5, "seninf5",
		seninf_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 16, 4,
		23, CLK_CFG_UPDATE1, TOP_MUX_SENINF5_SHIFT),
	/* CLK_CFG_10 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_ENGEN1, "aud_engen1",
		aud_engen1_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 0, 2,
		7, CLK_CFG_UPDATE1, TOP_MUX_AUD_ENGEN1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_ENGEN2, "aud_engen2",
		aud_engen2_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 8, 2,
		15, CLK_CFG_UPDATE1, TOP_MUX_AUD_ENGEN2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AES_UFSFDE, "aes_ufsfde",
		aes_ufsfde_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 16, 3,
		23, CLK_CFG_UPDATE1, TOP_MUX_AES_UFSFDE_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_UFS, "ufs",
		ufs_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 24, 3,
		31, CLK_CFG_UPDATE1, TOP_MUX_UFS_SHIFT),
	/* CLK_CFG_11 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_PEXTP_MBIST, "pextp_mbist",
		pextp_mbist_parents, CLK_CFG_11, CLK_CFG_11_SET,
		CLK_CFG_11_CLR, 8, 2,
		15, CLK_CFG_UPDATE1, TOP_MUX_PEXTP_MBIST_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_1, "aud_1",
		aud_1_parents, CLK_CFG_11, CLK_CFG_11_SET,
		CLK_CFG_11_CLR, 16, 1,
		23, CLK_CFG_UPDATE1, TOP_MUX_AUD_1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_2, "aud_2",
		aud_2_parents, CLK_CFG_11, CLK_CFG_11_SET,
		CLK_CFG_11_CLR, 24, 1,
		31, CLK_CFG_UPDATE1, TOP_MUX_AUD_2_SHIFT),
	/* CLK_CFG_12 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_ADSP, "adsp",
		adsp_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 0, 3,
		7, CLK_CFG_UPDATE1, TOP_MUX_ADSP_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUDIO_LOCAL_BUS, "audio_local_bus",
		audio_local_bus_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 8, 3,
		15, CLK_CFG_UPDATE1, TOP_MUX_AUDIO_LOCAL_BUS_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_DPMAIF_MAIN, "dpmaif_main",
		dpmaif_main_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 16, 3,
		CLK_CFG_UPDATE1, TOP_MUX_DPMAIF_MAIN_SHIFT),
	MUX_GATE_HWV_CLR_SET_UPD(CLK_TOP_VENC, "venc", venc_parents,
		CLK_CFG_12, CLK_CFG_12_SET, CLK_CFG_12_CLR,
		HWV_CG_22_DONE, HWV_CG_22_SET, HWV_CG_22_CLR,
		24, 4, 31, CLK_CFG_UPDATE1, TOP_MUX_VENC_SHIFT),
	/* CLK_CFG_13 */
	/* Gated by the VCP through IPI, so only the parent is handled here */
	MUX_CLR_SET_UPD(CLK_TOP_VDEC, "vdec",
		vdec_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 0, 4,
		CLK_CFG_UPDATE1, TOP_MUX_VDEC_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_PWM, "pwm",
		pwm_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 8, 1,
		15, CLK_CFG_UPDATE1, TOP_MUX_PWM_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUDIO_H, "audio_h",
		audio_h_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 16, 2,
		23, CLK_CFG_UPDATE1, TOP_MUX_AUDIO_H_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_MCUPM, "mcupm",
		mcupm_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 24, 2,
		CLK_CFG_UPDATE1, TOP_MUX_MCUPM_SHIFT),
	/* CLK_CFG_14 */
	MUX_CLR_SET_UPD(CLK_TOP_MEM_SUB, "mem_sub",
		mem_sub_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 0, 4,
		CLK_CFG_UPDATE1, TOP_MUX_MEM_SUB_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_PERI_FMEM_SUB, "peri_fmem_sub",
		peri_fmem_sub_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 8, 4,
		CLK_CFG_UPDATE1, TOP_MUX_PERI_FMEM_SUB_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_UFS_FMEM_SUB, "ufs_fmem_sub",
		fmem_sub_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 16, 4,
		CLK_CFG_UPDATE1, TOP_MUX_UFS_FMEM_SUB_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_EMI_N, "emi_n",
		emi_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 24, 2,
		CLK_CFG_UPDATE1, TOP_MUX_EMI_N_SHIFT),
	/* CLK_CFG_15 */
	MUX_CLR_SET_UPD(CLK_TOP_EMI_S, "emi_s",
		emi_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 0, 2,
		CLK_CFG_UPDATE1, TOP_MUX_EMI_S_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CCU_AHB, "ccu_ahb",
		ccu_ahb_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 8, 3,
		15, CLK_CFG_UPDATE2, TOP_MUX_CCU_AHB_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_AP2CONN_HOST, "ap2conn_host",
		ap2conn_host_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 16, 1,
		CLK_CFG_UPDATE2, TOP_MUX_AP2CONN_HOST_SHIFT),
	/* Gated by the VCP through IPI, so only the parent is handled here */
	MUX_CLR_SET_UPD(CLK_TOP_IMG1, "img1",
		img1_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 24, 4,
		CLK_CFG_UPDATE2, TOP_MUX_IMG1_SHIFT),
	/* CLK_CFG_16 */
	/* Gated by the VCP through IPI, so only the parent is handled here */
	MUX_CLR_SET_UPD(CLK_TOP_IPE, "ipe",
		ipe_parents, CLK_CFG_16, CLK_CFG_16_SET,
		CLK_CFG_16_CLR, 0, 4,
		CLK_CFG_UPDATE2, TOP_MUX_IPE_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_MCU_ACP, "mcu_acp",
		mcu_acp_parents, CLK_CFG_16, CLK_CFG_16_SET,
		CLK_CFG_16_CLR, 8, 3,
		CLK_CFG_UPDATE2, TOP_MUX_MCU_ACP_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_MCU_L3GIC, "mcu_l3gic",
		mcu_l3gic_parents, CLK_CFG_16, CLK_CFG_16_SET,
		CLK_CFG_16_CLR, 16, 1,
		CLK_CFG_UPDATE2, TOP_MUX_MCU_L3GIC_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_MCU_INFRA, "mcu_infra",
		mcu_infra_parents, CLK_CFG_16, CLK_CFG_16_SET,
		CLK_CFG_16_CLR, 24, 3,
		CLK_CFG_UPDATE2, TOP_MUX_MCU_INFRA_SHIFT),
	/* CLK_CFG_17 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_TL, "tl",
		tl_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 8, 2,
		15, CLK_CFG_UPDATE2, TOP_MUX_TL_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_PEXTP_FAXI, "pextp_faxi",
		faxi_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 16, 2,
		CLK_CFG_UPDATE2, TOP_MUX_PEXTP_FAXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_PEXTP_FMEM_SUB, "pextp_fmem_sub",
		fmem_sub_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 24, 4,
		CLK_CFG_UPDATE2, TOP_MUX_PEXTP_FMEM_SUB_SHIFT),
	/* CLK_CFG_18 */
	MUX_CLR_SET_UPD(CLK_TOP_EMI_IF_546, "emi_if_546",
		emi_if_546_parents, CLK_CFG_18, CLK_CFG_18_SET,
		CLK_CFG_18_CLR, 0, 1,
		CLK_CFG_UPDATE2, TOP_MUX_EMI_INTERFACE_546_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI0, "spi0",
		spi0_parents, CLK_CFG_18, CLK_CFG_18_SET,
		CLK_CFG_18_CLR, 8, 3,
		15, CLK_CFG_UPDATE2, TOP_MUX_SPI0_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI1, "spi1",
		spi_parents, CLK_CFG_18, CLK_CFG_18_SET,
		CLK_CFG_18_CLR, 16, 3,
		23, CLK_CFG_UPDATE2, TOP_MUX_SPI1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI2, "spi2",
		spi_parents, CLK_CFG_18, CLK_CFG_18_SET,
		CLK_CFG_18_CLR, 24, 3,
		31, CLK_CFG_UPDATE2, TOP_MUX_SPI2_SHIFT),
	/* CLK_CFG_19 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI3, "spi3",
		spi_parents, CLK_CFG_19, CLK_CFG_19_SET,
		CLK_CFG_19_CLR, 0, 3,
		7, CLK_CFG_UPDATE2, TOP_MUX_SPI3_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI4, "spi4",
		spi_parents, CLK_CFG_19, CLK_CFG_19_SET,
		CLK_CFG_19_CLR, 8, 3,
		15, CLK_CFG_UPDATE2, TOP_MUX_SPI4_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI5, "spi5",
		spi_parents, CLK_CFG_19, CLK_CFG_19_SET,
		CLK_CFG_19_CLR, 16, 3,
		23, CLK_CFG_UPDATE2, TOP_MUX_SPI5_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI6, "spi6",
		spi_parents, CLK_CFG_19, CLK_CFG_19_SET,
		CLK_CFG_19_CLR, 24, 3,
		31, CLK_CFG_UPDATE2, TOP_MUX_SPI6_SHIFT),
	/* CLK_CFG_20 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI7, "spi7",
		spi_parents, CLK_CFG_20, CLK_CFG_20_SET,
		CLK_CFG_20_CLR, 0, 3,
		7, CLK_CFG_UPDATE2, TOP_MUX_SPI7_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MMUP, "mmup",
		mmup_parents, CLK_CFG_20, CLK_CFG_20_SET,
		CLK_CFG_20_CLR, 8, 3,
		15, CLK_CFG_UPDATE2, TOP_MUX_MMUP_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_DBGAO_26M, "dbgao_26m",
		dbgao_26m_parents, CLK_CFG_20, CLK_CFG_20_SET,
		CLK_CFG_20_CLR, 16, 1,
		CLK_CFG_UPDATE2, TOP_MUX_DBGAO_26M_SHIFT),
	/* CLK_CFG_21 */
	/* Gated by the VCP through IPI, so only the parent is handled here */
	MUX_CLR_SET_UPD(CLK_TOP_CAM, "cam",
		cam_parents, CLK_CFG_21, CLK_CFG_21_SET,
		CLK_CFG_21_CLR, 0, 4,
		CLK_CFG_UPDATE2, TOP_MUX_CAM_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTM, "camtm",
		camtm_parents, CLK_CFG_21, CLK_CFG_21_SET,
		CLK_CFG_21_CLR, 8, 3,
		15, CLK_CFG_UPDATE2, TOP_MUX_CAMTM_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_DPE, "dpe",
		dpe_parents, CLK_CFG_21, CLK_CFG_21_SET,
		CLK_CFG_21_CLR, 16, 4,
		23, CLK_CFG_UPDATE2, TOP_MUX_DPE_SHIFT),
};

static const struct mtk_composite top_aud_divs[] = {
	MUX(CLK_TOP_APLL_I2SIN0_MCK, "apll_i2sin0_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 16, 1),
	MUX(CLK_TOP_APLL_I2SIN1_MCK, "apll_i2sin1_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 17, 1),
	MUX(CLK_TOP_APLL_I2SIN2_MCK, "apll_i2sin2_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 18, 1),
	MUX(CLK_TOP_APLL_I2SIN3_MCK, "apll_i2sin3_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 19, 1),
	MUX(CLK_TOP_APLL_I2SIN4_MCK, "apll_i2sin4_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 20, 1),
	MUX(CLK_TOP_APLL_I2SIN6_MCK, "apll_i2sin6_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 21, 1),
	MUX(CLK_TOP_APLL_I2SOUT0_MCK, "apll_i2sout0_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 22, 1),
	MUX(CLK_TOP_APLL_I2SOUT1_MCK, "apll_i2sout1_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 23, 1),
	MUX(CLK_TOP_APLL_I2SOUT2_MCK, "apll_i2sout2_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 24, 1),
	MUX(CLK_TOP_APLL_I2SOUT3_MCK, "apll_i2sout3_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 25, 1),
	MUX(CLK_TOP_APLL_I2SOUT4_MCK, "apll_i2sout4_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 26, 1),
	MUX(CLK_TOP_APLL_I2SOUT6_MCK, "apll_i2sout6_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 27, 1),
	MUX(CLK_TOP_APLL_FMI2S_MCK, "apll_fmi2s_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 28, 1),
	MUX(CLK_TOP_APLL_TDMOUT_MCK, "apll_tdmout_mck", apll_mck_parents,
	    CLK_AUDDIV_0, 29, 1),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SIN0, "apll12_div_i2sin0",
		 "apll_i2sin0_mck", CLK_AUDDIV_0, 0,
		 CLK_AUDDIV_2, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SIN1, "apll12_div_i2sin1",
		 "apll_i2sin1_mck", CLK_AUDDIV_0, 1,
		 CLK_AUDDIV_2, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SIN2, "apll12_div_i2sin2",
		 "apll_i2sin2_mck", CLK_AUDDIV_0, 2,
		 CLK_AUDDIV_2, 8, 16),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SIN3, "apll12_div_i2sin3",
		 "apll_i2sin3_mck", CLK_AUDDIV_0, 3,
		 CLK_AUDDIV_2, 8, 24),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SIN4, "apll12_div_i2sin4",
		 "apll_i2sin4_mck", CLK_AUDDIV_0, 4,
		 CLK_AUDDIV_3, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SIN6, "apll12_div_i2sin6",
		 "apll_i2sin6_mck", CLK_AUDDIV_0, 5,
		 CLK_AUDDIV_3, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SOUT0, "apll12_div_i2sout0",
		 "apll_i2sout0_mck", CLK_AUDDIV_0, 6,
		 CLK_AUDDIV_3, 8, 16),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SOUT1, "apll12_div_i2sout1",
		 "apll_i2sout1_mck", CLK_AUDDIV_0, 7,
		 CLK_AUDDIV_3, 8, 24),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SOUT2, "apll12_div_i2sout2",
		 "apll_i2sout2_mck", CLK_AUDDIV_0, 8,
		 CLK_AUDDIV_4, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SOUT3, "apll12_div_i2sout3",
		 "apll_i2sout3_mck", CLK_AUDDIV_0, 9,
		 CLK_AUDDIV_4, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SOUT4, "apll12_div_i2sout4",
		 "apll_i2sout4_mck", CLK_AUDDIV_0, 10,
		 CLK_AUDDIV_4, 8, 16),
	DIV_GATE(CLK_TOP_APLL12_DIV_I2SOUT6, "apll12_div_i2sout6",
		 "apll_i2sout6_mck", CLK_AUDDIV_0, 11,
		 CLK_AUDDIV_4, 8, 24),
	DIV_GATE(CLK_TOP_APLL12_DIV_FMI2S, "apll12_div_fmi2s",
		 "apll_fmi2s_mck", CLK_AUDDIV_0, 12,
		 CLK_AUDDIV_5, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_DIV_TDMOUT_M, "apll12_div_tdmout_m",
		 "apll_tdmout_mck", CLK_AUDDIV_0, 13,
		 CLK_AUDDIV_5, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_DIV_TDMOUT_B, "apll12_div_tdmout_b",
		 "apll_tdmout_mck", CLK_AUDDIV_0, 14,
		 CLK_AUDDIV_5, 8, 16),
};

static const struct mtk_clk_desc topck_desc = {
	.factor_clks = top_divs,
	.num_factor_clks = ARRAY_SIZE(top_divs),
	.mux_clks = top_muxes,
	.num_mux_clks = ARRAY_SIZE(top_muxes),
	.composite_clks = top_aud_divs,
	.num_composite_clks = ARRAY_SIZE(top_aud_divs),
	.clk_lock = &mt6897_top_clk_lock,
};

static const struct of_device_id of_match_clk_mt6897_topck[] = {
	{ .compatible = "mediatek,mt6897-topckgen", .data = &topck_desc },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6897_topck);

static struct platform_driver clk_mt6897_topck_drv = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6897-topck",
		.of_match_table = of_match_clk_mt6897_topck,
	},
};
module_platform_driver(clk_mt6897_topck_drv);

MODULE_DESCRIPTION("MediaTek MT6897 top clock generator driver");
MODULE_LICENSE("GPL");
