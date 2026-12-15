// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2023 MediaTek Inc.
 * Author: Benjamin Chao <benjamin.chao@mediatek.com>
 *
 * Copyright (c) 2026 buntOS contributors
 */
#include <dt-bindings/clock/mediatek,mt6897-clock.h>

#include <linux/clk-provider.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>

#include "clk-gate.h"
#include "clk-mtk.h"

static const struct mtk_gate_regs peri_ao0_cg_regs = {
	.set_ofs = 0x24,
	.clr_ofs = 0x28,
	.sta_ofs = 0x10,
};

static const struct mtk_gate_regs peri_ao0_hwv_regs = {
	.set_ofs = 0x0078,
	.clr_ofs = 0x007c,
	.sta_ofs = 0x1c3c,
};

static const struct mtk_gate_regs peri_ao1_cg_regs = {
	.set_ofs = 0x2c,
	.clr_ofs = 0x30,
	.sta_ofs = 0x14,
};

static const struct mtk_gate_regs peri_ao2_cg_regs = {
	.set_ofs = 0x34,
	.clr_ofs = 0x38,
	.sta_ofs = 0x18,
};

#define GATE_PERI_AO0(_id, _name, _parent, _shift) {	\
		.id = _id,				\
		.name = _name,				\
		.parent_name = _parent,			\
		.regs = &peri_ao0_cg_regs,		\
		.shift = _shift,			\
		.ops = &mtk_clk_gate_ops_setclr,	\
	}

#define GATE_HWV_PERI_AO0(_id, _name, _parent, _shift) {	\
		.id = _id,					\
		.name = _name,					\
		.parent_name = _parent,				\
		.regs = &peri_ao0_cg_regs,			\
		.hwv_regs = &peri_ao0_hwv_regs,			\
		.shift = _shift,				\
		.ops = &mtk_clk_gate_hwv_ops_setclr,		\
	}

#define GATE_PERI_AO1(_id, _name, _parent, _shift) {	\
		.id = _id,				\
		.name = _name,				\
		.parent_name = _parent,			\
		.regs = &peri_ao1_cg_regs,		\
		.shift = _shift,			\
		.ops = &mtk_clk_gate_ops_setclr,	\
	}

#define GATE_PERI_AO2(_id, _name, _parent, _shift) {	\
		.id = _id,				\
		.name = _name,				\
		.parent_name = _parent,			\
		.regs = &peri_ao2_cg_regs,		\
		.shift = _shift,			\
		.ops = &mtk_clk_gate_ops_setclr,	\
	}

static const struct mtk_gate peri_ao_clks[] = {
	/* PERI_AO0 */
	GATE_PERI_AO0(CLK_PERI_AO_UART0, "peri_ao_uart0", "uart", 0),
	GATE_PERI_AO0(CLK_PERI_AO_UART1, "peri_ao_uart1", "uart", 1),
	GATE_PERI_AO0(CLK_PERI_AO_UART2, "peri_ao_uart2", "uart", 2),
	GATE_PERI_AO0(CLK_PERI_AO_UART3, "peri_ao_uart3", "uart", 3),
	GATE_PERI_AO0(CLK_PERI_AO_PWM_HCLK, "peri_ao_pwm_hclk", "peri_faxi", 4),
	GATE_PERI_AO0(CLK_PERI_AO_PWM_BCLK, "peri_ao_pwm_bclk", "pwm", 5),
	GATE_PERI_AO0(CLK_PERI_AO_PWM_FBCLK1, "peri_ao_pwm_fbclk1", "pwm", 6),
	GATE_PERI_AO0(CLK_PERI_AO_PWM_FBCLK2, "peri_ao_pwm_fbclk2", "pwm", 7),
	GATE_PERI_AO0(CLK_PERI_AO_PWM_FBCLK3, "peri_ao_pwm_fbclk3", "pwm", 8),
	GATE_PERI_AO0(CLK_PERI_AO_PWM_FBCLK4, "peri_ao_pwm_fbclk4", "pwm", 9),
	GATE_HWV_PERI_AO0(CLK_PERI_AO_DISP_PWM0, "peri_ao_disp_pwm0", "disp_pwm", 10),
	GATE_HWV_PERI_AO0(CLK_PERI_AO_DISP_PWM1, "peri_ao_disp_pwm1", "disp_pwm", 11),
	GATE_HWV_PERI_AO0(CLK_PERI_AO_SPI0_BCLK, "peri_ao_spi0_bclk", "spi0", 12),
	GATE_PERI_AO0(CLK_PERI_AO_SPI1_BCLK, "peri_ao_spi1_bclk", "spi1", 13),
	GATE_PERI_AO0(CLK_PERI_AO_SPI2_BCLK, "peri_ao_spi2_bclk", "spi2", 14),
	GATE_PERI_AO0(CLK_PERI_AO_SPI3_BCLK, "peri_ao_spi3_bclk", "spi3", 15),
	GATE_PERI_AO0(CLK_PERI_AO_SPI4_BCLK, "peri_ao_spi4_bclk", "spi4", 16),
	GATE_PERI_AO0(CLK_PERI_AO_SPI5_BCLK, "peri_ao_spi5_bclk", "spi5", 17),
	GATE_PERI_AO0(CLK_PERI_AO_SPI6_BCLK, "peri_ao_spi6_bclk", "spi6", 18),
	GATE_PERI_AO0(CLK_PERI_AO_SPI7_BCLK, "peri_ao_spi7_bclk", "spi7", 19),
	/* PERI_AO1 */
	GATE_PERI_AO1(CLK_PERI_AO_DMA_BCLK, "peri_ao_dma_bclk", "peri_faxi", 1),
	GATE_PERI_AO1(CLK_PERI_AO_SSUSB0_FRMCNT, "peri_ao_ssusb0_frmcnt", "univpll_192m_d4", 4),
	GATE_PERI_AO1(CLK_PERI_AO_MSDC1, "peri_ao_msdc1", "msdc30_1", 10),
	GATE_PERI_AO1(CLK_PERI_AO_MSDC1_FCLK, "peri_ao_msdc1_fclk", "peri_faxi", 11),
	GATE_PERI_AO1(CLK_PERI_AO_MSDC1_HCLK, "peri_ao_msdc1_hclk", "peri_faxi", 12),
	GATE_PERI_AO1(CLK_PERI_AO_MSDC2, "peri_ao_msdc2", "msdc30_2", 13),
	GATE_PERI_AO1(CLK_PERI_AO_MSDC2_FCLK, "peri_ao_msdc2_fclk", "peri_faxi", 14),
	GATE_PERI_AO1(CLK_PERI_AO_MSDC2_HCLK, "peri_ao_msdc2_hclk", "peri_faxi", 15),
	/* PERI_AO2 */
	GATE_PERI_AO2(CLK_PERI_AO_AUDIO_SLV_CK, "peri_ao_audio_slv_ck", "peri_faxi", 0),
	GATE_PERI_AO2(CLK_PERI_AO_AUDIO_MST_CK, "peri_ao_audio_mst_ck", "peri_faxi", 1),
	GATE_PERI_AO2(CLK_PERI_AO_AUDIO_INTBUS_CK, "peri_ao_aud_intbusck", "aud_intbus", 2),
};

static const struct mtk_clk_desc peri_ao_mcd = {
	.clks = peri_ao_clks,
	.num_clks = ARRAY_SIZE(peri_ao_clks),
};

static const struct of_device_id of_match_clk_mt6897_peri_ao[] = {
	{ .compatible = "mediatek,mt6897-pericfg-ao", .data = &peri_ao_mcd },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6897_peri_ao);

static struct platform_driver clk_mt6897_peri_ao_drv = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6897-peri-ao",
		.of_match_table = of_match_clk_mt6897_peri_ao,
	},
};
module_platform_driver(clk_mt6897_peri_ao_drv);

MODULE_DESCRIPTION("MediaTek MT6897 pericfg_ao clock controller driver");
MODULE_LICENSE("GPL");
