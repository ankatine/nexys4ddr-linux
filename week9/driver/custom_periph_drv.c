// SPDX-License-Identifier: GPL-2.0
/*
 * custom_periph_drv.c - Linux platform driver for the CustomPeriph block
 *                       (32-bit counter, 16 LEDs, 16 switches) on the
 *                       Nexys 4 DDR running Linux-on-LiteX.
 *
 * The register address comes from the device tree node:
 *     custom_periph@f0000800 {
 *         compatible = "nexys4ddr,custom-periph";
 *         reg = <0xf0000800 0x10>;
 *     };
 *
 * User interface: /dev/custom_periph
 *   echo 0xA5A5 > /dev/custom_periph   -> set LEDs
 *   cat /dev/custom_periph             -> "leds=0x.... switches=0x.... counter=N"
 *   ioctl(): see custom_periph.h
 */

#include <linux/fs.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/uaccess.h>

#include "custom_periph.h"

/* Register offsets (REGISTERS.md) */
#define CP_REG_CTRL		0x00	/* RW: bit0 enable, bit1 clear (pulse) */
#define CP_REG_COUNTER		0x04	/* RO: 32-bit cycle counter */
#define CP_REG_LEDS		0x08	/* RW: 16 bits */
#define CP_REG_SWITCHES		0x0C	/* RO: 16 bits */

#define CP_CTRL_ENABLE		BIT(0)
#define CP_CTRL_CLEAR		BIT(1)
#define CP_LEDS_MASK		0xFFFF
#define CP_SWITCHES_MASK	0xFFFF

/* Everything the driver needs to remember about one device. */
struct cp_dev {
	void __iomem *regs;		/* mapped registers (from ioremap) */
	struct miscdevice misc;		/* /dev/custom_periph */
	struct mutex lock;		/* one register access sequence at a time */
	bool running;			/* counter enable state we last set */
	struct device *dev;
};

/* ---------------------------------------------------------------------- */
/* Register helpers                                                         */
/* ---------------------------------------------------------------------- */

static u32 cp_read(struct cp_dev *cp, unsigned int off)
{
	return readl(cp->regs + off);
}

static void cp_write(struct cp_dev *cp, unsigned int off, u32 val)
{
	writel(val, cp->regs + off);
}

/* ---------------------------------------------------------------------- */
/* File operations                                                          */
/* ---------------------------------------------------------------------- */

/*
 * open: misc_register() stored a pointer to our miscdevice in
 * file->private_data. container_of() turns that back into our cp_dev.
 */
static int cp_open(struct inode *inode, struct file *file)
{
	struct cp_dev *cp = container_of(file->private_data, struct cp_dev, misc);

	file->private_data = cp;
	return 0;
}

/* read: return one text line with the current state. */
static ssize_t cp_read_file(struct file *file, char __user *buf,
			    size_t count, loff_t *ppos)
{
	struct cp_dev *cp = file->private_data;
	char line[80];
	u32 leds, sw, cnt;
	int len;

	mutex_lock(&cp->lock);
	leds = cp_read(cp, CP_REG_LEDS) & CP_LEDS_MASK;
	sw   = cp_read(cp, CP_REG_SWITCHES) & CP_SWITCHES_MASK;
	cnt  = cp_read(cp, CP_REG_COUNTER);
	mutex_unlock(&cp->lock);

	len = scnprintf(line, sizeof(line),
			"leds=0x%04x switches=0x%04x counter=%u\n", leds, sw, cnt);

	/* Copies to user space and advances *ppos; returns 0 (EOF) next time. */
	return simple_read_from_buffer(buf, count, ppos, line, len);
}

/* write: text number (decimal or 0x hex) -> LEDs. */
static ssize_t cp_write_file(struct file *file, const char __user *buf,
			     size_t count, loff_t *ppos)
{
	struct cp_dev *cp = file->private_data;
	unsigned int val;
	int ret;

	/* Parses "0xA5A5\n", "42" ...; base 0 = auto-detect 0x / decimal. */
	ret = kstrtouint_from_user(buf, count, 0, &val);
	if (ret)
		return ret;			/* -EINVAL for non-numbers */
	if (val > CP_LEDS_MASK)
		return -EINVAL;			/* only 16 LEDs */

	mutex_lock(&cp->lock);
	cp_write(cp, CP_REG_LEDS, val);
	mutex_unlock(&cp->lock);

	return count;			/* we consumed everything */
}

/* ioctl: typed commands for C programs (custom_periph.h). */
static long cp_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct cp_dev *cp = file->private_data;
	u32 __user *uptr = (u32 __user *)arg;
	u32 val;
	long ret = 0;

	mutex_lock(&cp->lock);

	switch (cmd) {
	case CP_IOC_SET_LEDS:
		if (get_user(val, uptr)) {
			ret = -EFAULT;
			break;
		}
		if (val > CP_LEDS_MASK) {
			ret = -EINVAL;
			break;
		}
		cp_write(cp, CP_REG_LEDS, val);
		break;

	case CP_IOC_GET_LEDS:
		val = cp_read(cp, CP_REG_LEDS) & CP_LEDS_MASK;
		if (put_user(val, uptr))
			ret = -EFAULT;
		break;

	case CP_IOC_GET_SWITCHES:
		val = cp_read(cp, CP_REG_SWITCHES) & CP_SWITCHES_MASK;
		if (put_user(val, uptr))
			ret = -EFAULT;
		break;

	case CP_IOC_GET_COUNTER:
		val = cp_read(cp, CP_REG_COUNTER);
		if (put_user(val, uptr))
			ret = -EFAULT;
		break;

	case CP_IOC_COUNTER_START:
		cp->running = true;
		cp_write(cp, CP_REG_CTRL, CP_CTRL_ENABLE);
		break;

	case CP_IOC_COUNTER_STOP:
		cp->running = false;
		cp_write(cp, CP_REG_CTRL, 0);
		break;

	case CP_IOC_COUNTER_CLEAR:
		/* One write sets both bits: keep the enable bit as it was. */
		cp_write(cp, CP_REG_CTRL,
			 CP_CTRL_CLEAR | (cp->running ? CP_CTRL_ENABLE : 0));
		break;

	default:
		ret = -ENOTTY;		/* not one of our commands */
	}

	mutex_unlock(&cp->lock);
	return ret;
}

static const struct file_operations cp_fops = {
	.owner		= THIS_MODULE,	/* blocks rmmod while the file is open */
	.open		= cp_open,
	.read		= cp_read_file,
	.write		= cp_write_file,
	.unlocked_ioctl	= cp_ioctl,
};

/* ---------------------------------------------------------------------- */
/* probe / remove                                                           */
/* ---------------------------------------------------------------------- */

/* Called by Linux when it finds a device tree node matching cp_of_match. */
static int cp_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct resource *res;
	struct cp_dev *cp;
	int ret;

	/* Driver data; freed automatically when the device goes away. */
	cp = devm_kzalloc(dev, sizeof(*cp), GFP_KERNEL);
	if (!cp)
		return -ENOMEM;
	cp->dev = dev;
	mutex_init(&cp->lock);

	/* 1. Address + size from the device tree "reg" property. */
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		dev_err(dev, "no reg property in device tree\n");
		return -ENODEV;
	}

	/* 2. ioremap: physical address -> kernel pointer (auto-unmapped). */
	cp->regs = devm_ioremap(dev, res->start, resource_size(res));
	if (!cp->regs) {
		dev_err(dev, "ioremap of %pR failed\n", res);
		return -ENOMEM;
	}

	/* Remember whether the counter is currently enabled. */
	cp->running = cp_read(cp, CP_REG_CTRL) & CP_CTRL_ENABLE;

	/* 3. Create /dev/custom_periph. */
	cp->misc.minor  = MISC_DYNAMIC_MINOR;
	cp->misc.name   = "custom_periph";
	cp->misc.fops   = &cp_fops;
	cp->misc.parent = dev;
	ret = misc_register(&cp->misc);
	if (ret) {
		dev_err(dev, "misc_register failed: %d\n", ret);
		return ret;
	}

	platform_set_drvdata(pdev, cp);

	dev_info(dev, "mapped %pR, counter=%u switches=0x%04x, /dev/%s ready\n",
		 res, cp_read(cp, CP_REG_COUNTER),
		 cp_read(cp, CP_REG_SWITCHES) & CP_SWITCHES_MASK, cp->misc.name);
	return 0;
}

/* Called on rmmod or unbind: undo what probe did (devm_ undoes the rest). */
static void cp_remove(struct platform_device *pdev)
{
	struct cp_dev *cp = platform_get_drvdata(pdev);

	misc_deregister(&cp->misc);
	dev_info(&pdev->dev, "removed\n");
}

/* Which device tree nodes this driver handles. */
static const struct of_device_id cp_of_match[] = {
	{ .compatible = "nexys4ddr,custom-periph" },
	{ /* end of list */ }
};
MODULE_DEVICE_TABLE(of, cp_of_match);

static struct platform_driver cp_driver = {
	.probe	= cp_probe,
	.remove	= cp_remove,
	.driver	= {
		.name		= "custom_periph",
		.of_match_table	= cp_of_match,
	},
};

/* Generates module init/exit that (un)register cp_driver. */
module_platform_driver(cp_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kaan Cetin");
MODULE_DESCRIPTION("CustomPeriph (counter, LEDs, switches) platform driver for Linux-on-LiteX");
