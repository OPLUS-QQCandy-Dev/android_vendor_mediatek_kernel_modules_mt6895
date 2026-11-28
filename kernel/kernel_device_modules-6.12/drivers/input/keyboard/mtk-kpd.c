// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2019 MediaTek Inc.
 * Author Terry Chang <terry.chang@mediatek.com>
 */
#include <linux/clk.h>
#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/ioctl.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_gpio.h>
#include <linux/of_irq.h>
#include <linux/pinctrl/consumer.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeup.h>
#include <linux/regmap.h>
#include <linux/workqueue.h>

#define KPD_NAME	"mtk-kpd"

#define KP_STA			(0x0000)
#define KP_MEM1			(0x0004)
#define KP_MEM2			(0x0008)
#define KP_MEM3			(0x000c)
#define KP_MEM4			(0x0010)
#define KP_MEM5			(0x0014)
#define KP_DEBOUNCE		(0x0018)
#define KP_SEL			(0X0020)
#define KP_EN			(0x0024)

#define KPD_DEBOUNCE_MASK	((1U << 14) - 1)
#define KPD_DOUBLE_KEY_MASK	(1U << 0)

#define KPD_NUM_MEMS	5
#define KPD_MEM5_BITS	8
#define KPD_NUM_KEYS	72	/* 4 * 16 + KPD_MEM5_BITS */

struct mtk_keypad {
	struct input_dev *input_dev;
	struct wakeup_source *suspend_lock;
	struct tasklet_struct tasklet;
	struct clk *clk;
	void __iomem *base;
	unsigned int irqnr;
	bool irq_wake_enabled;
	int volume_down_gpio;
	int volume_down_irq;
	u32 volume_down_debounce_us;
	bool volume_down_enabled;
	bool volume_down_irq_wake;
	struct delayed_work volume_down_work;
	u32 key_debounce;
	u32 use_extend_type;
	u32 hw_map_num;
	u32 hw_init_map[KPD_NUM_KEYS];
	u16 keymap_state[KPD_NUM_MEMS];
};

static struct platform_device *ktf_pdev;
static struct mtk_keypad *ktf_keypad;
static void kpd_get_keymap_state(void __iomem *kp_base, u16 state[])
{
	state[0] = readw(kp_base + KP_MEM1);
	state[1] = readw(kp_base + KP_MEM2);
	state[2] = readw(kp_base + KP_MEM3);
	state[3] = readw(kp_base + KP_MEM4);
	state[4] = readw(kp_base + KP_MEM5);
}

static void kpd_double_key_enable(void __iomem *kp_base, int en)
{
	u16 tmp;

	tmp = *(u16 *)KP_SEL;
	if (en)
		writew((u16)(tmp | KPD_DOUBLE_KEY_MASK), kp_base + KP_SEL);
	else
		writew((u16)(tmp & ~KPD_DOUBLE_KEY_MASK), kp_base + KP_SEL);
}

static void enable_kpd(void __iomem *kp_base, int en)
{
	writew((u16)(en), kp_base + KP_EN);
}

static void kpd_keymap_handler(unsigned long data)
{
	int i, j;
	int pressed;
	u16 new_state[KPD_NUM_MEMS], change, mask;
	u16 hw_keycode, keycode;
	struct mtk_keypad *keypad = (struct mtk_keypad *)data;

	kpd_get_keymap_state(keypad->base, new_state);

	__pm_wakeup_event(keypad->suspend_lock, 500);

	for (i = 0; i < KPD_NUM_MEMS; i++) {
		change = new_state[i] ^ keypad->keymap_state[i];
		if (!change)
			continue;

		for (j = 0; j < 16U; j++) {
			mask = (u16) 1 << j;
			if (!(change & mask))
				continue;

			hw_keycode = (i << 4) + j;

			if (hw_keycode >= KPD_NUM_KEYS)
				continue;

			/* bit is 1: not pressed, 0: pressed */
			pressed = (new_state[i] & mask) == 0U;
			pr_notice("(%s) HW keycode = %d\n",
				(pressed) ? "pressed" : "released",
					hw_keycode);

			keycode = keypad->hw_init_map[hw_keycode];
			if (!keycode)
				continue;
			input_report_key(keypad->input_dev, keycode, pressed);
			input_sync(keypad->input_dev);
			pr_notice("report Linux keycode = %d\n", keycode);
		}
	}

	memcpy(keypad->keymap_state, new_state, sizeof(new_state));
	enable_irq(keypad->irqnr);
}

static irqreturn_t kpd_irq_handler(int irq, void *dev_id)
{
	/* use _nosync to avoid deadlock */
	struct mtk_keypad *keypad = dev_id;

	disable_irq_nosync(keypad->irqnr);
	tasklet_schedule(&keypad->tasklet);
	return IRQ_HANDLED;
}

/* Older Oplus boards route volume-down through GPIO EINT, not KP_MEM. */
static void kpd_volume_down_work(struct work_struct *work)
{
	struct mtk_keypad *keypad = container_of(to_delayed_work(work),
				struct mtk_keypad, volume_down_work);
	int value = gpio_get_value_cansleep(keypad->volume_down_gpio);

	if (value < 0)
		return;

	input_report_key(keypad->input_dev, KEY_VOLUMEDOWN, !value);
	input_sync(keypad->input_dev);
}

static irqreturn_t kpd_volume_down_irq(int irq, void *data)
{
	struct mtk_keypad *keypad = data;

	__pm_wakeup_event(keypad->suspend_lock, 500);
	mod_delayed_work(system_wq, &keypad->volume_down_work,
			 usecs_to_jiffies(keypad->volume_down_debounce_us));
	return IRQ_HANDLED;
}

static int kpd_volume_down_prepare(struct platform_device *pdev,
				   struct mtk_keypad *keypad)
{
	struct device *dev = &pdev->dev;
	struct device_node *node;
	struct pinctrl *pinctrl;
	struct pinctrl_state *state;
	int ret;

	if (!of_find_property(dev->of_node, "keypad,volume-down", NULL))
		return 0;

	keypad->volume_down_gpio = of_get_named_gpio(dev->of_node,
						   "keypad,volume-down", 0);
	if (keypad->volume_down_gpio < 0)
		return dev_err_probe(dev, keypad->volume_down_gpio,
				     "cannot get volume-down GPIO\n");

	ret = devm_gpio_request_one(dev, keypad->volume_down_gpio, GPIOF_IN,
				    "kpd-volume-down");
	if (ret)
		return dev_err_probe(dev, ret, "cannot request volume-down GPIO\n");

	pinctrl = devm_pinctrl_get(dev);
	if (IS_ERR(pinctrl))
		return dev_err_probe(dev, PTR_ERR(pinctrl), "cannot get key pinctrl\n");
	state = pinctrl_lookup_state(pinctrl, "volume_down_as_int");
	if (IS_ERR(state))
		return dev_err_probe(dev, PTR_ERR(state), "cannot get volume-down state\n");
	ret = pinctrl_select_state(pinctrl, state);
	if (ret)
		return dev_err_probe(dev, ret, "cannot select volume-down state\n");

	keypad->volume_down_irq = gpio_to_irq(keypad->volume_down_gpio);
	if (keypad->volume_down_irq < 0)
		return dev_err_probe(dev, keypad->volume_down_irq,
				     "cannot get volume-down IRQ\n");

	keypad->volume_down_debounce_us = 32000;
	node = of_find_compatible_node(NULL, NULL, "mediatek, VOLUME_DOWN-eint");
	if (node && of_device_is_available(node))
		of_property_read_u32(node, "debounce", &keypad->volume_down_debounce_us);
	of_node_put(node);

	INIT_DELAYED_WORK(&keypad->volume_down_work, kpd_volume_down_work);
	input_set_capability(keypad->input_dev, EV_KEY, KEY_VOLUMEDOWN);
	keypad->volume_down_enabled = true;
	return 0;
}

static int kpd_volume_down_start(struct mtk_keypad *keypad)
{
	int ret;

	if (!keypad->volume_down_enabled)
		return 0;

	ret = request_irq(keypad->volume_down_irq, kpd_volume_down_irq,
			  IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
			  "kpd-volume-down", keypad);
	if (ret)
		return ret;

	ret = enable_irq_wake(keypad->volume_down_irq);
	keypad->volume_down_irq_wake = !ret;
	/* Sample a key already held when the module is loaded. */
	mod_delayed_work(system_wq, &keypad->volume_down_work, 0);
	return 0;
}

static void kpd_volume_down_stop(struct mtk_keypad *keypad)
{
	if (!keypad->volume_down_enabled)
		return;

	if (keypad->volume_down_irq_wake)
		disable_irq_wake(keypad->volume_down_irq);
	free_irq(keypad->volume_down_irq, keypad);
	cancel_delayed_work_sync(&keypad->volume_down_work);
}

static int kpd_get_dts_info(struct mtk_keypad *keypad,
				struct device_node *node)
{
	int ret;

	ret = of_property_read_u32(node, "mediatek,key-debounce-ms",
		&keypad->key_debounce);
	if (ret) {
		pr_notice("read mediatek,key-debounce-ms error.\n");
		return ret;
	}

	ret = of_property_read_u32(node, "mediatek, use-extend-type",
		&keypad->use_extend_type);
	if (ret) {
		pr_notice("read mediatek,use-extend-type error.\n");
		keypad->use_extend_type = 0;
	}

	ret = of_property_read_u32(node, "mediatek,hw-map-num",
		&keypad->hw_map_num);
	if (ret) {
		pr_notice("read mediatek,hw-map-num error.\n");
		return ret;
	}

	if (keypad->hw_map_num > KPD_NUM_KEYS) {
		pr_notice("hw-map-num error, it cannot bigger than %d.\n",
			KPD_NUM_KEYS);
		return -EINVAL;
	}

	ret = of_property_read_u32_array(node, "mediatek,hw-init-map",
		keypad->hw_init_map, keypad->hw_map_num);

	if (ret) {
		pr_notice("hw-init-map was not defined in dts.\n");
		return ret;
	}

	pr_notice("deb= %d\n", keypad->key_debounce);

	return 0;
}

static int kpd_pdrv_probe(struct platform_device *pdev)
{
	struct mtk_keypad *keypad;
	struct resource *res;
	int i;
	int ret;
	ktf_pdev = pdev;

	keypad = devm_kzalloc(&pdev->dev, sizeof(*keypad), GFP_KERNEL);
	if (!keypad)
		return -ENOMEM;

	keypad->clk = devm_clk_get(&pdev->dev, "kpd");
	if (IS_ERR(keypad->clk))
		return PTR_ERR(keypad->clk);

	ret = clk_prepare_enable(keypad->clk);
	if (ret) {
		pr_notice("cannot prepare/enable keypad clock\n");
		return ret;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		ret = -ENODEV;
		goto err_unprepare_clk;
	}

	keypad->base = devm_ioremap(&pdev->dev, res->start,
			resource_size(res));
	if (!keypad->base) {
		pr_notice("KP iomap failed\n");
		ret = -EBUSY;
		goto err_unprepare_clk;
	}

	keypad->irqnr = irq_of_parse_and_map(pdev->dev.of_node, 0);
	if (!keypad->irqnr) {
		pr_notice("KP get irqnr failed\n");
		ret = -ENODEV;
		goto err_unprepare_clk;
	}

	ret = kpd_get_dts_info(keypad, pdev->dev.of_node);
	if (ret) {
		pr_notice("get dts info failed.\n");
		goto err_unprepare_clk;
	}

	memset(keypad->keymap_state, 0xff, sizeof(keypad->keymap_state));

	keypad->input_dev = devm_input_allocate_device(&pdev->dev);
	if (!keypad->input_dev) {
		pr_notice("input allocate device fail.\n");
		ret = -ENOMEM;
		goto err_unprepare_clk;
	}

	keypad->input_dev->name = KPD_NAME;
	keypad->input_dev->id.bustype = BUS_HOST;
	keypad->input_dev->dev.parent = &pdev->dev;

	__set_bit(EV_KEY, keypad->input_dev->evbit);

	if (!keypad->use_extend_type) {
		for (i = 17; i < KPD_NUM_KEYS; i += 9)
			keypad->hw_init_map[i] = 0;
	}

	for (i = 0; i < KPD_NUM_KEYS; i++) {
		if (keypad->hw_init_map[i])
			__set_bit(keypad->hw_init_map[i],
				keypad->input_dev->keybit);
	}

	if (keypad->use_extend_type)
		kpd_double_key_enable(keypad->base, 1);

	ret = kpd_volume_down_prepare(pdev, keypad);
	if (ret)
		goto err_unprepare_clk;

	ret = input_register_device(keypad->input_dev);
	if (ret) {
		pr_notice("register input device failed (%d)\n", ret);
		goto err_unprepare_clk;
	}

	input_set_drvdata(keypad->input_dev, keypad);

	keypad->suspend_lock = wakeup_source_register(NULL, "kpd wakelock");
	if (!keypad->suspend_lock) {
		pr_notice("wakeup source init failed.\n");
		ret = -ENOMEM;
		goto err_unregister_device;
	}

	tasklet_init(&keypad->tasklet, kpd_keymap_handler,
					(unsigned long)keypad);

	writew((u16)(keypad->key_debounce & KPD_DEBOUNCE_MASK),
			keypad->base + KP_DEBOUNCE);

	ret = kpd_volume_down_start(keypad);
	if (ret)
		goto err_irq;

	/* register IRQ */
	ktf_keypad = keypad;
	ret = request_irq(keypad->irqnr, kpd_irq_handler, IRQF_TRIGGER_NONE,
			KPD_NAME, keypad);
	if (ret) {
		pr_notice("register IRQ failed (%d)\n", ret);
		goto err_volume_down;
	}

	ret = enable_irq_wake(keypad->irqnr);
	keypad->irq_wake_enabled = !ret;
	if (ret < 0)
		pr_notice("irq %d enable irq wake fail\n", keypad->irqnr);

	platform_set_drvdata(pdev, keypad);
	enable_kpd(keypad->base, 1);

	return 0;

err_volume_down:
	kpd_volume_down_stop(keypad);
err_irq:
	tasklet_kill(&keypad->tasklet);
	wakeup_source_unregister(keypad->suspend_lock);

err_unregister_device:
	input_unregister_device(keypad->input_dev);

err_unprepare_clk:
	clk_disable_unprepare(keypad->clk);

	return ret;
}

static void kpd_pdrv_remove(struct platform_device *pdev)
{
	struct mtk_keypad *keypad = platform_get_drvdata(pdev);

	enable_kpd(keypad->base, 0);
	if (keypad->irq_wake_enabled)
		disable_irq_wake(keypad->irqnr);
	disable_irq(keypad->irqnr);
	tasklet_kill(&keypad->tasklet);
	free_irq(keypad->irqnr, keypad);
	kpd_volume_down_stop(keypad);
	wakeup_source_unregister(keypad->suspend_lock);
	input_unregister_device(keypad->input_dev);
	clk_disable_unprepare(keypad->clk);
}

static int kpd_pdrv_suspend(struct platform_device *pdev, pm_message_t state)
{
	return 0;
}

static int kpd_pdrv_resume(struct platform_device *pdev)
{
	return 0;
}

static const struct of_device_id kpd_of_match[] = {
	{.compatible = "mediatek,mt6779-keypad"},
	{.compatible = "mediatek,kp"},
	{}
};

static struct platform_driver kpd_pdrv = {
	.probe = kpd_pdrv_probe,
	.remove = kpd_pdrv_remove,
	.suspend = kpd_pdrv_suspend,
	.resume = kpd_pdrv_resume,
	.driver = {
		   .name = KPD_NAME,
		   .of_match_table = kpd_of_match,
	},
};
module_platform_driver(kpd_pdrv);

int ktf_mtk_kpd_test(char *str)
{
	int ret = 0;
	int irq = 0;
	pm_message_t ktf_state;

	if (!str)
		return -EINVAL;
	if (!ktf_pdev)
		return -ENODEV;
	if (!ktf_keypad)
		return -ENODEV;
	if (!strncmp(str, "suspend", 7)) {
		ktf_state.event = 0;
		kpd_pdrv_suspend(ktf_pdev, ktf_state);
		ret = kpd_pdrv_resume(ktf_pdev);
	} else if (!strncmp(str, "probe", 5)) {
		ret = kpd_pdrv_probe(ktf_pdev);
	} else if (!strncmp(str, "handler", 7)) {
		ret = kpd_irq_handler(irq, ktf_keypad);
	} else {
		pr_info("%s is fail", __func__);
		ret = -ENODEV;
	}
	return ret;
}
EXPORT_SYMBOL(ktf_mtk_kpd_test);
MODULE_AUTHOR("Mediatek Corporation");
MODULE_DESCRIPTION("MTK Keypad (KPD) Driver");
MODULE_LICENSE("GPL");
