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

/*
 * These blocks only answer while their power domain is on, and the driver has
 * no way to tell. So their gates have no .is_enabled, see the ops in
 * clk-gate.c. A consumer has to power the domain up before it enables a gate.
 */
static const struct mtk_gate_regs ven_cg_regs = {
	.set_ofs = 0x4,
	.clr_ofs = 0x8,
	.sta_ofs = 0x0,
};

#define GATE_VEN(_id, _name, _shift) {				\
		.id = _id,					\
		.name = _name,					\
		.parent_name = "venc",				\
		.regs = &ven_cg_regs,				\
		.shift = _shift,				\
		.ops = &mtk_clk_gate_ops_setclr_inv_no_status,	\
	}

static const struct mtk_gate ven1_clks[] = {
	GATE_VEN(CLK_VEN1_CKE0_LARB, "ven1_cke0_larb", 0),
	GATE_VEN(CLK_VEN1_CKE1_VENC, "ven1_cke1_venc", 4),
	GATE_VEN(CLK_VEN1_CKE2_JPGENC, "ven1_cke2_jpgenc", 8),
	GATE_VEN(CLK_VEN1_CKE3_JPGDEC, "ven1_cke3_jpgdec", 12),
	GATE_VEN(CLK_VEN1_CKE4_JPGDEC_C1, "ven1_cke4_jpgdec_c1", 16),
	GATE_VEN(CLK_VEN1_CKE5_GALS, "ven1_cke5_gals", 28),
	GATE_VEN(CLK_VEN1_CKE6_GALS_SRAM, "ven1_cke6_gals_sram", 31),
};

static const struct mtk_clk_desc ven1_mcd = {
	.clks = ven1_clks,
	.num_clks = ARRAY_SIZE(ven1_clks),
};

static const struct mtk_gate ven2_clks[] = {
	GATE_VEN(CLK_VEN2_CKE0_LARB, "ven2_cke0_larb", 0),
	GATE_VEN(CLK_VEN2_CKE1_VENC, "ven2_cke1_venc", 4),
	GATE_VEN(CLK_VEN2_CKE2_JPGENC, "ven2_cke2_jpgenc", 8),
	GATE_VEN(CLK_VEN2_CKE3_JPGDEC, "ven2_cke3_jpgdec", 12),
	GATE_VEN(CLK_VEN2_CKE4_JPGDEC_C1, "ven2_cke4_jpgdec_c1", 16),
	GATE_VEN(CLK_VEN2_CKE5_GALS, "ven2_cke5_gals", 28),
	GATE_VEN(CLK_VEN2_CKE6_GALS_SRAM, "ven2_cke6_gals_sram", 31),
};

static const struct mtk_clk_desc ven2_mcd = {
	.clks = ven2_clks,
	.num_clks = ARRAY_SIZE(ven2_clks),
};

static const struct of_device_id of_match_clk_mt6897_venc[] = {
	{ .compatible = "mediatek,mt6897-vencsys", .data = &ven1_mcd },
	{ .compatible = "mediatek,mt6897-vencsys-c1", .data = &ven2_mcd },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6897_venc);

static struct platform_driver clk_mt6897_venc_drv = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6897-venc",
		.of_match_table = of_match_clk_mt6897_venc,
	},
};
module_platform_driver(clk_mt6897_venc_drv);

MODULE_DESCRIPTION("MediaTek MT6897 video encoder clocks driver");
MODULE_LICENSE("GPL");
