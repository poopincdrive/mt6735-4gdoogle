// SPDX-License-Identifier: GPL-2.0
/*
 * Boot-time DTBO loader.
 *
 * The mainline kernel has the device-tree overlay core (CONFIG_OF_OVERLAY),
 * but it does not have a generic "read a DTBO from a partition" policy.
 * This driver supplies a small policy for this board:
 *
 *   - by default look for a GPT partition named "dtbo" on the eMMC;
 *   - or use dtbo_part=/dev/mmcblk0pN / dtbo_part=mmcblk0pN
 *     to read a raw block device.
 *
 * The overlay is applied at late_initcall_sync(), because the eMMC block device
 * must exist before the DTBO can be read.  This is useful for adding nodes
 * or changing properties that are consumed by drivers which have not probed
 * yet, but it is NOT a replacement for applying an overlay in the bootloader
 * before the kernel starts: devices such as MMC/UART that have already
 * probed will not be re-probed just because their DT status changed.
 */

#include <linux/blkdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/libfdt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/unaligned.h>
#include <linux/vmalloc.h>

#define DTBO_MAX_SIZE		(4U * 1024U * 1024U)
#define DTBO_DISK_NAME		"mmcblk0"
#define GPT_ENTRY_NAME_SIZE	72
#define GPT_MAX_ENTRIES		128

static char dtbo_part[64] = "dtbo";
module_param_string(dtbo_part, dtbo_part, sizeof(dtbo_part), 0644);
MODULE_PARM_DESC(dtbo_part,
		 "DTBO GPT partition name, or /dev/mmcblk0pN path (default: dtbo)");

static struct file *dtbo_open_bdev(const char *name)
{
	struct device *dev;
	dev_t devt;

	dev = class_find_device_by_name(&block_class, name);
	if (!dev)
		return ERR_PTR(-ENODEV);

	devt = dev->devt;
	put_device(dev);

	return bdev_file_open_by_dev(devt, BLK_OPEN_READ, NULL, NULL);
}

static int dtbo_read_bdev(const char *name, loff_t off, void *buf, size_t len,
			  size_t *got)
{
	struct file *file;
	loff_t pos = off;
	ssize_t n;

	file = dtbo_open_bdev(name);
	if (IS_ERR(file))
		return PTR_ERR(file);

	n = kernel_read(file, buf, len, &pos);
	fput(file);
	if (n < 0)
		return n;

	*got = n;
	return 0;
}

static bool dtbo_gpt_name_is(const u8 *name, const char *want)
{
	size_t want_len = strlen(want);
	size_t i;

	for (i = 0; i < GPT_ENTRY_NAME_SIZE / 2; i++) {
		u16 c = get_unaligned_le16(name + i * 2);

		if (i >= want_len)
			return c == 0;
		if (c == 0 || c > 0x7f || c != (u8)want[i])
			return false;
	}

	return want_len == GPT_ENTRY_NAME_SIZE / 2;
}

static int dtbo_find_gpt_partition(const char *disk, const char *label,
				   u64 *start_lba, u64 *size_bytes)
{
	u8 hdr[512];
	u8 *entries = NULL;
	size_t got, entries_len;
	u32 hdr_size, num_entries, entry_size;
	u64 entries_lba;
	int ret = -ENOENT;
	u32 i;

	ret = dtbo_read_bdev(disk, 512, hdr, sizeof(hdr), &got);
	if (ret)
		return ret;
	if (got < 92 || memcmp(hdr, "EFI PART", 8))
		return -EINVAL;

	hdr_size = get_unaligned_le32(hdr + 12);
	entries_lba = get_unaligned_le64(hdr + 72);
	num_entries = get_unaligned_le32(hdr + 80);
	entry_size = get_unaligned_le32(hdr + 84);

	if (hdr_size < 92 || entry_size < 128 || !num_entries ||
	    num_entries > GPT_MAX_ENTRIES)
		return -EINVAL;

	entries_len = (size_t)num_entries * entry_size;
	entries = vzalloc(entries_len);
	if (!entries)
		return -ENOMEM;

	ret = dtbo_read_bdev(disk, entries_lba * 512, entries, entries_len, &got);
	if (ret)
		goto out;
	if (got < entries_len) {
		ret = -EIO;
		goto out;
	}

	ret = -ENOENT;
	for (i = 0; i < num_entries; i++) {
		u8 *entry = entries + i * entry_size;
		u64 first = get_unaligned_le64(entry + 32);
		u64 last = get_unaligned_le64(entry + 40);

		if (!first || last < first)
			continue;
		if (!dtbo_gpt_name_is(entry + 56, label))
			continue;

		*start_lba = first;
		*size_bytes = (last - first + 1) * 512;
		ret = 0;
		break;
	}

out:
	vfree(entries);
	return ret;
}

static int dtbo_apply_blob(void *blob, size_t len, const char *source)
{
	u32 total;
	int ovcs_id = 0;
	int ret;

	if (len < sizeof(struct fdt_header) || fdt_check_header(blob)) {
		pr_err("dtbo: %s is not a valid FDT\n", source);
		return -EINVAL;
	}

	total = fdt_totalsize(blob);
	if (total > len) {
		pr_err("dtbo: %s truncated (%u > %zu)\n", source, total, len);
		return -EINVAL;
	}

	ret = of_overlay_fdt_apply(blob, total, &ovcs_id, NULL);
	if (ret) {
		pr_err("dtbo: applying %s failed: %d\n", source, ret);
		return ret;
	}

	pr_info("dtbo: applied %u-byte overlay from %s (changeset %d)\n",
		total, source, ovcs_id);
	return 0;
}

static int dtbo_load_from_partition(void)
{
	char name[64];
	const char *label = dtbo_part;
	const char *disk = DTBO_DISK_NAME;
	u64 start_lba = 0, part_size = 0;
	size_t read_size, got = 0;
	void *blob;
	int ret;

	if (!label[0])
		return -ENOENT;

	if (!strncmp(label, "/dev/", 5))
		label += 5;

	/*
	 * A path or a device name means "read this block device from offset 0".
	 * Anything else is treated as a GPT partition name.
	 */
	if (!strncmp(label, "mmcblk", 6)) {
		strscpy(name, label, sizeof(name));
		read_size = DTBO_MAX_SIZE;
	} else {
		ret = dtbo_find_gpt_partition(disk, label, &start_lba, &part_size);
		if (ret)
			return ret;
		if (!part_size)
			return -ENOENT;
		scnprintf(name, sizeof(name), "%s", disk);
		read_size = min_t(u64, part_size, DTBO_MAX_SIZE);
	}

	blob = vzalloc(read_size);
	if (!blob)
		return -ENOMEM;

	ret = dtbo_read_bdev(name, start_lba * 512, blob, read_size, &got);
	if (ret)
		goto out;
	if (!got) {
		ret = -EIO;
		goto out;
	}

	ret = dtbo_apply_blob(blob, got, label);
out:
	vfree(blob);
	return ret;
}

static int __init dtbo_loader_init(void)
{
	int ret;

	if (!dtbo_part[0])
		return 0;

	ret = dtbo_load_from_partition();
	if (ret == -ENOENT)
		pr_info("dtbo: partition/device '%s' not found, skipping\n",
			dtbo_part);
	else if (ret)
		pr_warn("dtbo: could not load '%s': %d\n", dtbo_part, ret);

	return 0;
}
late_initcall_sync(dtbo_loader_init);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Boot-time DTBO loader for the WwR MT6735V board");
