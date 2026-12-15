// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2023 MediaTek Inc.
 * Author: Benjamin Chao <benjamin.chao@mediatek.com>
 *
 * Copyright (c) 2026 buntOS contributors
 */
#include <dt-bindings/clock/mediatek,mt6897-clock.h>
#include <dt-bindings/reset/mediatek,mt6897-resets.h>

#include <linux/clk-provider.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>

#include "clk-gate.h"
#include "clk-mtk.h"

/*
 * Assert writes the bit to the SET register, deassert to the CLR register
 * right above it (MTK_RST_SET_CLR), as on MT8196.
 */
#define MT6897_UFSCFG_RST0_SET_OFFSET	0x48

static const struct mtk_gate_regs ufsao_cg_regs = {
	.set_ofs = 0x8,
	.clr_ofs = 0xc,
	.sta_ofs = 0x4,
};

#define GATE_UFSAO(_id, _name, _parent, _shift) {	\
		.id = _id,				\
		.name = _name,				\
		.parent_name = _parent,			\
		.regs = &ufsao_cg_regs,			\
		.shift = _shift,			\
		.ops = &mtk_clk_gate_ops_setclr,	\
	}

static const struct mtk_gate_regs ufspdn_cg_regs = {
	.set_ofs = 0x8,
	.clr_ofs = 0xc,
	.sta_ofs = 0x4,
};

#define GATE_UFSPDN(_id, _name, _parent, _shift) {	\
		.id = _id,				\
		.name = _name,				\
		.parent_name = _parent,			\
		.regs = &ufspdn_cg_regs,		\
		.shift = _shift,			\
		.ops = &mtk_clk_gate_ops_setclr,	\
	}

static const struct mtk_gate ufsao_clks[] = {
	GATE_UFSAO(CLK_UFSAO_UNIPRO_TX_SYM, "ufsao_unipro_tx_sym", "clk26m", 0),
	GATE_UFSAO(CLK_UFSAO_UNIPRO_RX_SYM0, "ufsao_unipro_rx_sym0", "clk26m", 1),
	GATE_UFSAO(CLK_UFSAO_UNIPRO_RX_SYM1, "ufsao_unipro_rx_sym1", "clk26m", 2),
	GATE_UFSAO(CLK_UFSAO_UNIPRO_SYS, "ufsao_unipro_sys", "ufs", 3),
};

static const struct mtk_gate ufspdn_clks[] = {
	GATE_UFSPDN(CLK_UFSPDN_UFSHCI_UFS, "ufspdn_ufshci_ufs", "ufs", 0),
	GATE_UFSPDN(CLK_UFSPDN_UFSHCI_AES, "ufspdn_ufshci_aes", "aes_ufsfde", 1),
};

static u16 ufscfg_rst_ofs[] = { MT6897_UFSCFG_RST0_SET_OFFSET };

static u16 ufsao_rst_idx_map[] = {
	[MT6897_UFSAO_RST_UFS_MPHY] = 8,
};

static u16 ufspdn_rst_idx_map[] = {
	[MT6897_UFSPDN_RST_UFS_UNIPRO] = 0,
	[MT6897_UFSPDN_RST_UFS_CRYPTO] = 1,
	[MT6897_UFSPDN_RST_UFSHCI] = 2,
};

static const struct mtk_clk_rst_desc ufsao_rst_desc = {
	.version = MTK_RST_SET_CLR,
	.rst_bank_ofs = ufscfg_rst_ofs,
	.rst_bank_nr = ARRAY_SIZE(ufscfg_rst_ofs),
	.rst_idx_map = ufsao_rst_idx_map,
	.rst_idx_map_nr = ARRAY_SIZE(ufsao_rst_idx_map),
};

static const struct mtk_clk_rst_desc ufspdn_rst_desc = {
	.version = MTK_RST_SET_CLR,
	.rst_bank_ofs = ufscfg_rst_ofs,
	.rst_bank_nr = ARRAY_SIZE(ufscfg_rst_ofs),
	.rst_idx_map = ufspdn_rst_idx_map,
	.rst_idx_map_nr = ARRAY_SIZE(ufspdn_rst_idx_map),
};

static const struct mtk_clk_desc ufsao_mcd = {
	.clks = ufsao_clks,
	.num_clks = ARRAY_SIZE(ufsao_clks),
	.rst_desc = &ufsao_rst_desc,
};

static const struct mtk_clk_desc ufspdn_mcd = {
	.clks = ufspdn_clks,
	.num_clks = ARRAY_SIZE(ufspdn_clks),
	.rst_desc = &ufspdn_rst_desc,
};

static const struct of_device_id of_match_clk_mt6897_ufs[] = {
	{ .compatible = "mediatek,mt6897-ufscfg-ao", .data = &ufsao_mcd },
	{ .compatible = "mediatek,mt6897-ufscfg-pdn", .data = &ufspdn_mcd },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, of_match_clk_mt6897_ufs);

static struct platform_driver clk_mt6897_ufs_drv = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6897-ufs",
		.of_match_table = of_match_clk_mt6897_ufs,
	},
};
module_platform_driver(clk_mt6897_ufs_drv);

MODULE_DESCRIPTION("MediaTek MT6897 ufscfg_ao and ufscfg_pdn clock controller driver");
MODULE_LICENSE("GPL");
