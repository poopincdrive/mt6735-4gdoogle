/* Memory helpers for the MT6735 ECCCI port:
 * - map MD image / shared-memory physical RAM with memremap()
 * - fallback contiguous range claim for the legacy runtime-DTBO path.
 */
#include <linux/module.h>
#include <linux/mm.h>
#include <linux/mmzone.h>
#include <linux/gfp.h>
#include <linux/io.h>
#include <linux/memremap.h>
#include <linux/of.h>
#include <linux/of_address.h>

/*
 * Map a physical RAM range (MD image / shared memory).  arm64 ioremap()
 * refuses System RAM ("ioremap attempted on RAM pfn"), so use memremap()
 * which returns the linear map for RAM and ioremap otherwise.
 */
void *ccci_ioremap_ram(phys_addr_t phys, size_t size)
{
	if (!phys || !size)
		return NULL;
	return memremap(phys, size, MEMREMAP_WB);
}
EXPORT_SYMBOL(ccci_ioremap_ram);

/*
 * Fallback for the legacy mode where reserve-memory-ccci_md1 was added by a
 * runtime DTBO after the boot-time reserved-memory scan: claim the physical
 * range from the page allocator with alloc_contig_range() instead (pages stay
 * allocated and never return to the buddy allocator).  With the current
 * in-tree base DTS, of_reserved_mem_lookup() succeeds and this fallback is
 * normally not called.
 */
int ccci_claim_reserved_range(phys_addr_t *base, unsigned int size)
{
	static const phys_addr_t cands[] = {
		0x58000000, 0x56000000, 0x54000000,
		0x52000000, 0x50000000, 0x4a000000,
	};
	unsigned long align = (unsigned long)pageblock_nr_pages << PAGE_SHIFT;
	phys_addr_t start, end;
	int i;

	if (!base || !*base || !size)
		return -EINVAL;

	for (i = -1; i < (int)ARRAY_SIZE(cands); i++) {
		start = (i < 0) ? *base : cands[i];
		if (!IS_ALIGNED(start, 0x2000000))
			continue;
		start = ALIGN_DOWN(start, align);
		end = ALIGN(start + size, align);
		if (alloc_contig_range(start >> PAGE_SHIFT, end >> PAGE_SHIFT,
				       MIGRATE_MOVABLE, GFP_KERNEL) == 0) {
			*base = start;
			pr_info("ccci: claimed MD reserved mem 0x%pa..0x%pa\n", &start, &end);
			return 0;
		}
		pr_warn("ccci: alloc_contig_range failed for 0x%pa..0x%pa\n", &start, &end);
	}
	return -ENOMEM;
}
EXPORT_SYMBOL(ccci_claim_reserved_range);

void ccci_release_reserved_range(phys_addr_t base, unsigned int size)
{
	unsigned long align = (unsigned long)pageblock_nr_pages << PAGE_SHIFT;
	phys_addr_t start, end;

	if (!base || !size)
		return;
	start = ALIGN_DOWN(base, align);
	end = ALIGN(start + size, align);
	if (end <= start)
		return;
	pr_info("ccci: release MD reserved mem 0x%pa..0x%pa\n", &start, &end);
	free_contig_range(start >> PAGE_SHIFT, (end - start) >> PAGE_SHIFT);
}
