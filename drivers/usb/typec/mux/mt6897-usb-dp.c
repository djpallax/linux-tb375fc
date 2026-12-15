// SPDX-License-Identifier: GPL-2.0-only
/* MediaTek MT6897 USB SuperSpeed / DisplayPort lane selector. */
#include <linux/bitops.h>
#include <linux/err.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/usb/typec_dp.h>
#include <linux/usb/typec_mux.h>

#define MT6897_USB_DP_SEL            0x600
#define MT6897_USB_DP_REVERSE        BIT(18)
#define MT6897_USB_DP_FOUR_LANES     BIT(19)

struct mt6897_usb_dp {
	struct regmap *regmap;
	struct typec_switch_dev *sw;
	struct typec_mux_dev *mux;
};

static int mt6897_usb_dp_set_orientation(struct typec_switch_dev *sw,
					enum typec_orientation orientation)
{
	struct mt6897_usb_dp *selector = typec_switch_get_drvdata(sw);
	unsigned int mask = MT6897_USB_DP_REVERSE;
	unsigned int value = 0;

	if (orientation == TYPEC_ORIENTATION_REVERSE)
		value = MT6897_USB_DP_REVERSE;
	else if (orientation == TYPEC_ORIENTATION_NONE)
		mask |= MT6897_USB_DP_FOUR_LANES;

	return regmap_update_bits(selector->regmap, MT6897_USB_DP_SEL, mask, value);
}

static int mt6897_usb_dp_set_mode(struct typec_mux_dev *mux,
				 struct typec_mux_state *state)
{
	struct mt6897_usb_dp *selector = typec_mux_get_drvdata(mux);
	unsigned int value = 0;

	if (state->alt && state->mode >= TYPEC_STATE_MODAL) {
		if (state->alt->svid != USB_TYPEC_DP_SID)
			return -EOPNOTSUPP;

		switch (state->mode) {
		case TYPEC_DP_STATE_C:
		case TYPEC_DP_STATE_E:
			value = MT6897_USB_DP_FOUR_LANES;
			break;
		case TYPEC_DP_STATE_D:
			break;
		default:
			return -EOPNOTSUPP;
		}
	}

	return regmap_update_bits(selector->regmap, MT6897_USB_DP_SEL,
				  MT6897_USB_DP_FOUR_LANES, value);
}

static int mt6897_usb_dp_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct typec_switch_desc sw = { };
	struct typec_mux_desc mux = { };
	struct mt6897_usb_dp *selector;
	struct device_node *pio;

	selector = devm_kzalloc(dev, sizeof(*selector), GFP_KERNEL);
	if (!selector)
		return -ENOMEM;

	/* The selector overlaps the GPIO resource. Map through its node. */
	pio = of_parse_phandle(dev->of_node, "mediatek,pinctrl", 0);
	if (!pio)
		return dev_err_probe(dev, -EINVAL, "Missing pinctrl phandle\n");
	selector->regmap = device_node_to_regmap(pio);
	of_node_put(pio);
	if (IS_ERR(selector->regmap))
		return dev_err_probe(dev, PTR_ERR(selector->regmap), "Cannot map selector\n");

	sw.fwnode = dev_fwnode(dev);
	sw.drvdata = selector;
	sw.set = mt6897_usb_dp_set_orientation;
	selector->sw = typec_switch_register(dev, &sw);
	if (IS_ERR(selector->sw))
		return PTR_ERR(selector->sw);

	mux.fwnode = dev_fwnode(dev);
	mux.drvdata = selector;
	mux.set = mt6897_usb_dp_set_mode;
	selector->mux = typec_mux_register(dev, &mux);
	if (IS_ERR(selector->mux)) {
		typec_switch_unregister(selector->sw);
		return PTR_ERR(selector->mux);
	}

	platform_set_drvdata(pdev, selector);
	return 0;
}

static void mt6897_usb_dp_remove(struct platform_device *pdev)
{
	struct mt6897_usb_dp *selector = platform_get_drvdata(pdev);

	typec_mux_unregister(selector->mux);
	typec_switch_unregister(selector->sw);
}

static const struct of_device_id mt6897_usb_dp_of_match[] = {
	{ .compatible = "mediatek,mt6897-usb-dp-selector" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6897_usb_dp_of_match);

static struct platform_driver mt6897_usb_dp_driver = {
	.probe = mt6897_usb_dp_probe,
	.remove = mt6897_usb_dp_remove,
	.driver = {
		.name = "mt6897-usb-dp-selector",
		.of_match_table = mt6897_usb_dp_of_match,
	},
};
module_platform_driver(mt6897_usb_dp_driver);

MODULE_DESCRIPTION("MediaTek MT6897 USB and DisplayPort lane selector");
MODULE_LICENSE("GPL");
