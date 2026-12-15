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
#define VLP_CLK_CFG_UPDATE	0x0004
#define VLP_CLK_CFG_0		0x0010
#define VLP_CLK_CFG_0_SET	0x0014
#define VLP_CLK_CFG_0_CLR	0x0018
#define VLP_CLK_CFG_1		0x0020
#define VLP_CLK_CFG_1_SET	0x0024
#define VLP_CLK_CFG_1_CLR	0x0028
#define VLP_CLK_CFG_2		0x0030
#define VLP_CLK_CFG_2_SET	0x0034
#define VLP_CLK_CFG_2_CLR	0x0038
#define VLP_CLK_CFG_3		0x0040
#define VLP_CLK_CFG_3_SET	0x0044
#define VLP_CLK_CFG_3_CLR	0x0048
#define VLP_CLK_CFG_4		0x0050
#define VLP_CLK_CFG_4_SET	0x0054
#define VLP_CLK_CFG_4_CLR	0x0058
#define VLP_CLK_CFG_5		0x0060
#define VLP_CLK_CFG_5_SET	0x0064
#define VLP_CLK_CFG_5_CLR	0x0068

/* MUX SHIFT */
#define TOP_MUX_SCP_SHIFT			0
#define TOP_MUX_SCP_SPI_SHIFT			1
#define TOP_MUX_SCP_IIC_SHIFT			2
#define TOP_MUX_SCP_SPI_HIGH_SPD_SHIFT		3
#define TOP_MUX_SCP_IIC_HIGH_SPD_SHIFT		4
#define TOP_MUX_PWRAP_ULPOSC_SHIFT		5
#define TOP_MUX_SPMI_M_MST_SHIFT		7
#define TOP_MUX_SPMI_P_MST_SHIFT		8
#define TOP_MUX_DVFSRC_SHIFT			9
#define TOP_MUX_PWM_VLP_SHIFT			10
#define TOP_MUX_AXI_VLP_SHIFT			11
#define TOP_MUX_SYSTIMER_26M_SHIFT		12
#define TOP_MUX_SSPM_SHIFT			13
#define TOP_MUX_SRCK_SHIFT			14
#define TOP_MUX_SRAMRC_SHIFT			15
#define TOP_MUX_CAMTG_SHIFT			16
#define TOP_MUX_IPS_SHIFT			17
#define TOP_MUX_ULPOSC_SSPM_SHIFT		19
#define TOP_MUX_CCUSYS_SHIFT			20
#define TOP_MUX_CCUTM_SHIFT			21

static const char * const vlp_scp_parents[] = {
	"clk26m",
	"mmpll_d3",
	"univpll_d3",
	"mainpll_d3",
	"univpll_d6",
	"apll1",
	"mainpll_d4",
	"tvdpll",
	"mainpll_d6",
	"osc_d20"
};

static const char * const vlp_scp_bus_parents[] = {
	"clk26m",
	"mainpll_d7_d2",
	"mainpll_d5_d4",
	"osc_d20"
};

static const char * const vlp_scp_bus_hspd_parents[] = {
	"clk26m",
	"mainpll_d7",
	"mainpll_d7_d2",
	"mainpll_d5_d4",
	"osc_d20"
};

static const char * const vlp_pwrap_ulposc_parents[] = {
	"clk26m",
	"osc_d20",
	"osc_d14",
	"osc_d16",
	"osc_d32",
	"mainpll_d7_d8"
};

static const char * const vlp_spmi_parents[] = {
	"clk26m",
	"f26m_d2",
	"osc_d16",
	"osc_d20",
	"osc_d32",
	"osc_d14",
	"clk32k",
	"mainpll_d7_d8"
};

static const char * const vlp_26m_parents[] = {
	"clk26m",
	"osc_d20"
};

static const char * const vlp_pwm_vlp_parents[] = {
	"clk26m",
	"osc_d8",
	"clk32k",
	"osc_d20",
	"mainpll_d4_d8"
};

static const char * const vlp_axi_vlp_parents[] = {
	"clk26m",
	"osc_d20",
	"osc_d4",
	"mainpll_d7_d4",
	"mainpll_d7_d2"
};

static const char * const vlp_sspm_parents[] = {
	"clk26m",
	"osc_d20",
	"mainpll_d5_d2",
	"osc_d2",
	"mainpll_d6"
};

static const char * const vlp_camtg_parents[] = {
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

static const char * const vlp_ips_parents[] = {
	"clk26m",
	"mainpll_d4_d2",
	"mainpll_d4"
};

static const char * const vlp_ulposc_sspm_parents[] = {
	"osc_d2",
	"univpll_d5_d2"
};

static const char * const vlp_ccusys_parents[] = {
	"clk26m",
	"univpll_d3",
	"mainpll_d3",
	"imgpll_d2",
	"mainpll_d4",
	"univpll_d5",
	"mmpll_d6",
	"univpll_d6",
	"mmpll_d7",
	"univpll_d4_d2",
	"mmpll_d5_d2",
	"osc_d3",
	"osc_d4"
};

static const char * const vlp_ccutm_parents[] = {
	"clk26m",
	"univpll_d6_d2",
	"univpll_d6_d4",
	"osc_d3",
	"osc_d4"
};

static const struct mtk_mux vlp_muxes[] = {
	/* VLP_CLK_CFG_0 */
	MUX_GATE_CLR_SET_UPD(CLK_VLP_SCP, "vlp_scp",
		vlp_scp_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 0, 4,
		7, VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SCP_SPI, "vlp_scp_spi",
		vlp_scp_bus_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 8, 2,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_SPI_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SCP_IIC, "vlp_scp_iic",
		vlp_scp_bus_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 16, 2,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_IIC_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SCP_SPI_HIGH_SPD, "vlp_scp_spi_hspd",
		vlp_scp_bus_hspd_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 24, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_SPI_HIGH_SPD_SHIFT),
	/* VLP_CLK_CFG_1 */
	MUX_CLR_SET_UPD(CLK_VLP_SCP_IIC_HIGH_SPD, "vlp_scp_iic_hspd",
		vlp_scp_bus_hspd_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 0, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_IIC_HIGH_SPD_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_PWRAP_ULPOSC, "vlp_pwrap_ulposc",
		vlp_pwrap_ulposc_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 8, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_PWRAP_ULPOSC_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SPMI_M_MST, "vlp_spmi_m",
		vlp_spmi_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 24, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SPMI_M_MST_SHIFT),
	/* VLP_CLK_CFG_2 */
	MUX_CLR_SET_UPD(CLK_VLP_SPMI_P_MST, "vlp_spmi_p",
		vlp_spmi_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 0, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SPMI_P_MST_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_DVFSRC, "vlp_dvfsrc",
		vlp_26m_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 8, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_DVFSRC_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_PWM_VLP, "vlp_pwm_vlp",
		vlp_pwm_vlp_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 16, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_PWM_VLP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_AXI_VLP, "vlp_axi_vlp",
		vlp_axi_vlp_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 24, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_AXI_VLP_SHIFT),
	/* VLP_CLK_CFG_3 */
	MUX_CLR_SET_UPD(CLK_VLP_SYSTIMER_26M, "vlp_systimer_26m",
		vlp_26m_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 0, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SYSTIMER_26M_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SSPM, "vlp_sspm",
		vlp_sspm_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 8, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SSPM_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SRCK, "vlp_srck",
		vlp_26m_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 16, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SRCK_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_SRAMRC, "vlp_sramrc",
		vlp_26m_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 24, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SRAMRC_SHIFT),
	/* VLP_CLK_CFG_4 */
	MUX_GATE_CLR_SET_UPD(CLK_VLP_CAMTG, "vlp_camtg",
		vlp_camtg_parents, VLP_CLK_CFG_4, VLP_CLK_CFG_4_SET,
		VLP_CLK_CFG_4_CLR, 0, 4,
		7, VLP_CLK_CFG_UPDATE, TOP_MUX_CAMTG_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_IPS, "vlp_ips",
		vlp_ips_parents, VLP_CLK_CFG_4, VLP_CLK_CFG_4_SET,
		VLP_CLK_CFG_4_CLR, 8, 2,
		VLP_CLK_CFG_UPDATE, TOP_MUX_IPS_SHIFT),
	MUX_CLR_SET(CLK_VLP_26M_SSPM, "vlp_26m_sspm",
		vlp_26m_parents, VLP_CLK_CFG_4, VLP_CLK_CFG_4_SET,
		VLP_CLK_CFG_4_CLR, 16, 1),
	MUX_CLR_SET_UPD(CLK_VLP_ULPOSC_SSPM, "vlp_ulposc_sspm",
		vlp_ulposc_sspm_parents, VLP_CLK_CFG_4, VLP_CLK_CFG_4_SET,
		VLP_CLK_CFG_4_CLR, 24, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_ULPOSC_SSPM_SHIFT),
	/* VLP_CLK_CFG_5 */
	MUX_GATE_CLR_SET_UPD(CLK_VLP_CCUSYS, "vlp_ccusys",
		vlp_ccusys_parents, VLP_CLK_CFG_5, VLP_CLK_CFG_5_SET,
		VLP_CLK_CFG_5_CLR, 0, 4,
		7, VLP_CLK_CFG_UPDATE, TOP_MUX_CCUSYS_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_VLP_CCUTM, "vlp_ccutm",
		vlp_ccutm_parents, VLP_CLK_CFG_5, VLP_CLK_CFG_5_SET,
		VLP_CLK_CFG_5_CLR, 8, 3,
		15, VLP_CLK_CFG_UPDATE, TOP_MUX_CCUTM_SHIFT),
};

static const struct mtk_clk_desc vlpck_desc = {
	.mux_clks = vlp_muxes,
	.num_mux_clks = ARRAY_SIZE(vlp_muxes),
};

static const struct of_device_id of_match_clk_mt6897_vlpck[] = {
	{ .compatible = "mediatek,mt6897-vlpckgen", .data = &vlpck_desc },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6897_vlpck);

static struct platform_driver clk_mt6897_vlpck_drv = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6897-vlpck",
		.of_match_table = of_match_clk_mt6897_vlpck,
	},
};
module_platform_driver(clk_mt6897_vlpck_drv);

MODULE_DESCRIPTION("MediaTek MT6897 VLP clock generator driver");
MODULE_LICENSE("GPL");
