// SPDX-License-Identifier: GPL-2.0
/*
 * OnePlus, OPPO and Lenovo tablet pogo-pin keyboard driver (Tinno keyboard MCU)
 *
 * The keyboard hangs off a half-duplex UART (921600 8N1) carried over the
 * pogo pins: a single data wire is shared by the host TX and the keyboard
 * TX.  The host TX is gated onto the wire by a PMIC GPIO which is only
 * asserted while a frame is being sent; every host frame is therefore
 * echoed back on RX.  The same wire is also routed to a plain GPIO that is
 * used for attach detection while the keyboard is unpowered.
 *
 * Frame format ("one wire bus"):
 *
 *   55 x8 | F1 | src | dst | cmd | len | payload[len] | crc_hi crc_lo | FE | AA x4
 *
 * src/dst are 0xA1 (keyboard) and 0xA2 (pad).  CRC16 uses the IBM polynomial
 * 0x8005 (MSB first, init 0xC596) over F1 .. payload.  Replies carry cmd + 1.
 *
 * Unsolicited keyboard frames: 0x01 keys (HID boot report), 0x02 consumer
 * keys (two LE16 HID usages), 0x03 touchpad, 0x2F sync/heartbeat (~100 ms).
 *
 * The Lenovo TB375FC keyboard is an older generation.  It has a hall sensor GPIO
 * for attach and detach, and its frames look different:
 *
 *   55 x8 | 25 | cmd | e(len) | e(payload[len]) | e(sum) | 2C | 55 x4
 *
 * e() turns a byte into two symbols, one per nibble, through one of eight
 * substitution rows that the sender picks at random for each frame.  The rows
 * share no symbols, so the first symbol tells the receiver the row.  sum is the
 * low byte of the sum of all bytes from the 25 up to e(sum).  There are no
 * addresses, so an echo is told by its command.  Commands: 0x61 keys (modifiers
 * and six usages), 0x62 consumer keys, 0x63 touchpad, 0x6A parameters, 0x7B sync,
 * 0x92 general.
 */

#include <linux/bitops.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/interrupt.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/pinctrl/consumer.h>
#include <linux/pm.h>
#include <linux/pm_wakeup.h>
#include <linux/property.h>
#include <linux/random.h>
#include <linux/serdev.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>

#define POGO_BAUD		921600

#define OWB_HEAD_SYNC		0x55
#define OWB_TAIL_SYNC		0xAA
#define OWB_START		0xF1
#define OWB_START_REPEAT	0xF2
#define OWB_END			0xFE
#define OWB_ADDR_KBD		0xA1
#define OWB_ADDR_PAD		0xA2

#define OWB_HEAD_SYNC_LEN	8
#define OWB_TAIL_SYNC_LEN	4
#define OWB_HDR_LEN		5	/* start, src, dst, cmd, len */
#define OWB_TRAILER_LEN		5	/* crc(2), end, tail sync(2) seen on rx */
#define OWB_MAX_PAYLOAD		128

/* transcoded frames: every byte after the command takes two symbols */
#define OWB_TC_START		0x25
#define OWB_TC_START_REPEAT	0x26
#define OWB_TC_END		0x2C
#define OWB_TC_HDR_LEN		2	/* start, cmd */
#define OWB_TC_SYMBOLS(n)	(2 * ((n) + 2))	/* len, payload[n], sum */

#define OWB_RX_BUF_LEN		(OWB_TC_HDR_LEN + OWB_TC_SYMBOLS(OWB_MAX_PAYLOAD))
#define OWB_TX_BUF_LEN		(OWB_HEAD_SYNC_LEN + OWB_RX_BUF_LEN + 1 + OWB_TAIL_SYNC_LEN)

#define OWB_CRC_POLY		0x8005
#define OWB_CRC_INIT		0xC596

/* main commands */
#define OWB_CMD_KEYS		0x01
#define OWB_CMD_MEDIA_KEYS	0x02
#define OWB_CMD_TOUCHPAD	0x03
#define OWB_CMD_PARAM_SET	0x20
#define OWB_CMD_SYNC_UPLOAD	0x2F
#define OWB_CMD_GENERAL		0x3A	/* the reply is one up, as for all commands */

/* 0x3A sub commands */
#define OWB_GEN_SLEEP		0x02
#define OWB_GEN_BATTERY_STATUS	0x0E
#define OWB_GEN_BRIGHTNESS	0x1C

/* sync upload sub commands */
#define OWB_SYNC_PLUG_IN	0x01
#define OWB_SYNC_HEARTBEAT	0x05

/* main commands of the transcoded generation */
#define OWB_TC_CMD_KEYS		0x61
#define OWB_TC_CMD_MEDIA_KEYS	0x62
#define OWB_TC_CMD_TOUCHPAD	0x63
#define OWB_TC_CMD_PARAM_SET	0x6A
#define OWB_TC_CMD_SYNC_UPLOAD	0x7B
#define OWB_TC_CMD_GENERAL	0x92

#define OWB_TC_PARAM_CAPS_LED	0x27	/* 0x6A parameter */
#define OWB_TC_GEN_KB_ENABLE	0x03	/* 0x93, sent by the keyboard */

#define OWB_TC_KEY_REPORT_LEN	7

/* timing, all derived from the vendor driver */
#define POGO_TX_GATE_ON_US	450
#define POGO_TX_GATE_MAX_MS	5	/* ours: when the echo of a frame does not come */
#define POGO_ECHO_TIMEOUT_MS	50
#define POGO_RESP_TIMEOUT_MS	100
#define POGO_XFER_RETRIES	3
#define POGO_DETECT_DEBOUNCE_MS	120
#define POGO_DETECT_SAMPLES	6	/* 6 x 20 ms, as the vendor driver */
#define POGO_DETECT_SAMPLE_MS	20
#define POGO_HB_POLL_MS		250
#define POGO_HB_TIMEOUT_MS	500	/* after the first sync frame */
#define POGO_BOOT_TIMEOUT_MS	2000	/* power on -> first sync frame */
#define POGO_RETRY_MIN_MS	1000
#define POGO_RETRY_MAX_MS	30000
#define POGO_PLUG_DEBOUNCE_MS	50
#define POGO_POWER_ON_MS	30	/* supply on -> RX pin back on the UART */

#define POGO_TOUCH_FINGERS	5
#define POGO_TOUCH_REC_LEN	5
#define POGO_KEY_REPORT_LEN	8
#define POGO_MEDIA_REPORT_LEN	4
#define POGO_MAC_LEN		6
#define POGO_BACKLIGHT_MAX	100	/* MCU accepts 0..100 */

/*
 * Per-project hardware description, selected by the compatible string.
 * The 0x3A general sub-commands grew over the keyboard generations:
 * caihong (sm8650 era) has neither the wake notification nor a
 * backlight, erhai (sm8750 era) adds the wake notification, iceland
 * (sm8850 era) adds the keyboard backlight.
 */
#define POGO_FEAT_WAKE_NOTIFY	BIT(0)
#define POGO_FEAT_BACKLIGHT	BIT(1)
#define POGO_FEAT_TABLET_SWITCH	BIT(2)

struct pogo_kbd;

/* What differs between the generations of the protocol */
struct pogo_proto {
	unsigned int (*build_frame)(u8 *out, u8 cmd, const u8 *payload, u8 len);
	void (*rx_byte)(struct pogo_kbd *kb, u8 c);
	void (*report_keys)(struct pogo_kbd *kb, const u8 *data, unsigned int len);
	void (*report_touchpad)(struct pogo_kbd *kb, const u8 *data, unsigned int len);
	void (*handle_sync)(struct pogo_kbd *kb, const u8 *data, unsigned int len);
	/* a frame the keyboard pushes with the reply command of cmd_general */
	bool (*handle_status)(struct pogo_kbd *kb, const u8 *data, unsigned int len);
	int (*set_leds)(struct pogo_kbd *kb);
	u8 cmd_keys;
	u8 cmd_media_keys;
	u8 cmd_touchpad;
	u8 cmd_sync;
	u8 cmd_general;
};

static const struct pogo_proto pogo_owb_proto;
static const struct pogo_proto pogo_tc_proto;

static const char * const caihong_names[] = {
	"OPPO Pad 3 Pro Keyboard",
	"OnePlus Pad Pro Keyboard",
	"OnePlus Pad Smart Keyboard",
};

static const char * const erhai_names[] = {
	"OPPO Pad 4 Pro Keyboard",
	"OnePlus Pad 2 Pro Keyboard",
	"OnePlus Pad 3 Keyboard",
};

static const char * const iceland_names[] = {
	"OPPO Pad 5 Pro Smart Keyboard",
	"OnePlus Pad 3 Pro Smart Keyboard",
	"OnePlus Pad 4 Smart Keyboard",
};

struct pogo_kbd_hw {
	const struct pogo_proto *proto;
	unsigned int features;
	u32 tp_max_x, tp_max_y;
	u32 tp_res_x, tp_res_y;
	unsigned int tp_fingers;
	u16 vendor, product;
	const char *name;
	const char * const *names;
	unsigned int num_names;
};

static const struct pogo_kbd_hw pogo_caihong_hw = {
	.proto = &pogo_owb_proto,
	.tp_max_x = 2764,
	.tp_max_y = 1630,
	.tp_fingers = POGO_TOUCH_FINGERS,
	.vendor = 0x22d9,
	.product = 0x3869,
	.name = "Pogo Keyboard",
	.names = caihong_names,
	.num_names = ARRAY_SIZE(caihong_names),
};

static const struct pogo_kbd_hw pogo_erhai_hw = {
	.proto = &pogo_owb_proto,
	.features = POGO_FEAT_WAKE_NOTIFY,
	.tp_max_x = 2764,
	.tp_max_y = 1630,
	.tp_res_x = 23,
	.tp_res_y = 23,
	.tp_fingers = POGO_TOUCH_FINGERS,
	.vendor = 0x22d9,
	.product = 0x3869,
	.name = "Pogo Keyboard",
	.names = erhai_names,
	.num_names = ARRAY_SIZE(erhai_names),
};

static const struct pogo_kbd_hw pogo_iceland_hw = {
	.proto = &pogo_owb_proto,
	.features = POGO_FEAT_WAKE_NOTIFY | POGO_FEAT_BACKLIGHT,
	.tp_max_x = 2560,
	.tp_max_y = 1440,
	.tp_res_x = 24,
	.tp_res_y = 25,
	.tp_fingers = POGO_TOUCH_FINGERS,
	.vendor = 0x22d9,
	.product = 0x3869,
	.name = "Pogo Keyboard",
	.names = iceland_names,
	.num_names = ARRAY_SIZE(iceland_names),
};

/* The touchpad reports in the pixels of the panel; its size in mm is not known */
static const struct pogo_kbd_hw pogo_tb375fc_hw = {
	.proto = &pogo_tc_proto,
	.features = POGO_FEAT_WAKE_NOTIFY | POGO_FEAT_TABLET_SWITCH,
	.tp_max_x = 2944,
	.tp_max_y = 1840,
	.tp_fingers = 4,
	.vendor = 0x17ef,
	.product = 0x6175,
	.name = "Lenovo Keyboard Pack",
};

struct pogo_kbd {
	struct serdev_device *serdev;
	struct device *dev;

	struct gpio_desc *power_gpio;
	struct gpio_desc *tx_en_gpio;
	struct gpio_desc *wake_gpio;
	struct gpio_desc *plug_gpio;	/* attach and detach, where there is one */
	int wake_irq;
	int plug_irq;
	spinlock_t wake_lock;	/* wake_irq_enabled, with the irq it stands for */
	bool wake_irq_enabled;
	bool wake_armed;
	struct pinctrl *pinctrl;
	struct pinctrl_state *pins_attached;
	struct pinctrl_state *pins_detached;

	/* rx frame assembly, serdev receive context only */
	u8 rx_buf[OWB_RX_BUF_LEN];
	unsigned int rx_len;
	unsigned int rx_expected;
	unsigned int sync_cnt;
	bool in_frame;

	/* host -> keyboard transfers */
	struct mutex io_lock;
	spinlock_t xfer_lock;	/* tx_cmd, tx_pending, resp, resp_len */
	struct completion echo_done;
	struct completion resp_done;
	u8 tx_cmd;
	bool tx_pending;
	bool quitting;
	u8 resp[2 + OWB_MAX_PAYLOAD];	/* cmd, len, payload */
	unsigned int resp_len;

	/* link state */
	struct mutex state_lock;	/* powered, connected, hb_seen, retry_ms */
	bool powered;
	bool connected;
	bool hb_seen;		/* MCU left its plug-in phase */
	unsigned long last_rx;
	unsigned int retry_ms;
	u8 brand;
	const struct pogo_kbd_hw *hw;
	u8 mac[POGO_MAC_LEN];
	int battery_level;

	/* each on one workqueue only, which keeps it from overlapping itself */
	struct delayed_work detect_work;
	struct delayed_work hb_work;
	struct work_struct plug_work;
	struct work_struct led_work;
	bool caps_led;
	struct led_classdev backlight;
	u8 brightness;

	/* input */
	struct mutex input_lock;
	struct input_dev *kbd;
	struct input_dev *tp;
	struct input_dev *sw;
	u8 old_keys[POGO_KEY_REPORT_LEN];
	u8 old_media[POGO_MEDIA_REPORT_LEN];
	char kbd_name[64];
	char tp_name[64];
};

/* HID boot keyboard usage -> linux keycode, identical to usbkbd + vendor extras */
static const unsigned char pogo_keycode[256] = {
	  0,  0,  0,  0, 30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38,
	 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44,  2,  3,
	  4,  5,  6,  7,  8,  9, 10, 11, 28,  1, 14, 15, 57, 12, 13, 26,
	 27, 43, 43, 39, 40, 41, 51, 52, 53, 58, 59, 60, 61, 62, 63, 64,
	 65, 66, 67, 68, 87, 88, 99, 70, 119, 110, 102, 104, 111, 107, 109, 106,
	105, 108, 103, 69, 98, 55, 74, 78, 96, 79, 80, 81, 75, 76, 77, 71,
	 72, 73, 82, 83, 86, 127, 116, 117, 183, 184, 185, 186, 187, 188, 189, 190,
	191, 192, 193, 194, 134, 138, 130, 132, 128, 129, 131, 137, 133, 135, 136, 113,
	115, 114,  0,  0,  0, 121,  0, 89, 93, 124, 92, 94, 95,  0,  0,  0,
	122, 123, 90, 91, 85,  0,  0,  0,  0,  0,  0,  0, 111,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0, 179, 180,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0, 111,  0,  0,  0,  0,  0,  0,  0,
	 29, 42, 56, 125, 97, 54, 100, 126, 164, 166, 165, 163, 161, 115, 114, 113,
	150, 158, 159, 128, 136, 177, 178, 176, 142, 152, 173, 140,  0,  0,  0,  0
};

/* HID consumer usage -> linux keycode for the function row */
static const struct {
	u16 usage;
	u16 keycode;
} pogo_media_keys[] = {
	{ 0x070, KEY_BRIGHTNESSDOWN },
	{ 0x06f, KEY_BRIGHTNESSUP },
	{ 0x0e2, KEY_MUTE },
	{ 0x0ea, KEY_VOLUMEDOWN },
	{ 0x0e9, KEY_VOLUMEUP },
	{ 0x224, KEY_BACK },
	{ 0x38e, KEY_SCREENLOCK },
	{ 0x390, KEY_KBD_LAYOUT_NEXT },
	{ 0x391, KEY_MICMUTE },
	{ 0x392, KEY_TOUCHPAD_TOGGLE },
	{ 0x393, KEY_SEARCH },
	{ 0x394, KEY_FULL_SCREEN },
	{ 0x395, KEY_SELECTIVE_SCREENSHOT },
	{ 0x397, KEY_PROG1 },
	{ 0x398, KEY_PROG2 },
	{ 0x399, KEY_PROG3 },
	{ 0x0cd, KEY_PLAYPAUSE },
	{ 0x0b5, KEY_NEXTSONG },
	{ 0x0b6, KEY_PREVIOUSSONG },
	{ 0x244, KEY_APPSELECT },
	{ 0x2fa, KEY_ASSISTANT },
	{ 0x1d0, KEY_FN },
};

/* ------------------------------------------------------------------------ */
/* framing                                                                  */

static u16 owb_crc16(const u8 *buf, unsigned int len)
{
	u16 crc = OWB_CRC_INIT;
	unsigned int i, bit;

	for (i = 0; i < len; i++) {
		u8 data = buf[i];

		for (bit = 0; bit < 8; bit++) {
			bool feedback = (crc ^ (data << 8)) & 0x8000;

			crc <<= 1;
			if (feedback)
				crc ^= OWB_CRC_POLY;
			data <<= 1;
		}
	}
	return crc;
}

static unsigned int owb_build_frame(u8 *out, u8 cmd, const u8 *payload, u8 len)
{
	unsigned int n = 0;
	u16 crc;

	memset(out, OWB_HEAD_SYNC, OWB_HEAD_SYNC_LEN);
	n += OWB_HEAD_SYNC_LEN;
	out[n++] = OWB_START;
	out[n++] = OWB_ADDR_PAD;
	out[n++] = OWB_ADDR_KBD;
	out[n++] = cmd;
	out[n++] = len;
	memcpy(&out[n], payload, len);
	n += len;
	crc = owb_crc16(&out[OWB_HEAD_SYNC_LEN], OWB_HDR_LEN + len);
	out[n++] = crc >> 8;
	out[n++] = crc & 0xff;
	out[n++] = OWB_END;
	memset(&out[n], OWB_TAIL_SYNC, OWB_TAIL_SYNC_LEN);
	n += OWB_TAIL_SYNC_LEN;

	return n;
}

static const u8 owb_tc_rows[8][16] = {
	{ 0xe8, 0x39, 0x10, 0xbd, 0x3a, 0xa5, 0xc0, 0xa9,
	  0xd3, 0x35, 0xe0, 0xeb, 0xb0, 0x19, 0xed, 0x1f },
	{ 0xd1, 0xd5, 0xe6, 0xbc, 0xd4, 0xcc, 0xf9, 0xce,
	  0xd0, 0xfb, 0xe5, 0xa1, 0xb1, 0xfd, 0x13, 0x1e },
	{ 0xc6, 0xca, 0xa4, 0x11, 0xf6, 0xbf, 0xee, 0xdc,
	  0xd2, 0xda, 0xf3, 0xa2, 0xcb, 0x1c, 0xc8, 0x18 },
	{ 0x33, 0x3f, 0xe3, 0xab, 0x38, 0xbb, 0xc3, 0xd8,
	  0xd6, 0x12, 0xb3, 0x30, 0xe2, 0x32, 0xa0, 0x1d },
	{ 0xde, 0xac, 0xe9, 0xae, 0xf1, 0xba, 0xc4, 0xe7,
	  0xcf, 0xec, 0xea, 0xb4, 0xf4, 0xfe, 0x14, 0xb2 },
	{ 0x3d, 0x3b, 0xdd, 0xb7, 0xef, 0xb8, 0xc5, 0xcd,
	  0xaa, 0xdf, 0xbe, 0x37, 0xf5, 0xf8, 0xaf, 0x3c },
	{ 0x34, 0x3e, 0xa7, 0xad, 0xb5, 0x16, 0x1a, 0xfc,
	  0xe4, 0xb6, 0xff, 0xc2, 0x36, 0xd7, 0xc9, 0x1b },
	{ 0x17, 0xf0, 0xfa, 0xa8, 0xa3, 0xb9, 0xc7, 0xf2,
	  0x31, 0xd9, 0xe1, 0x15, 0xf7, 0xdb, 0xa6, 0xc1 },
};

static u8 owb_tc_sum(const u8 *buf, unsigned int len)
{
	u8 sum = 0;

	while (len--)
		sum += *buf++;
	return sum;
}

static unsigned int owb_tc_encode(u8 *out, const u8 *row, u8 value)
{
	out[0] = row[15 - (value >> 4)];
	out[1] = row[15 - (value & 0xf)];
	return 2;
}

static unsigned int owb_tc_build_frame(u8 *out, u8 cmd, const u8 *payload, u8 len)
{
	const u8 *row = owb_tc_rows[get_random_u8() % ARRAY_SIZE(owb_tc_rows)];
	unsigned int n = OWB_HEAD_SYNC_LEN, i;

	memset(out, OWB_HEAD_SYNC, OWB_HEAD_SYNC_LEN);
	out[n++] = OWB_TC_START;
	out[n++] = cmd;
	n += owb_tc_encode(&out[n], row, len);
	for (i = 0; i < len; i++)
		n += owb_tc_encode(&out[n], row, payload[i]);
	n += owb_tc_encode(&out[n], row, owb_tc_sum(&out[OWB_HEAD_SYNC_LEN],
						    n - OWB_HEAD_SYNC_LEN));
	out[n++] = OWB_TC_END;
	memset(&out[n], OWB_HEAD_SYNC, OWB_TAIL_SYNC_LEN);
	n += OWB_TAIL_SYNC_LEN;

	return n;
}

/* ------------------------------------------------------------------------ */
/* host -> keyboard                                                         */

static bool pogo_wait_echo(struct pogo_kbd *kb, unsigned int ms)
{
	return wait_for_completion_timeout(&kb->echo_done, msecs_to_jiffies(ms));
}

/*
 * Send cmd/payload and optionally wait for the cmd + 1 reply.  The reply
 * (cmd, len, data...) is copied to @resp when non-NULL and its length is
 * returned.  Process context only; serialised by io_lock.
 */
static int pogo_xfer(struct pogo_kbd *kb, u8 cmd, const u8 *payload, u8 len,
		     u8 *resp, unsigned int resp_size)
{
	u8 frame[OWB_TX_BUF_LEN];
	unsigned int frame_len;
	int attempt, ret = -ETIMEDOUT;
	s64 gate_us = 0;
	ktime_t start;

	if (len > OWB_MAX_PAYLOAD)
		return -EINVAL;

	frame_len = kb->hw->proto->build_frame(frame, cmd, payload, len);
	print_hex_dump_debug("pogo tx: ", DUMP_PREFIX_NONE, 32, 1, frame, frame_len, false);

	mutex_lock(&kb->io_lock);
	for (attempt = 0; attempt < POGO_XFER_RETRIES; attempt++) {
		bool echoed = false;

		/*
		 * A late echo or reply of the previous attempt is as good as
		 * the one to this attempt, as the frame is the same. xfer_lock
		 * only keeps it off the resp buffer while that is copied out.
		 */
		spin_lock(&kb->xfer_lock);
		reinit_completion(&kb->echo_done);
		reinit_completion(&kb->resp_done);
		kb->tx_cmd = cmd;
		kb->tx_pending = true;
		spin_unlock(&kb->xfer_lock);

		gpiod_set_value_cansleep(kb->tx_en_gpio, 1);
		usleep_range(POGO_TX_GATE_ON_US, POGO_TX_GATE_ON_US + 50);

		start = ktime_get();
		ret = serdev_device_write(kb->serdev, frame, frame_len,
					  msecs_to_jiffies(POGO_RESP_TIMEOUT_MS));

		/*
		 * Release the wire as soon as the frame is out: the MCU answers
		 * within a few hundred microseconds and would collide with our
		 * idle-high TX driver otherwise.  The echo says when.  The serial
		 * core only polls the transmitter in whole jiffies, and a fixed
		 * time would cut a frame that starts late because the port had
		 * to resume first.
		 */
		if (ret >= 0)
			echoed = pogo_wait_echo(kb, POGO_TX_GATE_MAX_MS);
		gpiod_set_value_cansleep(kb->tx_en_gpio, 0);
		gate_us = ktime_us_delta(ktime_get(), start);

		if (ret < 0) {
			dev_warn(kb->dev, "cmd 0x%02x write failed: %d\n", cmd, ret);
			continue;
		}
		/* it can still be on its way through the tty buffer */
		if (!echoed)
			echoed = pogo_wait_echo(kb, POGO_ECHO_TIMEOUT_MS);
		if (!echoed) {
			dev_dbg(kb->dev, "cmd 0x%02x: no echo\n", cmd);
			ret = -EIO;
			continue;
		}
		if (!resp) {
			ret = 0;
			break;
		}
		if (wait_for_completion_timeout(&kb->resp_done,
						msecs_to_jiffies(POGO_RESP_TIMEOUT_MS))) {
			spin_lock(&kb->xfer_lock);
			kb->tx_pending = false;
			ret = min(kb->resp_len, resp_size);
			memcpy(resp, kb->resp, ret);
			spin_unlock(&kb->xfer_lock);
			dev_dbg(kb->dev, "cmd 0x%02x: %u bytes, gate shut after %lld us, reply after %lld us\n",
				cmd, frame_len, gate_us, ktime_us_delta(ktime_get(), start));
			break;
		}
		dev_dbg(kb->dev, "cmd 0x%02x: no reply\n", cmd);
		ret = -ETIMEDOUT;
	}
	spin_lock(&kb->xfer_lock);
	kb->tx_pending = false;
	spin_unlock(&kb->xfer_lock);
	mutex_unlock(&kb->io_lock);

	return ret;
}

static int pogo_set_general(struct pogo_kbd *kb, u8 sub, u8 value)
{
	const u8 payload[] = { sub, 0x01, value };
	u8 resp[8];
	int ret;

	ret = pogo_xfer(kb, kb->hw->proto->cmd_general, payload, sizeof(payload),
			resp, sizeof(resp));
	if (ret < 0)
		return ret;
	if (ret < 3 || resp[0] != kb->hw->proto->cmd_general + 1 || resp[2] != sub)
		return -EPROTO;
	/* the sleep notification comes back with a status, 1 when the MCU took it */
	if (sub == OWB_GEN_SLEEP && ret >= 6 && resp[5] != 1)
		return -EIO;
	return 0;
}

static int owb_set_leds(struct pogo_kbd *kb)
{
	/* parameter 0x0D "led state": caps, reserved, mute, mic */
	const u8 payload[] = { 0x0D, 0x04, kb->caps_led, 0x00, 0x00, 0x00 };

	return pogo_xfer(kb, OWB_CMD_PARAM_SET, payload, sizeof(payload),
			 NULL, 0);
}

static int owb_tc_set_leds(struct pogo_kbd *kb)
{
	const u8 payload[] = { OWB_TC_PARAM_CAPS_LED, 0x01, kb->caps_led };

	return pogo_xfer(kb, OWB_TC_CMD_PARAM_SET, payload, sizeof(payload),
			 NULL, 0);
}

/* ------------------------------------------------------------------------ */
/* input reporting (input_lock held)                                        */

static void pogo_report_keys(struct pogo_kbd *kb, const u8 *rep)
{
	struct input_dev *input = kb->kbd;
	int i;

	for (i = 0; i < 8; i++)
		input_report_key(input, pogo_keycode[i + 224], (rep[0] >> i) & 1);

	for (i = 2; i < POGO_KEY_REPORT_LEN; i++) {
		u8 old = kb->old_keys[i], new = rep[i];

		if (old > 3 && !memchr(rep + 2, old, 6)) {
			if (pogo_keycode[old])
				input_report_key(input, pogo_keycode[old], 0);
			else
				dev_dbg(kb->dev, "unknown scancode %#x released\n", old);
		}
		if (new > 3 && !memchr(kb->old_keys + 2, new, 6)) {
			if (pogo_keycode[new])
				input_report_key(input, pogo_keycode[new], 1);
			else
				dev_dbg(kb->dev, "unknown scancode %#x pressed\n", new);
		}
	}
	input_sync(input);
	memcpy(kb->old_keys, rep, POGO_KEY_REPORT_LEN);
}

static void owb_report_keys(struct pogo_kbd *kb, const u8 *data, unsigned int len)
{
	if (len >= POGO_KEY_REPORT_LEN)
		pogo_report_keys(kb, data);
}

/* modifiers and six usages, without the reserved byte of a boot report */
static void owb_tc_report_keys(struct pogo_kbd *kb, const u8 *data, unsigned int len)
{
	u8 rep[POGO_KEY_REPORT_LEN] = { };

	if (len < OWB_TC_KEY_REPORT_LEN)
		return;
	rep[0] = data[0];
	memcpy(&rep[2], &data[1], OWB_TC_KEY_REPORT_LEN - 1);
	pogo_report_keys(kb, rep);
}

static int pogo_media_keycode(u16 usage)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(pogo_media_keys); i++)
		if (pogo_media_keys[i].usage == usage)
			return pogo_media_keys[i].keycode;
	return 0;
}

static bool pogo_media_has(const u8 *rep, u16 usage)
{
	return get_unaligned_le16(rep) == usage ||
	       get_unaligned_le16(rep + 2) == usage;
}

static void pogo_report_media(struct pogo_kbd *kb, const u8 *rep)
{
	struct input_dev *input = kb->kbd;
	int i;

	for (i = 0; i < POGO_MEDIA_REPORT_LEN; i += 2) {
		u16 old = get_unaligned_le16(kb->old_media + i);
		u16 new = get_unaligned_le16(rep + i);
		int code;

		if (old && !pogo_media_has(rep, old)) {
			code = pogo_media_keycode(old);
			if (code)
				input_report_key(input, code, 0);
		}
		if (new && !pogo_media_has(kb->old_media, new)) {
			code = pogo_media_keycode(new);
			if (code)
				input_report_key(input, code, 1);
			else
				dev_dbg(kb->dev, "unknown consumer usage %#x\n", new);
		}
	}
	input_sync(input);
	memcpy(kb->old_media, rep, POGO_MEDIA_REPORT_LEN);
}

/*
 * Touchpad payload: fingers x {flags, x_lo, x_hi, y_lo, y_hi} followed by
 * an optional 16 bit pressure, a finger count byte and a button byte.
 * flags: [7:4] slot id, [1] down, [1:0] palm (2 = palm).
 */
static void owb_report_touchpad(struct pogo_kbd *kb, const u8 *data,
				unsigned int len)
{
	struct input_dev *input = kb->tp;
	unsigned int fingers, i;
	u8 buttons;

	if (len < 2)
		return;
	buttons = data[len - 1];
	fingers = data[len - 2];
	if (fingers > POGO_TOUCH_FINGERS ||
	    fingers * POGO_TOUCH_REC_LEN + 2 > len)
		return;

	for (i = 0; i < fingers; i++) {
		const u8 *rec = data + i * POGO_TOUCH_REC_LEN;
		unsigned int slot = rec[0] >> 4;
		bool down = rec[0] & BIT(1);
		unsigned int tool = (rec[0] & 0x03) == 0x02 ?
				    MT_TOOL_PALM : MT_TOOL_FINGER;

		if (slot >= POGO_TOUCH_FINGERS)
			continue;
		input_mt_slot(input, slot);
		input_mt_report_slot_state(input, tool, down);
		if (down) {
			input_report_abs(input, ABS_MT_POSITION_X,
					 get_unaligned_le16(rec + 1));
			input_report_abs(input, ABS_MT_POSITION_Y,
					 get_unaligned_le16(rec + 3));
		}
	}
	input_mt_sync_frame(input);
	/* clickpad: libinput derives left/right from the finger position */
	input_report_key(input, BTN_LEFT, buttons & 0x03);
	input_sync(input);
}

/*
 * Touchpad payload: a button byte followed by fingers x {flags, x_lo, x_hi,
 * y_lo, y_hi}.  flags: [7:4] slot id, [0] down.  A finger left out of a report
 * has been lifted.
 */
static void owb_tc_report_touchpad(struct pogo_kbd *kb, const u8 *data,
				   unsigned int len)
{
	struct input_dev *input = kb->tp;
	unsigned int fingers, i;

	if (len < 1)
		return;
	fingers = (len - 1) / POGO_TOUCH_REC_LEN;
	if (fingers > kb->hw->tp_fingers)
		return;

	for (i = 0; i < fingers; i++) {
		const u8 *rec = data + 1 + i * POGO_TOUCH_REC_LEN;
		unsigned int slot = rec[0] >> 4;
		bool down = rec[0] & BIT(0);

		if (slot >= kb->hw->tp_fingers)
			continue;
		input_mt_slot(input, slot);
		input_mt_report_slot_state(input, MT_TOOL_FINGER, down);
		if (down) {
			input_report_abs(input, ABS_MT_POSITION_X,
					 get_unaligned_le16(rec + 1));
			input_report_abs(input, ABS_MT_POSITION_Y,
					 get_unaligned_le16(rec + 3));
		}
	}
	input_mt_sync_frame(input);
	input_report_key(input, BTN_LEFT, data[0] & 0x03);
	input_sync(input);
}

/* state_lock held, as a frame can still come when the keyboard has lost power */
static void pogo_report_tablet_mode(struct pogo_kbd *kb, bool tablet)
{
	if (!kb->sw)
		return;
	input_report_switch(kb->sw, SW_TABLET_MODE, tablet);
	input_sync(kb->sw);
}

static void pogo_release_all(struct pogo_kbd *kb)
{
	static const u8 zeros[POGO_KEY_REPORT_LEN];

	if (kb->kbd) {
		pogo_report_keys(kb, zeros);
		pogo_report_media(kb, zeros);
	}
	if (kb->tp) {
		input_mt_sync_frame(kb->tp);
		input_report_key(kb->tp, BTN_LEFT, 0);
		input_sync(kb->tp);
	}
}

static int pogo_kbd_event(struct input_dev *input, unsigned int type,
			  unsigned int code, int value)
{
	struct pogo_kbd *kb = input_get_drvdata(input);

	if (type != EV_LED || code != LED_CAPSL)
		return -EINVAL;

	kb->caps_led = !!value;
	schedule_work(&kb->led_work);
	return 0;
}

static int pogo_register_inputs(struct pogo_kbd *kb)
{
	struct input_dev *kbd, *tp;
	const char *name;
	int i, ret;

	name = kb->hw->name;
	if (kb->brand >= 1 && kb->brand <= kb->hw->num_names)
		name = kb->hw->names[kb->brand - 1];
	snprintf(kb->kbd_name, sizeof(kb->kbd_name), "%s", name);
	snprintf(kb->tp_name, sizeof(kb->tp_name), "%s Touchpad", name);

	kbd = input_allocate_device();
	tp = input_allocate_device();
	if (!kbd || !tp) {
		ret = -ENOMEM;
		goto err_free;
	}

	kbd->name = kb->kbd_name;
	kbd->phys = "pogo/input0";
	kbd->dev.parent = kb->dev;
	kbd->id.bustype = BUS_HOST;
	kbd->id.vendor = kb->hw->vendor;
	kbd->id.product = kb->hw->product;
	kbd->id.version = 0x0010;
	kbd->event = pogo_kbd_event;
	input_set_drvdata(kbd, kb);
	__set_bit(EV_KEY, kbd->evbit);
	__set_bit(EV_REP, kbd->evbit);
	__set_bit(EV_LED, kbd->evbit);
	__set_bit(LED_CAPSL, kbd->ledbit);
	for (i = 0; i < ARRAY_SIZE(pogo_keycode); i++)
		if (pogo_keycode[i])
			__set_bit(pogo_keycode[i], kbd->keybit);
	for (i = 0; i < ARRAY_SIZE(pogo_media_keys); i++)
		__set_bit(pogo_media_keys[i].keycode, kbd->keybit);

	tp->name = kb->tp_name;
	tp->phys = "pogo/input1";
	tp->dev.parent = kb->dev;
	tp->id.bustype = BUS_HOST;
	tp->id.vendor = kb->hw->vendor;
	tp->id.product = kb->hw->product;
	tp->id.version = 0x0010;
	input_set_drvdata(tp, kb);
	__set_bit(EV_KEY, tp->evbit);
	__set_bit(BTN_LEFT, tp->keybit);
	__set_bit(INPUT_PROP_POINTER, tp->propbit);
	__set_bit(INPUT_PROP_BUTTONPAD, tp->propbit);
	input_set_abs_params(tp, ABS_MT_POSITION_X, 0, kb->hw->tp_max_x, 0, 0);
	input_set_abs_params(tp, ABS_MT_POSITION_Y, 0, kb->hw->tp_max_y, 0, 0);
	input_abs_set_res(tp, ABS_MT_POSITION_X, kb->hw->tp_res_x);
	input_abs_set_res(tp, ABS_MT_POSITION_Y, kb->hw->tp_res_y);
	ret = input_mt_init_slots(tp, kb->hw->tp_fingers,
				  INPUT_MT_POINTER | INPUT_MT_DROP_UNUSED);
	if (ret)
		goto err_free;

	ret = input_register_device(kbd);
	if (ret)
		goto err_free;
	ret = input_register_device(tp);
	if (ret) {
		input_unregister_device(kbd);
		kbd = NULL;
		goto err_free;
	}

	mutex_lock(&kb->input_lock);
	kb->kbd = kbd;
	kb->tp = tp;
	mutex_unlock(&kb->input_lock);
	return 0;

err_free:
	input_free_device(tp);
	input_free_device(kbd);
	return ret;
}

static void pogo_unregister_inputs(struct pogo_kbd *kb)
{
	struct input_dev *kbd, *tp;

	mutex_lock(&kb->input_lock);
	pogo_release_all(kb);
	kbd = kb->kbd;
	tp = kb->tp;
	kb->kbd = NULL;
	kb->tp = NULL;
	memset(kb->old_keys, 0, sizeof(kb->old_keys));
	memset(kb->old_media, 0, sizeof(kb->old_media));
	mutex_unlock(&kb->input_lock);

	if (tp)
		input_unregister_device(tp);
	if (kbd)
		input_unregister_device(kbd);

	/* the next input devices start with the LED off */
	kb->caps_led = false;
}

/* ------------------------------------------------------------------------ */
/* rx path (serdev receive context)                                         */

static void owb_handle_sync(struct pogo_kbd *kb, const u8 *p, unsigned int len)
{
	bool replug = false;

	if (len < 2)
		return;

	mutex_lock(&kb->state_lock);
	if (p[0] == OWB_SYNC_PLUG_IN && p[1] == 0x02 && len >= 9) {
		kb->brand = p[2];
		memcpy(kb->mac, &p[3], POGO_MAC_LEN);
		/*
		 * The MCU repeats this frame until the host has talked to it;
		 * only a plug-in frame after regular heartbeats is a re-plug.
		 */
		replug = kb->connected && kb->hb_seen;
	} else if (p[0] == OWB_SYNC_HEARTBEAT && p[1] == 0x02 && len >= 10) {
		kb->brand = p[3];
		memcpy(kb->mac, &p[4], POGO_MAC_LEN);
		kb->hb_seen = true;
	}

	/* a frame can still be on its way when the keyboard loses power */
	if (kb->powered && (!kb->connected || replug)) {
		WRITE_ONCE(kb->connected, true);
		kb->hb_seen = false;
		kb->retry_ms = POGO_RETRY_MIN_MS;
		schedule_work(&kb->plug_work);
	}
	mutex_unlock(&kb->state_lock);
}

/* pushed by the keyboard on its own, so not a reply */
static bool owb_handle_status(struct pogo_kbd *kb, const u8 *p, unsigned int len)
{
	if (len < 4 || p[0] != OWB_GEN_BATTERY_STATUS)
		return false;
	WRITE_ONCE(kb->battery_level, p[2]);
	return true;
}

/*
 * The keyboard tells when it has turned its keys and touchpad off, which the
 * stock driver passes on as KEY_KB_DISABLE and KEY_KB_ENABLE.  With no sensor on
 * the tablet side for it, this should be the keyboard folded back behind the
 * tablet.
 */
static bool owb_tc_handle_status(struct pogo_kbd *kb, const u8 *p, unsigned int len)
{
	if (len < 3 || p[0] != OWB_TC_GEN_KB_ENABLE)
		return false;

	mutex_lock(&kb->state_lock);
	if (kb->connected)
		pogo_report_tablet_mode(kb, !p[2]);
	mutex_unlock(&kb->state_lock);
	return true;
}

static void pogo_handle_frame(struct pogo_kbd *kb, u8 cmd, const u8 *payload, u8 len)
{
	const struct pogo_proto *proto = kb->hw->proto;

	WRITE_ONCE(kb->last_rx, jiffies);

	if (cmd == proto->cmd_keys) {
		mutex_lock(&kb->input_lock);
		if (kb->kbd)
			proto->report_keys(kb, payload, len);
		mutex_unlock(&kb->input_lock);
	} else if (cmd == proto->cmd_media_keys) {
		if (len < POGO_MEDIA_REPORT_LEN)
			return;
		mutex_lock(&kb->input_lock);
		if (kb->kbd)
			pogo_report_media(kb, payload);
		mutex_unlock(&kb->input_lock);
	} else if (cmd == proto->cmd_touchpad) {
		mutex_lock(&kb->input_lock);
		if (kb->tp)
			proto->report_touchpad(kb, payload, len);
		mutex_unlock(&kb->input_lock);
	} else if (cmd == proto->cmd_sync) {
		if (proto->handle_sync)
			proto->handle_sync(kb, payload, len);
	} else {
		if (cmd == proto->cmd_general + 1 &&
		    proto->handle_status(kb, payload, len))
			return;

		spin_lock(&kb->xfer_lock);
		if (kb->tx_pending && cmd == kb->tx_cmd + 1) {
			/* reply layout for callers: cmd, len, payload */
			kb->resp[0] = cmd;
			kb->resp[1] = len;
			memcpy(&kb->resp[2], payload, len);
			kb->resp_len = len + 2;
			complete(&kb->resp_done);
		} else {
			dev_dbg(kb->dev, "unhandled frame cmd 0x%02x len %u\n",
				cmd, len);
		}
		spin_unlock(&kb->xfer_lock);
	}
}

/* our own frame echoed back through the shared wire */
static bool pogo_handle_echo(struct pogo_kbd *kb, u8 cmd)
{
	bool echo;

	spin_lock(&kb->xfer_lock);
	echo = kb->tx_pending && cmd == kb->tx_cmd;
	if (echo)
		complete(&kb->echo_done);
	spin_unlock(&kb->xfer_lock);

	return echo;
}

static void owb_rx_frame_done(struct pogo_kbd *kb)
{
	const u8 *f = kb->rx_buf;
	unsigned int n = kb->rx_len;
	u16 crc = (f[n - 5] << 8) | f[n - 4];

	if (f[n - 3] != OWB_END || f[n - 2] != OWB_TAIL_SYNC ||
	    f[n - 1] != OWB_TAIL_SYNC) {
		dev_dbg(kb->dev, "bad frame trailer\n");
		return;
	}
	if (crc != owb_crc16(f, n - 5)) {
		dev_dbg(kb->dev, "bad crc %04x\n", crc);
		return;
	}
	if (f[1] == OWB_ADDR_PAD)
		pogo_handle_echo(kb, f[3]);
	else if (f[1] == OWB_ADDR_KBD)
		pogo_handle_frame(kb, f[3], &f[OWB_HDR_LEN], f[4]);
}

static void owb_rx_byte(struct pogo_kbd *kb, u8 c)
{
	if (!kb->in_frame) {
		if (c == OWB_HEAD_SYNC) {
			kb->sync_cnt++;
			return;
		}
		if ((c == OWB_START || c == OWB_START_REPEAT) &&
		    kb->sync_cnt >= 4) {
			kb->in_frame = true;
			kb->rx_len = 0;
			kb->rx_expected = 0;
			kb->rx_buf[kb->rx_len++] = c;
		}
		kb->sync_cnt = 0;
		return;
	}

	kb->rx_buf[kb->rx_len++] = c;

	if (kb->rx_len == OWB_HDR_LEN) {
		if (c > OWB_MAX_PAYLOAD) {
			kb->in_frame = false;
			return;
		}
		kb->rx_expected = OWB_HDR_LEN + c + OWB_TRAILER_LEN;
	}
	if (!kb->rx_expected || kb->rx_len < kb->rx_expected)
		return;

	kb->in_frame = false;
	owb_rx_frame_done(kb);
}

static int owb_tc_symbol(const u8 *row, u8 c)
{
	const u8 *p = memchr(row, c, ARRAY_SIZE(owb_tc_rows[0]));

	return p ? 15 - (p - row) : -1;
}

static const u8 *owb_tc_find_row(u8 c)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(owb_tc_rows); i++)
		if (owb_tc_symbol(owb_tc_rows[i], c) >= 0)
			return owb_tc_rows[i];
	return NULL;
}

/* The first frame after power on means the keyboard is up */
static void owb_tc_set_connected(struct pogo_kbd *kb)
{
	if (READ_ONCE(kb->connected))
		return;

	mutex_lock(&kb->state_lock);
	if (kb->powered && !kb->connected) {
		WRITE_ONCE(kb->connected, true);
		pogo_report_tablet_mode(kb, false);
		schedule_work(&kb->plug_work);
	}
	mutex_unlock(&kb->state_lock);
}

/*
 * The enable state is lost if the keyboard sends it while the UART sleeps.  A key
 * or a finger going down says that it is on, whatever was heard last.  A release
 * says nothing, as the keyboard may send one after it has turned off.
 */
static void owb_tc_note_use(struct pogo_kbd *kb, u8 cmd, const u8 *p, unsigned int len)
{
	bool used = false;
	unsigned int i;

	if (cmd == OWB_TC_CMD_KEYS || cmd == OWB_TC_CMD_MEDIA_KEYS) {
		used = memchr_inv(p, 0, len);
	} else if (cmd == OWB_TC_CMD_TOUCHPAD && len) {
		used = p[0] & 0x03;
		for (i = 1; i + POGO_TOUCH_REC_LEN <= len; i += POGO_TOUCH_REC_LEN)
			if (p[i] & BIT(0))
				used = true;
	}
	if (!used)
		return;

	mutex_lock(&kb->state_lock);
	if (kb->connected)
		pogo_report_tablet_mode(kb, false);
	mutex_unlock(&kb->state_lock);
}

/* rx_buf: start, cmd, e(len), e(payload[len]), e(sum) */
static void owb_tc_rx_frame_done(struct pogo_kbd *kb)
{
	const u8 *sym = &kb->rx_buf[OWB_TC_HDR_LEN];
	unsigned int n = (kb->rx_len - OWB_TC_HDR_LEN) / 2, i;
	u8 msg[OWB_MAX_PAYLOAD + 2];	/* len, payload, sum */
	const u8 *row;
	u8 cmd = kb->rx_buf[1];

	if (kb->rx_len < OWB_TC_HDR_LEN + OWB_TC_SYMBOLS(0) ||
	    (kb->rx_len - OWB_TC_HDR_LEN) % 2 || n > sizeof(msg)) {
		dev_dbg(kb->dev, "bad frame length %u\n", kb->rx_len);
		return;
	}

	row = owb_tc_find_row(sym[0]);
	if (!row) {
		dev_dbg(kb->dev, "unknown symbol %02x\n", sym[0]);
		return;
	}
	for (i = 0; i < n; i++) {
		int hi = owb_tc_symbol(row, sym[2 * i]);
		int lo = owb_tc_symbol(row, sym[2 * i + 1]);

		if (hi < 0 || lo < 0) {
			dev_dbg(kb->dev, "bad symbol at %u\n", i);
			return;
		}
		msg[i] = hi << 4 | lo;
	}

	if (msg[0] != n - 2) {
		dev_dbg(kb->dev, "bad length %u\n", msg[0]);
		return;
	}
	if (msg[n - 1] != owb_tc_sum(kb->rx_buf, kb->rx_len - 2)) {
		dev_dbg(kb->dev, "bad sum %02x\n", msg[n - 1]);
		return;
	}

	if (pogo_handle_echo(kb, cmd))
		return;

	owb_tc_set_connected(kb);
	owb_tc_note_use(kb, cmd, &msg[1], msg[0]);
	pogo_handle_frame(kb, cmd, &msg[1], msg[0]);
}

/* The sync bytes only pad the frame; no symbol has their value */
static void owb_tc_rx_byte(struct pogo_kbd *kb, u8 c)
{
	if (c == OWB_HEAD_SYNC)
		return;

	if (c == OWB_TC_START || c == OWB_TC_START_REPEAT) {
		kb->in_frame = true;
		kb->rx_len = 0;
	} else if (!kb->in_frame) {
		return;
	} else if (c == OWB_TC_END) {
		kb->in_frame = false;
		owb_tc_rx_frame_done(kb);
		return;
	} else if (kb->rx_len == sizeof(kb->rx_buf)) {
		kb->in_frame = false;
		return;
	}
	kb->rx_buf[kb->rx_len++] = c;
}

static const struct pogo_proto pogo_owb_proto = {
	.build_frame = owb_build_frame,
	.rx_byte = owb_rx_byte,
	.report_keys = owb_report_keys,
	.report_touchpad = owb_report_touchpad,
	.handle_sync = owb_handle_sync,
	.handle_status = owb_handle_status,
	.set_leds = owb_set_leds,
	.cmd_keys = OWB_CMD_KEYS,
	.cmd_media_keys = OWB_CMD_MEDIA_KEYS,
	.cmd_touchpad = OWB_CMD_TOUCHPAD,
	.cmd_sync = OWB_CMD_SYNC_UPLOAD,
	.cmd_general = OWB_CMD_GENERAL,
};

static const struct pogo_proto pogo_tc_proto = {
	.build_frame = owb_tc_build_frame,
	.rx_byte = owb_tc_rx_byte,
	.report_keys = owb_tc_report_keys,
	.report_touchpad = owb_tc_report_touchpad,
	.handle_status = owb_tc_handle_status,
	.set_leds = owb_tc_set_leds,
	.cmd_keys = OWB_TC_CMD_KEYS,
	.cmd_media_keys = OWB_TC_CMD_MEDIA_KEYS,
	.cmd_touchpad = OWB_TC_CMD_TOUCHPAD,
	.cmd_sync = OWB_TC_CMD_SYNC_UPLOAD,
	.cmd_general = OWB_TC_CMD_GENERAL,
};

static size_t pogo_receive_buf(struct serdev_device *serdev, const u8 *data,
			       size_t count)
{
	struct pogo_kbd *kb = serdev_device_get_drvdata(serdev);
	size_t i;

	/* teardown: drop what still comes in once remove started */
	if (READ_ONCE(kb->quitting))
		return count;

	print_hex_dump_debug("pogo rx: ", DUMP_PREFIX_NONE, 32, 1, data, count, false);
	for (i = 0; i < count; i++)
		kb->hw->proto->rx_byte(kb, data[i]);
	return count;
}

static const struct serdev_device_ops pogo_serdev_ops = {
	.receive_buf = pogo_receive_buf,
	.write_wakeup = serdev_device_write_wakeup,
};

/* ------------------------------------------------------------------------ */
/* power / attach state machine (process context)                           */

static void pogo_wake_irq_enable(struct pogo_kbd *kb, bool enable)
{
	unsigned long flags;

	/* the ISR turns the irq off too, so the check and the change are one step */
	spin_lock_irqsave(&kb->wake_lock, flags);
	if (enable != kb->wake_irq_enabled) {
		kb->wake_irq_enabled = enable;
		if (enable)
			enable_irq(kb->wake_irq);
		else
			disable_irq_nosync(kb->wake_irq);
	}
	spin_unlock_irqrestore(&kb->wake_lock, flags);
}

static void pogo_power_on(struct pogo_kbd *kb)
{
	dev_dbg(kb->dev, "power on\n");
	mutex_lock(&kb->state_lock);
	WRITE_ONCE(kb->connected, false);
	kb->hb_seen = false;
	WRITE_ONCE(kb->battery_level, -1);
	WRITE_ONCE(kb->last_rx, jiffies);
	kb->powered = true;
	mutex_unlock(&kb->state_lock);
	gpiod_set_value_cansleep(kb->power_gpio, 1);

	/* detach shows on the plug GPIO, so no heartbeats to watch there */
	if (kb->plug_gpio) {
		msleep(POGO_POWER_ON_MS);
		pinctrl_select_state(kb->pinctrl, kb->pins_attached);
		return;
	}
	mod_delayed_work(system_dfl_wq, &kb->hb_work,
			 msecs_to_jiffies(POGO_HB_POLL_MS));
}

static void pogo_power_off(struct pogo_kbd *kb)
{
	bool was_connected;

	mutex_lock(&kb->state_lock);
	was_connected = kb->connected;
	WRITE_ONCE(kb->connected, false);
	kb->powered = false;
	pogo_report_tablet_mode(kb, true);
	mutex_unlock(&kb->state_lock);

	dev_dbg(kb->dev, "power off\n");
	gpiod_set_value_cansleep(kb->power_gpio, 0);
	if (kb->plug_gpio)
		pinctrl_select_state(kb->pinctrl, kb->pins_detached);
	if (was_connected)
		dev_info(kb->dev, "keyboard detached\n");

	/*
	 * Unregister whenever the devices exist, not only when connected:
	 * pogo_plug_work() can race a disconnect and register them after
	 * this function already ran once, and pogo_remove() relies on this
	 * to release them.  No-op when already unregistered.
	 */
	pogo_unregister_inputs(kb);
}

static void pogo_detect_work(struct work_struct *work)
{
	struct pogo_kbd *kb = container_of(work, struct pogo_kbd,
					   detect_work.work);

	bool powered;
	int i;

	mutex_lock(&kb->state_lock);
	powered = kb->powered;
	mutex_unlock(&kb->state_lock);

	if (kb->plug_gpio) {
		bool attached = gpiod_get_value_cansleep(kb->plug_gpio) > 0;

		if (attached && !powered)
			pogo_power_on(kb);
		else if (!attached && powered)
			pogo_power_off(kb);
		return;
	}

	if (powered)
		return;

	/* the unpowered keyboard holds the wire low; require a stable level */
	for (i = 0; i < POGO_DETECT_SAMPLES; i++) {
		if (!gpiod_get_value_cansleep(kb->wake_gpio))
			break;
		msleep(POGO_DETECT_SAMPLE_MS);
	}
	if (i == POGO_DETECT_SAMPLES) {
		pogo_power_on(kb);
		return;
	}

	mutex_lock(&kb->state_lock);
	kb->retry_ms = POGO_RETRY_MIN_MS;
	mutex_unlock(&kb->state_lock);
	pogo_wake_irq_enable(kb, true);
	/* the edge may have happened before the irq was armed */
	if (gpiod_get_value_cansleep(kb->wake_gpio))
		mod_delayed_work(system_dfl_wq, &kb->detect_work,
				 msecs_to_jiffies(POGO_DETECT_DEBOUNCE_MS));
}

static void pogo_hb_work(struct work_struct *work)
{
	struct pogo_kbd *kb = container_of(work, struct pogo_kbd, hb_work.work);
	unsigned int timeout, retry_ms;
	bool powered, connected;

	mutex_lock(&kb->state_lock);
	powered = kb->powered;
	connected = kb->connected;
	mutex_unlock(&kb->state_lock);
	if (!powered)
		return;

	timeout = connected ? POGO_HB_TIMEOUT_MS : POGO_BOOT_TIMEOUT_MS;
	if (time_before(jiffies, READ_ONCE(kb->last_rx) + msecs_to_jiffies(timeout))) {
		queue_delayed_work(system_dfl_wq, &kb->hb_work,
				   msecs_to_jiffies(POGO_HB_POLL_MS));
		return;
	}

	dev_dbg(kb->dev, "heartbeat lost (%s)\n",
		connected ? "connected" : "booting");
	pogo_power_off(kb);

	/* re-arm: retry while the wake line still reports a keyboard */
	mutex_lock(&kb->state_lock);
	retry_ms = kb->retry_ms;
	kb->retry_ms = min(retry_ms * 2, POGO_RETRY_MAX_MS);
	mutex_unlock(&kb->state_lock);
	queue_delayed_work(system_dfl_wq, &kb->detect_work, msecs_to_jiffies(retry_ms));
}

static void pogo_plug_work(struct work_struct *work)
{
	struct pogo_kbd *kb = container_of(work, struct pogo_kbd, plug_work);
	bool attached;
	int ret;

	mutex_lock(&kb->state_lock);
	attached = kb->powered && kb->connected;
	mutex_unlock(&kb->state_lock);
	if (!attached)
		return;

	if (!kb->kbd) {
		ret = pogo_register_inputs(kb);
		if (ret) {
			dev_err(kb->dev, "failed to register input devices: %d\n",
				ret);
			return;
		}
		/*
		 * A disconnect may have raced the registration: power_off()
		 * could have run before kb->kbd was assigned and therefore
		 * could not unregister.  Re-check under state_lock and undo.
		 */
		mutex_lock(&kb->state_lock);
		if (!kb->powered) {
			mutex_unlock(&kb->state_lock);
			pogo_unregister_inputs(kb);
			return;
		}
		mutex_unlock(&kb->state_lock);
		dev_info(kb->dev, "keyboard attached: %s (brand %u, mac %pM)\n",
			 kb->kbd_name, kb->brand, kb->mac);
	}

	/*
	 * Report the host as awake: this is what moves the MCU from the
	 * repeated plug-in sync frames to regular heartbeats.  Then restore
	 * the host side state on the (possibly re-plugged) MCU.
	 */
	/* caihong era MCUs have no wake notification sub-command */
	if (kb->hw->features & POGO_FEAT_WAKE_NOTIFY) {
		ret = pogo_set_general(kb, OWB_GEN_SLEEP, 0);
		if (ret)
			dev_warn(kb->dev, "wake notify failed: %d\n", ret);
	}
	kb->hw->proto->set_leds(kb);
	if (kb->brightness)
		pogo_set_general(kb, OWB_GEN_BRIGHTNESS, kb->brightness);
}

/* ------------------------------------------------------------------------ */
/* keyboard backlight as a LED class device (picked up by UPower/GNOME)    */

static int pogo_backlight_set(struct led_classdev *cdev, enum led_brightness value)
{
	struct pogo_kbd *kb = container_of(cdev, struct pogo_kbd, backlight);

	kb->brightness = value;
	/* when detached just remember the level; plug_work restores it */
	if (!READ_ONCE(kb->connected))
		return 0;
	return pogo_set_general(kb, OWB_GEN_BRIGHTNESS, value);
}

static int pogo_register_backlight(struct pogo_kbd *kb)
{
	struct led_init_data init_data = {
		/* no colour: yields "pogo-keyboard::kbd_backlight" */
		.default_label = ":" LED_FUNCTION_KBD_BACKLIGHT,
		.devicename = "pogo-keyboard",
	};

	kb->backlight.max_brightness = POGO_BACKLIGHT_MAX;
	kb->backlight.brightness_set_blocking = pogo_backlight_set;
	kb->backlight.flags = LED_CORE_SUSPENDRESUME;

	return devm_led_classdev_register_ext(kb->dev, &kb->backlight, &init_data);
}

static void pogo_led_work(struct work_struct *work)
{
	struct pogo_kbd *kb = container_of(work, struct pogo_kbd, led_work);

	if (READ_ONCE(kb->connected))
		kb->hw->proto->set_leds(kb);
}

static irqreturn_t pogo_plug_isr(int irq, void *data)
{
	struct pogo_kbd *kb = data;

	mod_delayed_work(system_dfl_wq, &kb->detect_work,
			 msecs_to_jiffies(POGO_PLUG_DEBOUNCE_MS));
	return IRQ_HANDLED;
}

static irqreturn_t pogo_wake_isr(int irq, void *data)
{
	struct pogo_kbd *kb = data;

	/* the wire carries UART traffic once powered; stay quiet until then */
	spin_lock(&kb->wake_lock);
	if (kb->wake_irq_enabled) {
		kb->wake_irq_enabled = false;
		disable_irq_nosync(irq);
	}
	spin_unlock(&kb->wake_lock);
	mod_delayed_work(system_dfl_wq, &kb->detect_work,
			 msecs_to_jiffies(POGO_DETECT_DEBOUNCE_MS));
	return IRQ_HANDLED;
}

/* ------------------------------------------------------------------------ */
/* sysfs: keyboard battery and link state                                   */

static ssize_t battery_level_show(struct device *dev,
				  struct device_attribute *attr, char *buf)
{
	struct pogo_kbd *kb = dev_get_drvdata(dev);
	int level = READ_ONCE(kb->battery_level);

	if (!READ_ONCE(kb->connected))
		return -ENODEV;
	/* only keyboards with a battery push 0x0E status frames */
	if (level < 0)
		return -ENODATA;
	return sysfs_emit(buf, "%d\n", level);
}
static DEVICE_ATTR_RO(battery_level);

static ssize_t connected_show(struct device *dev,
			      struct device_attribute *attr, char *buf)
{
	struct pogo_kbd *kb = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", READ_ONCE(kb->connected));
}
static DEVICE_ATTR_RO(connected);

static struct attribute *pogo_attrs[] = {
	&dev_attr_battery_level.attr,
	&dev_attr_connected.attr,
	NULL
};
ATTRIBUTE_GROUPS(pogo);

/* ------------------------------------------------------------------------ */
/* probe / remove                                                           */

static int pogo_parse_dt(struct pogo_kbd *kb)
{
	struct device *dev = kb->dev;

	kb->power_gpio = devm_gpiod_get(dev, "power", GPIOD_OUT_LOW);
	if (IS_ERR(kb->power_gpio))
		return dev_err_probe(dev, PTR_ERR(kb->power_gpio), "power gpio\n");

	kb->tx_en_gpio = devm_gpiod_get(dev, "tx-enable", GPIOD_OUT_LOW);
	if (IS_ERR(kb->tx_en_gpio))
		return dev_err_probe(dev, PTR_ERR(kb->tx_en_gpio),
				     "tx-enable gpio\n");

	kb->wake_gpio = devm_gpiod_get(dev, "wake", GPIOD_IN);
	if (IS_ERR(kb->wake_gpio))
		return dev_err_probe(dev, PTR_ERR(kb->wake_gpio), "wake gpio\n");

	kb->wake_irq = gpiod_to_irq(kb->wake_gpio);
	if (kb->wake_irq < 0)
		return dev_err_probe(dev, kb->wake_irq, "wake irq\n");

	kb->plug_gpio = devm_gpiod_get_optional(dev, "plug", GPIOD_IN);
	if (IS_ERR(kb->plug_gpio))
		return dev_err_probe(dev, PTR_ERR(kb->plug_gpio), "plug gpio\n");
	if (!kb->plug_gpio)
		return 0;

	kb->plug_irq = gpiod_to_irq(kb->plug_gpio);
	if (kb->plug_irq < 0)
		return dev_err_probe(dev, kb->plug_irq, "plug irq\n");

	/* The RX pin leaves the UART while there is no keyboard to listen to */
	kb->pinctrl = devm_pinctrl_get(dev);
	if (IS_ERR(kb->pinctrl))
		return dev_err_probe(dev, PTR_ERR(kb->pinctrl), "pinctrl\n");
	kb->pins_attached = pinctrl_lookup_state(kb->pinctrl, PINCTRL_STATE_DEFAULT);
	if (IS_ERR(kb->pins_attached))
		return dev_err_probe(dev, PTR_ERR(kb->pins_attached), "default pins\n");
	kb->pins_detached = pinctrl_lookup_state(kb->pinctrl, "detached");
	if (IS_ERR(kb->pins_detached))
		return dev_err_probe(dev, PTR_ERR(kb->pins_detached), "detached pins\n");

	return pinctrl_select_state(kb->pinctrl, kb->pins_detached);
}

static int pogo_register_switch(struct pogo_kbd *kb)
{
	struct input_dev *sw;
	int ret;

	sw = devm_input_allocate_device(kb->dev);
	if (!sw)
		return -ENOMEM;

	sw->name = "Pogo Keyboard Mode Switch";
	sw->phys = "pogo/input2";
	sw->id.bustype = BUS_HOST;
	sw->id.vendor = kb->hw->vendor;
	sw->id.product = kb->hw->product;
	sw->id.version = 0x0010;
	input_set_capability(sw, EV_SW, SW_TABLET_MODE);

	ret = input_register_device(sw);
	if (ret)
		return ret;

	/* a tablet until a keyboard shows up */
	kb->sw = sw;
	pogo_report_tablet_mode(kb, true);
	return 0;
}

static int pogo_probe(struct serdev_device *serdev)
{
	struct device *dev = &serdev->dev;
	struct pogo_kbd *kb;
	int ret;

	kb = devm_kzalloc(dev, sizeof(*kb), GFP_KERNEL);
	if (!kb)
		return -ENOMEM;

	kb->serdev = serdev;
	kb->dev = dev;
	kb->hw = device_get_match_data(dev);
	kb->battery_level = -1;
	kb->retry_ms = POGO_RETRY_MIN_MS;
	mutex_init(&kb->io_lock);
	mutex_init(&kb->input_lock);
	mutex_init(&kb->state_lock);
	spin_lock_init(&kb->xfer_lock);
	spin_lock_init(&kb->wake_lock);
	init_completion(&kb->echo_done);
	init_completion(&kb->resp_done);
	INIT_DELAYED_WORK(&kb->detect_work, pogo_detect_work);
	INIT_DELAYED_WORK(&kb->hb_work, pogo_hb_work);
	INIT_WORK(&kb->plug_work, pogo_plug_work);
	INIT_WORK(&kb->led_work, pogo_led_work);
	serdev_device_set_drvdata(serdev, kb);

	ret = pogo_parse_dt(kb);
	if (ret)
		return ret;

	if (kb->hw->features & POGO_FEAT_TABLET_SWITCH) {
		ret = pogo_register_switch(kb);
		if (ret)
			return dev_err_probe(dev, ret, "failed to register switch\n");
	}

	serdev_device_set_client_ops(serdev, &pogo_serdev_ops);
	ret = devm_serdev_device_open(dev, serdev);
	if (ret)
		return dev_err_probe(dev, ret, "failed to open serdev\n");

	ret = serdev_device_set_baudrate(serdev, POGO_BAUD);
	if (ret != POGO_BAUD)
		dev_warn(dev, "baudrate set to %d instead of %d\n", ret, POGO_BAUD);
	serdev_device_set_flow_control(serdev, false);
	ret = serdev_device_set_parity(serdev, SERDEV_PARITY_NONE);
	if (ret) {
		ret = dev_err_probe(dev, ret, "failed to set parity\n");
		goto err_shutdown;
	}

	if (kb->hw->features & POGO_FEAT_BACKLIGHT) {
		ret = pogo_register_backlight(kb);
		if (ret) {
			ret = dev_err_probe(dev, ret, "failed to register backlight\n");
			goto err_shutdown;
		}
	}

	ret = devm_request_irq(dev, kb->wake_irq, pogo_wake_isr,
			       (gpiod_is_active_low(kb->wake_gpio) ?
				IRQF_TRIGGER_FALLING : IRQF_TRIGGER_RISING) |
			       IRQF_NO_AUTOEN, dev_name(dev), kb);
	if (ret) {
		ret = dev_err_probe(dev, ret, "failed to request wake irq\n");
		goto err_shutdown;
	}

	if (kb->plug_gpio) {
		ret = devm_request_irq(dev, kb->plug_irq, pogo_plug_isr,
				       IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
				       dev_name(dev), kb);
		if (ret) {
			ret = dev_err_probe(dev, ret, "failed to request plug irq\n");
			goto err_shutdown;
		}
	}

	if (device_property_read_bool(dev, "wakeup-source")) {
		ret = devm_device_init_wakeup(dev);
		if (ret) {
			ret = dev_err_probe(dev, ret, "failed to init wakeup\n");
			goto err_shutdown;
		}
	}

	/* evaluate the current attach state; enables the irq when idle */
	queue_delayed_work(system_dfl_wq, &kb->detect_work,
			   msecs_to_jiffies(POGO_DETECT_DEBOUNCE_MS));

	dev_dbg(dev, "pogo keyboard link ready (wake irq %d)\n", kb->wake_irq);
	return 0;

err_shutdown:
	/*
	 * The serdev stays open until devres cleanup runs after probe
	 * fails, and the RX path can already have queued work: tear it
	 * down here instead of relying on remove(), which is not called
	 * for a failed probe.
	 */
	WRITE_ONCE(kb->quitting, true);
	disable_delayed_work_sync(&kb->detect_work);
	disable_delayed_work_sync(&kb->hb_work);
	disable_work_sync(&kb->plug_work);
	disable_work_sync(&kb->led_work);
	return ret;
}

static void pogo_remove(struct serdev_device *serdev)
{
	struct pogo_kbd *kb = serdev_device_get_drvdata(serdev);

	/*
	 * Stop the world first: a disabled work stays off the queue, however
	 * late the RX path, the wake ISR or another work tries to queue it.
	 */
	WRITE_ONCE(kb->quitting, true);
	pogo_wake_irq_enable(kb, false);
	disable_delayed_work_sync(&kb->detect_work);
	disable_delayed_work_sync(&kb->hb_work);
	disable_work_sync(&kb->plug_work);

	/* unregisters the input devices, the last possible led_work queuer */
	pogo_power_off(kb);

	/* flush a led_work queued before the inputs went away */
	disable_work_sync(&kb->led_work);
}

/*
 * The wire stays quiet while the MCU sleeps, so a key press or a keyboard being
 * attached shows up as an edge on it. An MCU without the wake notification keeps
 * sending heartbeats, which would wake the system right away, so its wake line
 * is left off, as for one that did not take the notification. With a plug GPIO,
 * that is what tells about a keyboard being attached, and the wire floats while
 * there is no keyboard.
 */
static int pogo_suspend(struct device *dev)
{
	struct pogo_kbd *kb = dev_get_drvdata(dev);
	bool notify = kb->hw->features & POGO_FEAT_WAKE_NOTIFY;
	bool arm_wake = notify && !kb->plug_gpio;
	bool powered, connected;

	/*
	 * Nothing may change from here on, however late an edge or a frame comes:
	 * resume looks at everything again.
	 */
	disable_delayed_work_sync(&kb->detect_work);
	disable_delayed_work_sync(&kb->hb_work);
	disable_work_sync(&kb->plug_work);
	disable_work_sync(&kb->led_work);

	mutex_lock(&kb->state_lock);
	powered = kb->powered;
	connected = kb->connected;
	mutex_unlock(&kb->state_lock);

	/* a keyboard still coming up cannot be told, so it goes off until resume */
	if (powered && !connected)
		pogo_power_off(kb);

	if (connected && notify) {
		int ret = pogo_set_general(kb, OWB_GEN_SLEEP, 1);

		if (ret)
			dev_warn(dev, "sleep notify failed: %d\n", ret);
		arm_wake = !ret;
	}

	/* the input core lets go of the keys, not of the slots or of old_keys */
	mutex_lock(&kb->input_lock);
	pogo_release_all(kb);
	mutex_unlock(&kb->input_lock);

	if (!device_may_wakeup(dev))
		return 0;

	if (kb->plug_gpio)
		enable_irq_wake(kb->plug_irq);
	if (arm_wake) {
		pogo_wake_irq_enable(kb, true);
		enable_irq_wake(kb->wake_irq);
		kb->wake_armed = true;
	}
	return 0;
}

static int pogo_resume(struct device *dev)
{
	struct pogo_kbd *kb = dev_get_drvdata(dev);
	bool powered;

	if (kb->wake_armed) {
		disable_irq_wake(kb->wake_irq);
		kb->wake_armed = false;
	}
	if (kb->plug_gpio && device_may_wakeup(dev))
		disable_irq_wake(kb->plug_irq);

	enable_delayed_work(&kb->detect_work);
	enable_delayed_work(&kb->hb_work);
	enable_work(&kb->plug_work);
	enable_work(&kb->led_work);

	mutex_lock(&kb->state_lock);
	powered = kb->powered;
	mutex_unlock(&kb->state_lock);

	if (kb->plug_gpio || !powered)
		queue_delayed_work(system_dfl_wq, &kb->detect_work,
				   msecs_to_jiffies(POGO_DETECT_DEBOUNCE_MS));
	if (!powered)
		return 0;

	pogo_wake_irq_enable(kb, false);
	WRITE_ONCE(kb->last_rx, jiffies);
	if (READ_ONCE(kb->connected))
		schedule_work(&kb->plug_work);
	if (!kb->plug_gpio)
		queue_delayed_work(system_dfl_wq, &kb->hb_work, msecs_to_jiffies(POGO_HB_POLL_MS));
	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(pogo_pm_ops, pogo_suspend, pogo_resume);

static const struct of_device_id pogo_of_match[] = {
	{ .compatible = "oneplus,caihong-pogo-keyboard", .data = &pogo_caihong_hw },
	{ .compatible = "oneplus,erhai-pogo-keyboard", .data = &pogo_erhai_hw },
	{ .compatible = "oneplus,iceland-pogo-keyboard", .data = &pogo_iceland_hw },
	{ .compatible = "lenovo,tb375fc-pogo-keyboard", .data = &pogo_tb375fc_hw },
	{ }
};
MODULE_DEVICE_TABLE(of, pogo_of_match);

static struct serdev_device_driver pogo_driver = {
	.probe = pogo_probe,
	.remove = pogo_remove,
	.driver = {
		.name = "oneplus-pogo-kbd",
		.of_match_table = pogo_of_match,
		.dev_groups = pogo_groups,
		.pm = pm_sleep_ptr(&pogo_pm_ops),
	},
};
module_serdev_device_driver(pogo_driver);

MODULE_DESCRIPTION("OnePlus, OPPO and Lenovo tablet pogo-pin keyboard driver");
MODULE_LICENSE("GPL");
