/* SPDX-License-Identifier: BSD-3-Clause-Clear */

#ifndef __MT7921_SOC_H
#define __MT7921_SOC_H

#include "mt7921.h"

struct mtk_connsys;
struct platform_device;

#define MT7921_SOC_FEM_MAX_PINS		32

/* Commands to the ROM, like the firmware download ones in mt76_connac_mcu.h */
#define MT7921_SOC_INIT_CMD(_id)	FIELD_PREP(__MCU_CMD_FIELD_ID, (_id))
#define MT7921_SOC_CMD_PHY_ACTION	MT7921_SOC_INIT_CMD(0x08)
#define MT7921_SOC_CMD_LOG_TIME_SYNC	MT7921_SOC_INIT_CMD(0x09)
#define MT7921_SOC_CMD_FW_IMAGE_START	MT7921_SOC_INIT_CMD(0x42)

/* How the ROM is told about the RF front end chips and their control lines */
struct mt7921_soc_phy_fem {
	__le32 id;
	__le32 n_pin;
	struct {
		u8 antsel;
		u8 fem;
		u8 polarity;
	} __packed pin[MT7921_SOC_FEM_MAX_PINS];
} __packed;

struct mt7921_soc {
	struct mt792x_dev dev; /* must be first */
	struct mtk_connsys *connsys;
	/* The WF side and the WFDMA hang the bus if touched without this */
	bool wf_on;
	/* Whether the running firmware has been told about the access point */
	bool fw_sta;
	/* Where the ring registers point meanwhile */
	struct mt76_queue_regs ring_scratch;
	/* Rings short of window memory hear of nothing that would fill them */
	struct timer_list rx_retry;
	/* The firmware decides on block ack and these say what it decided */
	struct sk_buff_head ba_events;
	struct work_struct ba_work;
	/* When no frames were waiting, and the last restart for a stall */
	unsigned long tx_watch_start;
	unsigned long tx_stall_poll_since;
	unsigned long tx_stall_restart;
	/* Restarts of the WF part in a row, and when the last one was */
	unsigned long last_restart;
	unsigned int restarts;
	bool removing;
	int irq;
	bool irq_requested;
	bool irq_off;
	void __iomem *infra;
	void __iomem *emi;
	u32 emi_size;
	u8 *nvram;
	size_t nvram_size;
	size_t nvram_total;
	struct mt7921_soc_phy_fem fem;
};

static inline struct mt7921_soc *mt7921_soc_of(struct mt792x_dev *dev)
{
	return container_of(dev, struct mt7921_soc, dev);
}

int mt7921_soc_dma_window_init(struct platform_device *pdev);
void mt7921_soc_dma_full(struct device *d);
int mt7921_soc_nvram_load(struct mt792x_dev *dev);
int mt7921_soc_load_firmware(struct mt792x_dev *dev);
int mt7921_soc_set_nvram(struct mt792x_dev *dev);
void mt7921_soc_set_mac_addr(struct mt792x_dev *dev);
void mt7921_soc_read_manifest(struct mt792x_dev *dev, char *buf, size_t size);
void mt7921_soc_dmashdl_init(struct mt792x_dev *dev);
struct sk_buff *mt7921_soc_domain_msg(struct mt792x_dev *dev, bool passive);
int mt7921_soc_mcu_set_dbdc_off(struct mt792x_dev *dev);
int mt7921_soc_mcu_set_rx_filter(struct mt792x_dev *dev, u32 filter);
int mt7921_soc_mcu_set_bss(struct mt792x_dev *dev, struct ieee80211_vif *vif,
			   bool connected);
int mt7921_soc_mcu_add_dev(struct mt792x_dev *dev, struct ieee80211_vif *vif,
			   bool enable);
int mt7921_soc_mcu_sta_update(struct mt792x_dev *dev, struct ieee80211_sta *sta,
			      struct ieee80211_vif *vif, bool enable,
			      enum mt76_sta_info_state state);
int mt7921_soc_mcu_add_key(struct mt792x_dev *dev, struct ieee80211_vif *vif,
			   struct mt76_wcid *wcid,
			   struct ieee80211_key_conf *key, enum set_key_cmd cmd);
int mt7921_soc_mcu_set_roc(struct mt792x_phy *phy, struct mt792x_vif *vif,
			   struct ieee80211_channel *chan, int duration, u8 type,
			   u8 token_id);
int mt7921_soc_mcu_abort_roc(struct mt792x_phy *phy, struct mt792x_vif *vif,
			     u8 token_id);
void mt7921_soc_set_ops(struct ieee80211_ops *ops);
void mt7921_soc_limit_wiphy(struct mt792x_dev *dev);
bool mt7921_soc_rx_event(struct mt792x_dev *dev, struct sk_buff *skb);
void mt7921_soc_ba_work(struct work_struct *work);

#endif /* __MT7921_SOC_H */
