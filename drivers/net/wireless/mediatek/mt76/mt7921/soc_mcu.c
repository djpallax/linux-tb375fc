// SPDX-License-Identifier: BSD-3-Clause-Clear
/*
 * The MCU of the MT7921 on the MT6897 SoC bus: start, calibration data, and the
 * commands of a station.
 *
 * The bootloader has loaded the firmware, so there is nothing to download, and
 * there is no firmware file to read a release trailer from. The driver reports
 * the board's data to the ROM and asks it to start the image. After that the
 * command headers and the legacy command numbers are the ones of the MT7921.
 * It takes those and not the unified commands, in the vendor driver's layouts.
 */

#include <linux/etherdevice.h>
#include <linux/firmware.h>
#include <linux/ktime.h>
#include <linux/of.h>
#include <linux/platform_device.h>

#include "mt7921.h"
#include "soc.h"
#include "../mt76_connac2_mac.h"

/* Hands the driver's copy of the calibration data to the firmware, in pieces */
#define MT7921_SOC_CE_CMD_SET_NVRAM \
	(__MCU_CMD_FIELD_CE | FIELD_PREP(__MCU_CMD_FIELD_ID, 0x48))

/* What the firmware takes for what the unified commands do on the others */
#define MT7921_SOC_CE_CMD(_id) \
	(__MCU_CMD_FIELD_CE | FIELD_PREP(__MCU_CMD_FIELD_ID, (_id)))
#define MT7921_SOC_CMD_KEY		MT7921_SOC_CE_CMD(0x07)
#define MT7921_SOC_CMD_BSS_ACTIVATE	MT7921_SOC_CE_CMD(0x11)
#define MT7921_SOC_CMD_BSS_INFO		MT7921_SOC_CE_CMD(0x12)
#define MT7921_SOC_CMD_STA_UPDATE	MT7921_SOC_CE_CMD(0x13)
#define MT7921_SOC_CMD_STA_REMOVE	MT7921_SOC_CE_CMD(0x14)
#define MT7921_SOC_CMD_DBDC		MT7921_SOC_CE_CMD(0x28)

/* Values of the vendor driver's enumerations */
#define MT7921_SOC_MEDIA_CONNECTED	0
#define MT7921_SOC_MEDIA_DISCONNECTED	1
#define MT7921_SOC_OP_MODE_INFRA	0
#define MT7921_SOC_STA_TYPE_LEGACY_AP	(BIT(0) | BIT(6))
#define MT7921_SOC_STA_NONE		0xff
#define MT7921_SOC_STA_STATE_1		0
#define MT7921_SOC_STA_STATE_3		2
#define MT7921_SOC_STA_VERSION_HE	1
#define MT7921_SOC_RTS_LEGACY		3
#define MT7921_SOC_AUTH_OPEN		0
#define MT7921_SOC_AUTH_WPA2_PSK	7
#define MT7921_SOC_ENC_DISABLED		1
#define MT7921_SOC_ENC_CCMP		6
#define MT7921_SOC_DBDC_AUTO		0xff
#define MT7921_SOC_SCO_ABOVE		1
#define MT7921_SOC_SCO_BELOW		3
#define MT7921_SOC_CW_20_40		0
#define MT7921_SOC_CW_80		1
#define MT7921_SOC_CW_160		2
#define MT7921_SOC_CW_80P80		3
#define MT7921_SOC_PHY_HR_DSSS		0
#define MT7921_SOC_PHY_ERP		1
#define MT7921_SOC_PHY_OFDM		3
#define MT7921_SOC_PHY_HT		4
#define MT7921_SOC_PHY_VHT		5
#define MT7921_SOC_PHY_HE		6
#define MT7921_SOC_RATE_CCK_1M		0x00
#define MT7921_SOC_RATE_OFDM_6M		0x4b
#define MT7921_SOC_BA_LEGACY		64
#define MT7921_SOC_BA_HE		256
#define MT7921_SOC_CH_REQ		0
#define MT7921_SOC_CH_ABORT		1
#define MT7921_SOC_CIPHER_TKIP		2
#define MT7921_SOC_CIPHER_CCMP		4
#define MT7921_SOC_CIPHER_CCMP_256	10
#define MT7921_SOC_CIPHER_GCMP		11
#define MT7921_SOC_CIPHER_GCMP_256	12

struct mt7921_soc_bss_rlm {
	u8 bss_idx;
	u8 band;
	u8 chan;
	u8 sco;
	u8 erp_protect;
	u8 ht_protect;
	u8 gf_mode;
	u8 rifs_mode;
	__le16 ht_op3;
	__le16 ht_op2;
	u8 ht_op1;
	u8 short_preamble;
	u8 short_slot;
	u8 vht_width;
	u8 vht_s1;
	u8 vht_s2;
	__le16 vht_basic_mcs;
	u8 tx_nss;
	u8 rx_nss;
} __packed;

struct mt7921_soc_bss_info {
	u8 bss_idx;
	u8 conn_state;
	u8 op_mode;
	u8 ssid_len;
	u8 ssid[IEEE80211_MAX_SSID_LEN];
	u8 bssid[ETH_ALEN];
	u8 is_qbss;
	u8 version;
	__le16 op_rates;
	__le16 basic_rates;
	u8 ap_sta_idx;
	u8 rsv0;
	__le16 fixed_rate;
	u8 non_ht_phy;
	u8 auth_mode;
	u8 enc_status;
	u8 phy_types;
	u8 wapi;
	u8 is_ap;
	u8 bmc_wlan_idx;
	u8 hidden_ssid;
	u8 disconnect_thresh;
	u8 iot_act;
	u8 rsv1[2];
	__le32 private_data;
	struct mt7921_soc_bss_rlm rlm;
	u8 dbdc_band;
	u8 wmm_idx;
	u8 dbdc_action;
	u8 nss;
	u8 rsv2[2];
	u8 he_op[3];
	u8 bss_color;
	__le16 he_basic_mcs;
	u8 max_bssid_indicator;
	u8 mbssid_idx;
	u8 rsv3[12];
} __packed;

struct mt7921_soc_sta_rec {
	u8 sta_idx;
	u8 sta_type;
	u8 addr[ETH_ALEN];
	__le16 aid;
	__le16 listen_interval;
	u8 bss_idx;
	u8 phy_types;
	__le16 op_rates;
	__le16 basic_rates;
	u8 qos;
	u8 uapsd;
	u8 state;
	u8 mcs_set;
	u8 mcs32;
	u8 version;
	u8 rx_mcs[10];
	__le16 rx_highest;
	__le32 tx_rate_info;
	__le16 ht_cap;
	__le16 ht_ext_cap;
	__le32 txbf_cap;
	u8 ampdu_param;
	u8 asel_cap;
	u8 rcpi;
	u8 need_resp;
	u8 uapsd_ac;
	u8 uapsd_sp;
	u8 wlan_idx;
	u8 bmc_wlan_idx;
	__le32 vht_cap;
	__le16 vht_rx_mcs;
	__le16 vht_rx_highest;
	__le16 vht_tx_mcs;
	__le16 vht_tx_highest;
	u8 rts_policy;
	u8 vht_op_mode;
	u8 traffic_type;
	u8 tx_gf;
	u8 tx_sgi;
	u8 tx_stbc;
	__le16 fixed_rate;
	u8 tx_ampdu;
	u8 rx_ampdu;
	u8 rsv0[2];
	__le32 fixed_phy_rate;
	__le16 max_link_speed;
	__le16 min_link_speed;
	__le32 flags;
	union {
		struct {
			u8 tx;
			u8 rx;
			u8 rsv[2];
		} __packed ht;
		struct {
			__le16 tx;
			__le16 rx;
		} __packed he;
	} ba;
	__le16 pfmu_id;
	u8 bf_rsv[28];
	u8 mlr[2];
	u8 tx_amsdu_in_ampdu;
	u8 rx_amsdu_in_ampdu;
	u8 rsv1[2];
	__le32 tx_max_amsdu_len;
	u8 he_mac_cap[6];
	u8 he_phy_cap[11];
	u8 rsv2[3];
	__le16 he_rx_mcs_80;
	__le16 he_tx_mcs_80;
	__le16 he_rx_mcs_160;
	__le16 he_tx_mcs_160;
	__le16 he_rx_mcs_80p80;
	__le16 he_tx_mcs_80p80;
	__le16 he_6g_cap;
	u8 rsv3[30];
} __packed;

struct mt7921_soc_key {
	u8 add;
	u8 tx_key;
	u8 pairwise;
	u8 authenticator;
	u8 peer[ETH_ALEN];
	u8 bss_idx;
	u8 cipher;
	u8 key_id;
	u8 key_len;
	u8 wlan_idx;
	u8 mgmt_protection;
	u8 key[32];
	u8 rsc[16];
} __packed;

struct mt7921_soc_ch_privilege {
	u8 bss_idx;
	u8 token;
	u8 action;
	u8 chan;
	u8 sco;
	u8 band;
	u8 width;
	u8 center1;
	u8 center2;
	u8 req_type;
	u8 dbdc_band;
	u8 rsv0;
	__le32 max_interval;
	u8 rsv1[8];
} __packed;

/*
 * The channels of a country as this firmware knows them, by sets of channels. It
 * does not report TAG_CAP_SINGLE_SKU, and for those the vendor driver doesn't
 * send the list that mt76_connac_mcu_set_channel_domain() makes. That list runs
 * past what the firmware has room for from 8 channels on, and it doesn't answer
 * anything after that.
 */
#define MT7921_SOC_DOMAIN_SUBBANDS	7
/* In channel numbers */
#define MT7921_SOC_DOMAIN_SPAN_2G	1
#define MT7921_SOC_DOMAIN_SPAN_5G	4
#define MT7921_SOC_BW_20_40		0
#define MT7921_SOC_BW_20_40_80		2

struct mt7921_soc_domain {
	__le16 country;
	__le16 passive;
	struct {
		u8 reg_class;
		u8 band;
		u8 span;
		u8 first;
		u8 n_chan;
		u8 rsv[3];
	} __packed sub[MT7921_SOC_DOMAIN_SUBBANDS];
	u8 bw_2g;
	u8 bw_5g;
	u8 rsv[2];
} __packed;

#define MT7921_SOC_NVRAM_MIN_SIZE	2048
#define MT7921_SOC_NVRAM_MAX_SIZE	SZ_8K
/* After a fixed part with the MAC address comes a tag-length-value list */
#define MT7921_SOC_NVRAM_MAC_OFS	4
#define MT7921_SOC_NVRAM_TLV_OFS	256
#define MT7921_SOC_NVRAM_TLV_HDR	3
#define MT7921_SOC_NVRAM_FRAGMENT_SIZE	1500

#define MT7921_SOC_NVRAM_TAG_CTRL	0
/* What calibration needs of the list */
#define MT7921_SOC_NVRAM_TAG_2G4_COMMON	7
#define MT7921_SOC_NVRAM_TAG_5G_COMMON	8
#define MT7921_SOC_NVRAM_TAG_SYSTEM	9
#define MT7921_SOC_NVRAM_TAG_6G_COMMON	21
#define MT7921_SOC_NVRAM_TAG_FOR_CAL	BIT(7)
#define MT7921_SOC_NVRAM_FOR_CAL_MAX	1024UL

#define MT7921_SOC_PHY_ACTION_MAGIC	0x556789aa
#define MT7921_SOC_PHY_ACTION_VERSION	0x01
#define MT7921_SOC_PHY_ACTION_FORCE_CAL	0x01

enum {
	MT7921_SOC_PHY_TAG_NVRAM,
	MT7921_SOC_PHY_TAG_CAL,
	MT7921_SOC_PHY_TAG_COM_FEM,
	MT7921_SOC_PHY_TAG_LAA,
};

struct mt7921_soc_phy_action {
	__le32 magic;
	u8 n_tag;
	u8 version;
	__le16 len;
} __packed;

struct mt7921_soc_phy_tlv {
	__le16 tag;
	__le16 len;
} __packed;

struct mt7921_soc_phy_cal {
	u8 cmd;
	u8 save_result;
	u8 skip_cal;
	u8 rsv;
} __packed;

struct mt7921_soc_phy_laa {
	__le32 chip_id;
	__le32 n_pin;
	struct {
		__le16 gpio;
		u8 wf_mode;
		u8 md_mode;
	} __packed pin[8];
} __packed;

struct mt7921_soc_phy_rsp {
	struct mt7921_soc_phy_action hdr;
	struct mt7921_soc_phy_tlv tlv;
	u8 event;
	u8 status;
	u8 rsv[2];
	__le32 emi_addr;
	__le32 emi_len;
	__le32 temperature;
} __packed;

struct mt7921_soc_cmd_result {
	u8 status;
	u8 cid;
	u8 rsv[2];
} __packed;

/* The first entry of the list says where the list ends */
static size_t mt7921_soc_nvram_end(const u8 *nvram, size_t size)
{
	const u8 *ctrl = nvram + MT7921_SOC_NVRAM_TLV_OFS;
	size_t end;

	if (ctrl[0] != MT7921_SOC_NVRAM_TAG_CTRL)
		return 0;

	end = MT7921_SOC_NVRAM_TLV_OFS + (ctrl[4] | ctrl[5] << 8);

	return min(end, size);
}

static int mt7921_soc_tlv_end(const struct mt7921_soc *soc, size_t ofs,
			      size_t *end, u8 *tag)
{
	const u8 *nvram = soc->nvram;
	size_t len;

	if (ofs + MT7921_SOC_NVRAM_TLV_HDR > soc->nvram_size)
		return -ENOENT;

	*tag = nvram[ofs];
	len = nvram[ofs + 1] | nvram[ofs + 2] << 8;
	if (!*tag && !len)
		return -ENOENT;

	*end = ofs + MT7921_SOC_NVRAM_TLV_HDR + len;

	return *end > soc->nvram_size ? -EINVAL : 0;
}

/**
 * mt7921_soc_nvram_load() - Read the calibration data of this device
 * @dev: the device
 *
 * The data lives in the nvdata partition, which makes the file something the
 * system copies from there; it belongs to this one device and must not go in
 * any image. Nothing is powered until it is here, so a missing file costs
 * nothing.
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_nvram_load(struct mt792x_dev *dev)
{
	struct mt7921_soc *soc = mt7921_soc_of(dev);
	struct device *d = dev->mt76.dev;
	const struct firmware *fw;
	const char *name;
	int ret;

	if (soc->nvram)
		return 0;

	ret = of_property_read_string(d->of_node, "firmware-name", &name);
	if (ret) {
		dev_err(d, "no firmware-name for the calibration data\n");
		return ret;
	}

	ret = request_firmware(&fw, name, d);
	if (ret) {
		dev_err(d, "no calibration data, %s: %d\n", name, ret);
		return ret;
	}

	if (fw->size < MT7921_SOC_NVRAM_MIN_SIZE ||
	    fw->size > MT7921_SOC_NVRAM_MAX_SIZE) {
		dev_err(d, "calibration data of %zu bytes\n", fw->size);
		ret = -EINVAL;
	} else if (mt7921_soc_nvram_end(fw->data, fw->size) <=
		   MT7921_SOC_NVRAM_TLV_OFS) {
		dev_err(d, "calibration data without a list\n");
		ret = -EINVAL;
	} else {
		soc->nvram = devm_kmemdup(d, fw->data, fw->size, GFP_KERNEL);
		soc->nvram_size = fw->size;
		soc->nvram_total = mt7921_soc_nvram_end(fw->data, fw->size);
		ret = soc->nvram ? 0 : -ENOMEM;
	}
	if (!ret)
		dev_info(d,
			 "calibration data: %s, %zu of %zu bytes in the list\n",
			 name, soc->nvram_total, fw->size);

	release_firmware(fw);

	return ret;
}

static int mt7921_soc_nvram_for_cal(struct mt7921_soc *soc, u8 *buf)
{
	size_t ofs = MT7921_SOC_NVRAM_TLV_OFS, end, n = 0;
	u8 tag;
	int ret = 0;

	while (ofs < soc->nvram_total &&
	       !(ret = mt7921_soc_tlv_end(soc, ofs, &end, &tag))) {
		if (tag == MT7921_SOC_NVRAM_TAG_2G4_COMMON ||
		    tag == MT7921_SOC_NVRAM_TAG_5G_COMMON ||
		    tag == MT7921_SOC_NVRAM_TAG_6G_COMMON ||
		    tag == MT7921_SOC_NVRAM_TAG_SYSTEM ||
		    tag & MT7921_SOC_NVRAM_TAG_FOR_CAL) {
			/* A command takes no more, as in the vendor driver */
			size_t len = min(end - ofs,
					 MT7921_SOC_NVRAM_FOR_CAL_MAX - n);

			memcpy(buf + n, soc->nvram + ofs, len);
			n += len;
		}
		ofs = end;
	}

	return !ret || ret == -ENOENT ? ALIGN(n, 4) : ret;
}

static u8 *mt7921_soc_tlv(u8 *p, u16 tag, const void *data, size_t len)
{
	struct mt7921_soc_phy_tlv *tlv = (void *)p;

	tlv->tag = cpu_to_le16(tag);
	tlv->len = cpu_to_le16(len);
	if (data)
		memcpy(tlv + 1, data, len);

	return p + sizeof(*tlv) + len;
}

/*
 * The vendor driver calibrates once at boot and restores the result at every
 * power-on after that. Calibrating at every power-on is what it does when it
 * has no result, so it is the simple form of the same thing.
 */
static int mt7921_soc_phy_action(struct mt792x_dev *dev)
{
	struct mt7921_soc *soc = mt7921_soc_of(dev);
	struct mt7921_soc_phy_cal cal = {
		.cmd = MT7921_SOC_PHY_ACTION_FORCE_CAL,
		.save_result = 1,
	};
	struct mt7921_soc_phy_laa laa = {};
	struct mt7921_soc_phy_action *hdr;
	struct mt7921_soc_phy_rsp *rsp;
	struct sk_buff *skb;
	u8 *cmd, *nvram, *p;
	int ret, n;

	cmd = kzalloc(MT7921_SOC_NVRAM_FOR_CAL_MAX + 256, GFP_KERNEL);
	nvram = kzalloc(MT7921_SOC_NVRAM_FOR_CAL_MAX, GFP_KERNEL);
	if (!cmd || !nvram) {
		ret = -ENOMEM;
		goto out;
	}

	n = mt7921_soc_nvram_for_cal(soc, nvram);
	if (n < 0) {
		dev_err(dev->mt76.dev, "bad calibration data: %d\n", n);
		ret = n;
		goto out;
	}

	hdr = (void *)cmd;
	hdr->magic = cpu_to_le32(MT7921_SOC_PHY_ACTION_MAGIC);
	hdr->version = MT7921_SOC_PHY_ACTION_VERSION;
	hdr->n_tag = 4;

	p = cmd + sizeof(*hdr);
	p = mt7921_soc_tlv(p, MT7921_SOC_PHY_TAG_CAL, &cal, sizeof(cal));
	p = mt7921_soc_tlv(p, MT7921_SOC_PHY_TAG_NVRAM, nvram, n);
	p = mt7921_soc_tlv(p, MT7921_SOC_PHY_TAG_COM_FEM, &soc->fem,
			   sizeof(soc->fem));
	p = mt7921_soc_tlv(p, MT7921_SOC_PHY_TAG_LAA, &laa, sizeof(laa));
	hdr->len = cpu_to_le16(p - cmd - sizeof(*hdr));

	dev_info(dev->mt76.dev,
		 "PHY action: calibrate, %d bytes of data, FEM %#x\n",
		 n, le32_to_cpu(soc->fem.id));
	ret = mt76_mcu_send_and_get_msg(&dev->mt76, MT7921_SOC_CMD_PHY_ACTION,
					cmd, p - cmd, true, &skb);
	if (ret) {
		dev_err(dev->mt76.dev, "PHY action failed: %d\n", ret);
		goto out;
	}

	rsp = (void *)skb->data;
	if (skb->len < sizeof(*rsp) ||
	    rsp->hdr.magic != cpu_to_le32(MT7921_SOC_PHY_ACTION_MAGIC)) {
		dev_err(dev->mt76.dev, "bad PHY action answer\n");
		ret = -EIO;
	} else {
		/* The vendor driver doesn't stop at a bad status either */
		dev_info(dev->mt76.dev,
			 "PHY action: event %#x, status %u, temperature %u\n",
			 rsp->event, rsp->status,
			 le32_to_cpu(rsp->temperature));
	}
	dev_kfree_skb(skb);
out:
	kfree(nvram);
	kfree(cmd);

	return ret;
}

static int mt7921_soc_log_time_sync(struct mt792x_dev *dev)
{
	struct mt76_connac_config cfg = {};
	struct timespec64 ts;
	int len;

	ktime_get_real_ts64(&ts);
	len = scnprintf(cfg.data, sizeof(cfg.data), "SyncTime %u %u",
			(u32)ts.tv_sec, (u32)(ts.tv_nsec / NSEC_PER_USEC));
	cfg.data_size = cpu_to_le16(len);

	return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_LOG_TIME_SYNC, &cfg,
				 sizeof(cfg), true);
}

static int mt7921_soc_fw_image_start(struct mt792x_dev *dev)
{
	struct mt7921_soc_cmd_result *res;
	struct {
		__le32 override;
		__le32 addr;
	} req = {};
	struct sk_buff *skb;
	int ret;

	dev_info(dev->mt76.dev,
		 "starting the firmware the bootloader loaded\n");
	ret = mt76_mcu_send_and_get_msg(&dev->mt76,
					MT7921_SOC_CMD_FW_IMAGE_START,
					&req, sizeof(req), true, &skb);
	if (ret) {
		dev_err(dev->mt76.dev, "firmware start failed: %d\n", ret);
		return ret;
	}

	res = (void *)skb->data;
	if (skb->len < sizeof(*res))
		ret = -EIO;
	else if (res->status)
		ret = -EIO;
	if (ret)
		dev_err(dev->mt76.dev, "firmware start refused: %*ph\n",
			min_t(int, skb->len, sizeof(*res)), skb->data);
	dev_kfree_skb(skb);

	return ret;
}

/**
 * mt7921_soc_load_firmware() - Start the firmware the bootloader loaded
 * @dev: the device
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_load_firmware(struct mt792x_dev *dev)
{
	char manifest[64];
	int ret;

	mt7921_soc_read_manifest(dev, manifest, sizeof(manifest));
	dev_info(dev->mt76.dev, "firmware in memory: %s\n", manifest);

	/*
	 * With the bypass on while the firmware starts, the DMA scheduler is
	 * left without a free page and holds back every command once it is on.
	 * mt792x_dma_disable() sets it, and only in the probe does a reset of
	 * the scheduler clear it again.
	 */
	mt76_clear(dev, MT_DMASHDL_SW_CONTROL, MT_DMASHDL_DMASHDL_BYPASS);

	ret = mt7921_soc_log_time_sync(dev);
	if (ret)
		dev_warn(dev->mt76.dev, "time sync failed: %d\n", ret);

	ret = mt7921_soc_phy_action(dev);
	if (ret)
		return ret;

	ret = mt7921_soc_fw_image_start(dev);
	if (ret)
		return ret;

	if (!mt76_poll_msec(dev, MT_CONN_ON_MISC, MT_TOP_MISC2_FW_N9_RDY,
			    MT_TOP_MISC2_FW_N9_RDY, 2500)) {
		dev_err(dev->mt76.dev, "timeout for the firmware, misc %#x\n",
			mt76_rr(dev, MT_CONN_ON_MISC));
		return -EIO;
	}
	dev_info(dev->mt76.dev, "firmware running\n");
	mt7921_soc_dmashdl_init(dev);

	return 0;
}

/**
 * mt7921_soc_set_nvram() - Give the running firmware the calibration data
 * @dev: the device
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_set_nvram(struct mt792x_dev *dev)
{
	struct mt7921_soc *soc = mt7921_soc_of(dev);
	size_t start = 0, ofs = MT7921_SOC_NVRAM_TLV_OFS, end;
	u8 *buf;
	u8 tag;
	int ret, n = 0;

	if (!soc->nvram)
		return -ENOENT;

	buf = kmalloc(MT7921_SOC_NVRAM_FRAGMENT_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	while (!(ret = mt7921_soc_tlv_end(soc, ofs, &end, &tag))) {
		if (end - start > MT7921_SOC_NVRAM_FRAGMENT_SIZE) {
			ret = -E2BIG;
			break;
		}

		memset(buf, 0, MT7921_SOC_NVRAM_FRAGMENT_SIZE);
		memcpy(buf, soc->nvram + start, end - start);
		ret = mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CE_CMD_SET_NVRAM,
					buf, MT7921_SOC_NVRAM_FRAGMENT_SIZE,
					false);
		if (ret)
			break;

		start = end;
		ofs = end;
		n++;
	}
	kfree(buf);

	if (ret != -ENOENT) {
		dev_err(dev->mt76.dev, "bad calibration data at %zu: %d\n", ofs,
			ret);
		return ret;
	}
	dev_info(dev->mt76.dev, "calibration data sent in %d pieces\n", n);

	return 0;
}

/**
 * mt7921_soc_set_mac_addr() - Use the MAC address from the calibration data
 * @dev: the device
 */
void mt7921_soc_set_mac_addr(struct mt792x_dev *dev)
{
	struct mt7921_soc *soc = mt7921_soc_of(dev);

	if (soc->nvram &&
	    is_valid_ether_addr(soc->nvram + MT7921_SOC_NVRAM_MAC_OFS))
		ether_addr_copy(dev->mphy.macaddr,
				soc->nvram + MT7921_SOC_NVRAM_MAC_OFS);
}

/**
 * mt7921_soc_mcu_set_dbdc_off() - Keep the chip to one of its two bands
 * @dev: the device
 *
 * The vendor driver does this first thing too. The data of the other band has
 * a ring of its own by the vendor's table, which isn't here, and one interface
 * has no use for it.
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_set_dbdc_off(struct mt792x_dev *dev)
{
	struct {
		u8 enable;
		u8 wmm_band_bitmap;
		u8 update_next_ch_req;
		u8 rsv0;
		u8 version;
		u8 aa_mode;
		__le16 len;
		u8 rsv1[28];
	} __packed req = {
		.version = 1,
		.len = cpu_to_le16(sizeof(req)),
	};

	return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_DBDC, &req,
				 sizeof(req), false);
}

/**
 * mt7921_soc_mcu_set_rx_filter() - Say what the firmware passes on to the host
 * @dev: the device
 * @filter: the vendor's packet filter flags
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_set_rx_filter(struct mt792x_dev *dev, u32 filter)
{
	struct {
		__le32 filter;
		u8 rsv[64];
	} __packed req = {
		.filter = cpu_to_le32(filter),
	};

	return mt76_mcu_send_msg(&dev->mt76, MCU_CE_CMD(SET_RX_FILTER), &req,
				 sizeof(req), false);
}

/* The firmware's numbers for the bands */
static u8 mt7921_soc_band(enum nl80211_band band)
{
	switch (band) {
	case NL80211_BAND_2GHZ:
		return 1;
	case NL80211_BAND_6GHZ:
		return 3;
	default:
		return 2;
	}
}

static u8 mt7921_soc_domain_class(enum nl80211_band band, u16 chan)
{
	if (band == NL80211_BAND_2GHZ)
		return chan == 14 ? 82 : 81;
	if (band == NL80211_BAND_6GHZ)
		return chan == 2 ? 136 : 131;
	if (chan <= 48)
		return 115;
	if (chan <= 64)
		return 118;
	if (chan <= 144)
		return 121;

	return 125;
}

static void mt7921_soc_domain_add_band(struct mt792x_dev *dev,
				       struct mt7921_soc_domain *req,
				       struct ieee80211_supported_band *sband,
				       bool passive, int *n)
{
	int span = sband->band == NL80211_BAND_2GHZ ?
		   MT7921_SOC_DOMAIN_SPAN_2G : MT7921_SOC_DOMAIN_SPAN_5G;
	int i, first = *n;

	for (i = 0; i < sband->n_channels; i++) {
		struct ieee80211_channel *chan = &sband->channels[i];
		u8 reg_class = mt7921_soc_domain_class(sband->band,
						       chan->hw_value);
		int cur = *n - 1;

		if (chan->flags & IEEE80211_CHAN_DISABLED)
			continue;

		if (passive && !(chan->flags & (IEEE80211_CHAN_NO_IR |
						IEEE80211_CHAN_RADAR)))
			continue;

		if (*n > first && req->sub[cur].reg_class == reg_class &&
		    chan->hw_value == req->sub[cur].first +
				      req->sub[cur].n_chan * span) {
			req->sub[cur].n_chan++;
			continue;
		}

		if (*n == ARRAY_SIZE(req->sub)) {
			dev_warn_once(dev->mt76.dev,
				      "more sets of channels than the firmware takes\n");
			return;
		}

		req->sub[*n].reg_class = reg_class;
		req->sub[*n].band = mt7921_soc_band(sband->band);
		req->sub[*n].span = span;
		req->sub[*n].first = chan->hw_value;
		req->sub[*n].n_chan = 1;
		(*n)++;
	}
}

/**
 * mt7921_soc_domain_msg() - Make a message with the channels of the country
 * @dev: the device
 * @passive: only those that must not be sent on before a frame was heard
 *
 * Return: the message or NULL
 */
struct sk_buff *mt7921_soc_domain_msg(struct mt792x_dev *dev, bool passive)
{
	struct mt7921_soc_domain req = {
		.country = cpu_to_le16(dev->mt76.alpha2[0] << 8 |
				       dev->mt76.alpha2[1]),
		.passive = cpu_to_le16(passive),
		.bw_2g = MT7921_SOC_BW_20_40,
		.bw_5g = MT7921_SOC_BW_20_40_80,
	};
	struct mt76_phy *phy = &dev->mphy;
	int n = 0;

	mt7921_soc_domain_add_band(dev, &req, &phy->sband_2g.sband, passive, &n);
	mt7921_soc_domain_add_band(dev, &req, &phy->sband_5g.sband, passive, &n);
	mt7921_soc_domain_add_band(dev, &req, &phy->sband_6g.sband, passive, &n);

	return mt76_mcu_msg_alloc(&dev->mt76, &req, sizeof(req));
}

/* In the order of the firmware's bits, in units of 100 kb/s */
static u16 mt7921_soc_rate_set(struct ieee80211_supported_band *sband,
			       unsigned long bitmap)
{
	static const u16 rates[] = {
		10, 20, 55, 110, 220, 330, 60, 90, 120, 180, 240, 360, 480, 540,
	};
	u16 set = 0;
	int i, j;

	if (!sband)
		return 0;

	for_each_set_bit(i, &bitmap, sband->n_bitrates) {
		for (j = 0; j < ARRAY_SIZE(rates); j++) {
			if (sband->bitrates[i].bitrate == rates[j]) {
				set |= BIT(j);
				break;
			}
		}
	}

	return set;
}

static enum nl80211_band mt7921_soc_vif_band(struct mt792x_dev *dev,
					     struct mt792x_vif *mvif)
{
	struct ieee80211_chanctx_conf *ctx = mvif->bss_conf.mt76.ctx;

	return ctx ? ctx->def.chan->band : dev->mphy.chandef.chan->band;
}

static u8 mt7921_soc_phy_types(enum nl80211_band band, struct ieee80211_sta *sta)
{
	u8 types = band == NL80211_BAND_2GHZ ?
		   BIT(MT7921_SOC_PHY_HR_DSSS) | BIT(MT7921_SOC_PHY_ERP) :
		   BIT(MT7921_SOC_PHY_OFDM);

	if (!sta)
		return types;

	if (sta->deflink.ht_cap.ht_supported)
		types |= BIT(MT7921_SOC_PHY_HT);
	if (sta->deflink.vht_cap.vht_supported)
		types |= BIT(MT7921_SOC_PHY_VHT);
	if (sta->deflink.he_cap.has_he)
		types |= BIT(MT7921_SOC_PHY_HE);

	return types;
}

/*
 * Where the secondary channel of the primary one's 40 MHz is. In the 5 GHz band
 * the wider channels are made of these pairs, from 36 up and from 149 up.
 */
static u8 mt7921_soc_sco(const struct cfg80211_chan_def *def)
{
	int chan = def->chan->hw_value, center;

	switch (def->width) {
	case NL80211_CHAN_WIDTH_40:
		center = ieee80211_frequency_to_channel(def->center_freq1);
		return chan < center ? MT7921_SOC_SCO_ABOVE :
				       MT7921_SOC_SCO_BELOW;
	case NL80211_CHAN_WIDTH_80:
	case NL80211_CHAN_WIDTH_80P80:
	case NL80211_CHAN_WIDTH_160:
		chan -= chan >= 149 ? 149 : 36;
		return chan / 4 % 2 ? MT7921_SOC_SCO_BELOW :
				      MT7921_SOC_SCO_ABOVE;
	default:
		return 0;
	}
}

static void mt7921_soc_fill_rlm(struct mt792x_dev *dev,
				struct ieee80211_vif *vif,
				struct mt7921_soc_bss_rlm *rlm, u16 basic_rates)
{
	struct mt792x_vif *mvif = (struct mt792x_vif *)vif->drv_priv;
	struct ieee80211_chanctx_conf *ctx = mvif->bss_conf.mt76.ctx;
	struct ieee80211_bss_conf *conf = &vif->bss_conf;
	const struct cfg80211_chan_def *def;

	rlm->bss_idx = mvif->bss_conf.mt76.idx;
	rlm->tx_nss = hweight8(dev->mphy.antenna_mask);
	rlm->rx_nss = rlm->tx_nss;

	if (!ctx)
		return;

	def = &ctx->def;
	rlm->band = mt7921_soc_band(def->chan->band);
	rlm->chan = def->chan->hw_value;
	rlm->sco = mt7921_soc_sco(def);
	rlm->erp_protect = conf->use_cts_prot;
	rlm->ht_protect = conf->ht_operation_mode &
			  IEEE80211_HT_OP_MODE_PROTECTION;
	rlm->ht_op2 = cpu_to_le16(conf->ht_operation_mode);
	rlm->ht_op1 = rlm->sco;
	if (rlm->sco)
		rlm->ht_op1 |= IEEE80211_HT_PARAM_CHAN_WIDTH_ANY;
	rlm->short_preamble = conf->use_short_preamble;
	rlm->short_slot = conf->use_short_slot;
	/* This is what the vendor driver has in here */
	rlm->vht_basic_mcs = cpu_to_le16(basic_rates);

	switch (def->width) {
	case NL80211_CHAN_WIDTH_80:
		rlm->vht_width = MT7921_SOC_CW_80;
		break;
	case NL80211_CHAN_WIDTH_160:
		rlm->vht_width = MT7921_SOC_CW_160;
		break;
	case NL80211_CHAN_WIDTH_80P80:
		rlm->vht_width = MT7921_SOC_CW_80P80;
		rlm->vht_s2 = ieee80211_frequency_to_channel(def->center_freq2);
		break;
	default:
		rlm->vht_width = MT7921_SOC_CW_20_40;
		return;
	}
	rlm->vht_s1 = ieee80211_frequency_to_channel(def->center_freq1);
}

/**
 * mt7921_soc_mcu_set_bss() - Tell the firmware the state of a connection
 * @dev: the device
 * @vif: the interface
 * @connected: whether it is connected
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_set_bss(struct mt792x_dev *dev, struct ieee80211_vif *vif,
			   bool connected)
{
	struct mt792x_vif *mvif = (struct mt792x_vif *)vif->drv_priv;
	struct ieee80211_bss_conf *conf = &vif->bss_conf;
	enum nl80211_band band = mt7921_soc_vif_band(dev, mvif);
	struct ieee80211_supported_band *sband;
	struct ieee80211_sta *sta = NULL;
	struct mt7921_soc_bss_info req = {
		.bss_idx = mvif->bss_conf.mt76.idx,
		.conn_state = connected ? MT7921_SOC_MEDIA_CONNECTED :
					  MT7921_SOC_MEDIA_DISCONNECTED,
		.op_mode = MT7921_SOC_OP_MODE_INFRA,
		.ap_sta_idx = MT7921_SOC_STA_NONE,
		.auth_mode = MT7921_SOC_AUTH_OPEN,
		.enc_status = MT7921_SOC_ENC_DISABLED,
		.bmc_wlan_idx = mvif->sta.deflink.wcid.idx,
		.dbdc_band = MT7921_SOC_DBDC_AUTO,
		.wmm_idx = mvif->bss_conf.mt76.wmm_idx,
		.nss = hweight8(dev->mphy.antenna_mask),
	};
	u16 basic_rates, rates;

	BUILD_BUG_ON(sizeof(struct mt7921_soc_bss_rlm) != 22);
	BUILD_BUG_ON(sizeof(req) != 116);

	sband = dev->mt76.hw->wiphy->bands[band];
	basic_rates = mt7921_soc_rate_set(sband, conf->basic_rates);
	mt7921_soc_fill_rlm(dev, vif, &req.rlm, basic_rates);

	req.basic_rates = cpu_to_le16(basic_rates);
	req.fixed_rate = cpu_to_le16(band == NL80211_BAND_2GHZ ?
				     MT7921_SOC_RATE_CCK_1M :
				     MT7921_SOC_RATE_OFDM_6M);
	req.non_ht_phy = band == NL80211_BAND_2GHZ ? MT7921_SOC_PHY_ERP :
						     MT7921_SOC_PHY_OFDM;
	req.phy_types = mt7921_soc_phy_types(band, NULL);

	if (!connected)
		return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_BSS_INFO,
					 &req, sizeof(req), false);

	rcu_read_lock();
	if (mvif->wep_sta)
		sta = container_of((void *)mvif->wep_sta, struct ieee80211_sta,
				   drv_priv);
	if (sta) {
		req.ap_sta_idx = mvif->wep_sta->deflink.wcid.idx;
		req.phy_types = mt7921_soc_phy_types(band, sta);
		rates = mt7921_soc_rate_set(sband, sta->deflink.supp_rates[band]);
		req.op_rates = cpu_to_le16(rates);
	}
	rcu_read_unlock();

	req.ssid_len = min_t(size_t, vif->cfg.ssid_len, sizeof(req.ssid));
	memcpy(req.ssid, vif->cfg.ssid, req.ssid_len);
	if (conf->bssid)
		ether_addr_copy(req.bssid, conf->bssid);
	req.is_qbss = conf->qos;

	/*
	 * Which of the keys isn't said anywhere in mac80211 before the keys
	 * come. What counts is only encrypted or not, as far as can be seen.
	 */
	if (conf->assoc_capability & WLAN_CAPABILITY_PRIVACY) {
		req.auth_mode = MT7921_SOC_AUTH_WPA2_PSK;
		req.enc_status = MT7921_SOC_ENC_CCMP;
	}

	if (conf->he_support) {
		u32 params = le32_to_cpu(conf->he_oper.params);

		req.he_op[0] = params;
		req.he_op[1] = params >> 8;
		req.he_op[2] = params >> 16;
		req.bss_color = conf->he_bss_color.color;
		if (!conf->he_bss_color.enabled)
			req.bss_color |= BIT(7);
		req.he_basic_mcs = cpu_to_le16(conf->he_oper.nss_set);
	}
	req.max_bssid_indicator = conf->bssid_indicator;
	req.mbssid_idx = conf->bssid_index;

	return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_BSS_INFO, &req,
				 sizeof(req), false);
}

/**
 * mt7921_soc_mcu_add_dev() - Tell the firmware about an interface
 * @dev: the device
 * @vif: the interface
 * @enable: whether it comes or goes
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_add_dev(struct mt792x_dev *dev, struct ieee80211_vif *vif,
			   bool enable)
{
	struct mt792x_vif *mvif = (struct mt792x_vif *)vif->drv_priv;
	struct {
		u8 bss_idx;
		u8 active;
		u8 network_type;
		u8 omac_idx;
		u8 addr[ETH_ALEN];
		u8 bmc_wlan_idx;
		u8 link_idx;
	} __packed req = {
		.bss_idx = mvif->bss_conf.mt76.idx,
		.active = enable,
		.omac_idx = mvif->bss_conf.mt76.omac_idx,
		/* The common code hasn't set the index in the wcid yet */
		.bmc_wlan_idx = MT792x_WTBL_RESERVED - mvif->bss_conf.mt76.idx,
	};

	ether_addr_copy(req.addr, vif->addr);

	return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_BSS_ACTIVATE, &req,
				 sizeof(req), false);
}

static int mt7921_soc_mcu_sta_remove(struct mt792x_dev *dev,
				     struct mt792x_vif *mvif,
				     struct mt76_wcid *wcid)
{
	struct {
		u8 action;
		u8 sta_idx;
		u8 bss_idx;
		u8 rsv;
	} __packed req = {
		.sta_idx = wcid->idx,
		.bss_idx = mvif->bss_conf.mt76.idx,
	};

	return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_STA_REMOVE, &req,
				 sizeof(req), false);
}

/**
 * mt7921_soc_mcu_sta_update() - Tell the firmware about the access point
 * @dev: the device
 * @sta: the station, or NULL for the interface itself
 * @vif: the interface
 * @enable: whether it comes or goes
 * @state: how far the connection is
 *
 * The firmware is told about the start and the end of a connection, the rest it
 * has no use for. The vendor driver doesn't wait for anything but state 3.
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_sta_update(struct mt792x_dev *dev, struct ieee80211_sta *sta,
			      struct ieee80211_vif *vif, bool enable,
			      enum mt76_sta_info_state state)
{
	struct mt792x_vif *mvif = (struct mt792x_vif *)vif->drv_priv;
	enum nl80211_band band = mt7921_soc_vif_band(dev, mvif);
	struct mt7921_soc *soc = mt7921_soc_of(dev);
	struct ieee80211_sta_ht_cap *ht;
	struct ieee80211_sta_vht_cap *vht;
	struct ieee80211_sta_he_cap *he;
	struct ieee80211_supported_band *sband;
	struct mt7921_soc_sta_rec *req;
	struct mt792x_sta *msta;
	bool assoc = state == MT76_STA_INFO_STATE_ASSOC;
	int rssi, ret;
	u16 rates;

	BUILD_BUG_ON(sizeof(*req) != 200);
	BUILD_BUG_ON(offsetof(struct mt7921_soc_sta_rec, fixed_phy_rate) != 80);
	BUILD_BUG_ON(offsetof(struct mt7921_soc_sta_rec, tx_amsdu_in_ampdu) !=
		     128);
	BUILD_BUG_ON(offsetof(struct mt7921_soc_sta_rec, he_rx_mcs_80) != 156);

	/* It has no such record for the interface */
	if (!sta)
		return 0;

	/* mt76_phy_init() says TDLS is there, and this only knows access points */
	if (sta->tdls)
		return -EOPNOTSUPP;

	msta = (struct mt792x_sta *)sta->drv_priv;
	if (!enable) {
		/*
		 * After a chip reset mac80211 still has the station to remove.
		 * The firmware stops answering when told to remove one it
		 * doesn't have.
		 */
		if (!soc->fw_sta)
			return 0;

		soc->fw_sta = false;

		return mt7921_soc_mcu_sta_remove(dev, mvif,
						 &msta->deflink.wcid);
	}

	req = kzalloc_obj(*req, GFP_KERNEL);
	if (!req)
		return -ENOMEM;

	ht = &sta->deflink.ht_cap;
	vht = &sta->deflink.vht_cap;
	he = &sta->deflink.he_cap;
	sband = dev->mt76.hw->wiphy->bands[band];
	rssi = -ewma_rssi_read(&mvif->bss_conf.rssi);

	req->sta_idx = msta->deflink.wcid.idx;
	req->wlan_idx = msta->deflink.wcid.idx;
	req->bmc_wlan_idx = 0xff;
	req->sta_type = MT7921_SOC_STA_TYPE_LEGACY_AP;
	ether_addr_copy(req->addr, sta->addr);
	req->aid = cpu_to_le16(vif->cfg.aid);
	req->listen_interval = cpu_to_le16(dev->mt76.hw->conf.listen_interval);
	req->bss_idx = mvif->bss_conf.mt76.idx;
	req->phy_types = mt7921_soc_phy_types(band, sta);
	rates = mt7921_soc_rate_set(sband, sta->deflink.supp_rates[band]);
	req->op_rates = cpu_to_le16(rates);
	rates = mt7921_soc_rate_set(sband, vif->bss_conf.basic_rates);
	req->basic_rates = cpu_to_le16(rates);
	req->qos = sta->wme;
	req->state = assoc ? MT7921_SOC_STA_STATE_3 : MT7921_SOC_STA_STATE_1;
	req->version = MT7921_SOC_STA_VERSION_HE;
	req->rcpi = to_rcpi(rssi);
	req->need_resp = assoc;
	req->rts_policy = MT7921_SOC_RTS_LEGACY;
	req->fixed_rate = cpu_to_le16(band == NL80211_BAND_2GHZ ?
				      MT7921_SOC_RATE_CCK_1M :
				      MT7921_SOC_RATE_OFDM_6M);
	req->tx_ampdu = 1;
	req->rx_ampdu = 1;
	req->rx_amsdu_in_ampdu = 1;
	/* No access to the beamforming memory */
	req->pfmu_id = cpu_to_le16(0xffff);

	if (he->has_he) {
		req->ba.he.tx = cpu_to_le16(MT7921_SOC_BA_HE);
		req->ba.he.rx = cpu_to_le16(MT7921_SOC_BA_HE);
		memcpy(req->he_mac_cap, he->he_cap_elem.mac_cap_info,
		       sizeof(req->he_mac_cap));
		memcpy(req->he_phy_cap, he->he_cap_elem.phy_cap_info,
		       sizeof(req->he_phy_cap));
		req->he_rx_mcs_80 = he->he_mcs_nss_supp.rx_mcs_80;
		req->he_tx_mcs_80 = he->he_mcs_nss_supp.tx_mcs_80;
		req->he_rx_mcs_160 = he->he_mcs_nss_supp.rx_mcs_160;
		req->he_tx_mcs_160 = he->he_mcs_nss_supp.tx_mcs_160;
		req->he_rx_mcs_80p80 = he->he_mcs_nss_supp.rx_mcs_80p80;
		req->he_tx_mcs_80p80 = he->he_mcs_nss_supp.tx_mcs_80p80;
		req->he_6g_cap = sta->deflink.he_6ghz_capa.capa;
	} else {
		req->ba.ht.tx = MT7921_SOC_BA_LEGACY;
		req->ba.ht.rx = MT7921_SOC_BA_LEGACY;
	}

	if (ht->ht_supported) {
		req->mcs_set = ht->mcs.rx_mask[0];
		req->mcs32 = ht->mcs.rx_mask[4] & BIT(0);
		memcpy(req->rx_mcs, ht->mcs.rx_mask, sizeof(req->rx_mcs));
		req->rx_highest = ht->mcs.rx_highest;
		req->tx_rate_info = cpu_to_le32(ht->mcs.tx_params);
		req->ht_cap = cpu_to_le16(ht->cap);
		req->ampdu_param = ht->ampdu_factor | ht->ampdu_density << 2;
	}

	if (vht->vht_supported) {
		req->vht_cap = cpu_to_le32(vht->cap);
		req->vht_rx_mcs = vht->vht_mcs.rx_mcs_map;
		req->vht_rx_highest = vht->vht_mcs.rx_highest;
		req->vht_tx_mcs = vht->vht_mcs.tx_mcs_map;
		req->vht_tx_highest = vht->vht_mcs.tx_highest;
	}

	ret = mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_STA_UPDATE, req,
				sizeof(*req), assoc);
	kfree(req);

	if (!ret && !assoc)
		soc->fw_sta = true;

	return ret;
}

/**
 * mt7921_soc_mcu_add_key() - Give the firmware a key
 * @dev: the device
 * @vif: the interface
 * @wcid: the entry of the station, or of the interface for a group key
 * @key: the key
 * @cmd: whether it comes or goes
 *
 * The group keys of one BSS each have an entry of their own in the vendor
 * driver, with the access point's address.
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_add_key(struct mt792x_dev *dev, struct ieee80211_vif *vif,
			   struct mt76_wcid *wcid,
			   struct ieee80211_key_conf *key, enum set_key_cmd cmd)
{
	struct mt792x_vif *mvif = (struct mt792x_vif *)vif->drv_priv;
	bool pairwise = key->flags & IEEE80211_KEY_FLAG_PAIRWISE;
	struct ieee80211_sta *sta;
	struct mt7921_soc_key req = {
		.add = cmd == SET_KEY,
		.tx_key = pairwise,
		.pairwise = pairwise,
		.bss_idx = mvif->bss_conf.mt76.idx,
		.key_id = key->keyidx,
		.key_len = key->keylen,
		.wlan_idx = pairwise ? wcid->idx :
			    MT792x_WTBL_RESERVED - key->keyidx,
	};

	if (vif->type != NL80211_IFTYPE_STATION)
		return -EOPNOTSUPP;

	switch (key->cipher) {
	case WLAN_CIPHER_SUITE_TKIP:
		req.cipher = MT7921_SOC_CIPHER_TKIP;
		break;
	case WLAN_CIPHER_SUITE_CCMP:
		req.cipher = MT7921_SOC_CIPHER_CCMP;
		break;
	case WLAN_CIPHER_SUITE_CCMP_256:
		req.cipher = MT7921_SOC_CIPHER_CCMP_256;
		break;
	case WLAN_CIPHER_SUITE_GCMP:
		req.cipher = MT7921_SOC_CIPHER_GCMP;
		break;
	case WLAN_CIPHER_SUITE_GCMP_256:
		req.cipher = MT7921_SOC_CIPHER_GCMP_256;
		break;
	default:
		return -EOPNOTSUPP;
	}

	if (key->keylen > sizeof(req.key) || key->keyidx > 3)
		return -EOPNOTSUPP;

	if (vif->bss_conf.bssid)
		ether_addr_copy(req.peer, vif->bss_conf.bssid);

	rcu_read_lock();
	sta = wcid_to_sta(wcid);
	req.mgmt_protection = sta && sta->mfp;
	rcu_read_unlock();

	if (cmd == SET_KEY) {
		memcpy(req.key, key->key, key->keylen);
		/* The firmware has these the other way around */
		if (key->cipher == WLAN_CIPHER_SUITE_TKIP) {
			memcpy(req.key + 16, key->key + 24, 8);
			memcpy(req.key + 24, key->key + 16, 8);
		}
	}

	return mt76_mcu_send_msg(&dev->mt76, MT7921_SOC_CMD_KEY, &req,
				 sizeof(req), false);
}

/**
 * mt7921_soc_mcu_set_roc() - Ask the firmware for time on a channel
 * @phy: the phy
 * @vif: the interface
 * @chan: the channel
 * @duration: how long, in ms
 * @type: what for, numbered the same as in the firmware
 * @token_id: what the answer has to carry
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_set_roc(struct mt792x_phy *phy, struct mt792x_vif *vif,
			   struct ieee80211_channel *chan, int duration, u8 type,
			   u8 token_id)
{
	struct mt7921_soc_ch_privilege req = {
		.bss_idx = vif->bss_conf.mt76.idx,
		.token = token_id,
		.action = MT7921_SOC_CH_REQ,
		.chan = chan->hw_value,
		.band = mt7921_soc_band(chan->band),
		.width = MT7921_SOC_CW_20_40,
		.req_type = type,
		.dbdc_band = MT7921_SOC_DBDC_AUTO,
		.max_interval = cpu_to_le32(duration),
	};

	return mt76_mcu_send_msg(&phy->dev->mt76, MCU_CE_CMD(SET_ROC), &req,
				 sizeof(req), false);
}

/**
 * mt7921_soc_mcu_abort_roc() - Give time on a channel back to the firmware
 * @phy: the phy
 * @vif: the interface
 * @token_id: what the request carried
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_mcu_abort_roc(struct mt792x_phy *phy, struct mt792x_vif *vif,
			     u8 token_id)
{
	struct mt7921_soc_ch_privilege req = {
		.bss_idx = vif->bss_conf.mt76.idx,
		.token = token_id,
		.action = MT7921_SOC_CH_ABORT,
		.dbdc_band = MT7921_SOC_DBDC_AUTO,
	};

	return mt76_mcu_send_msg(&phy->dev->mt76, MCU_CE_CMD(SET_ROC), &req,
				 sizeof(req), false);
}
