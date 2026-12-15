// SPDX-License-Identifier: BSD-3-Clause-Clear
/*
 * The DMA window of the MT7921 on the MT6897 SoC bus.
 *
 * The connsys bus master may only reach memory that the bootloader opened to
 * it in the EMI MPU. That is a 20 MiB no-map region the bootloader also picks
 * and names. The DMA API has the right tool, a restricted-dma-pool, but it
 * wants memory in the linear map under its own compatible, and neither can be
 * changed here, as the bootloader builds the node and the bootloader is signed.
 * So this bounces everything through the region itself, the way the vendor
 * driver's copy path does: it maps the region write-combined, which needs no
 * cache maintenance, and hands out the coherent allocations from it as well.
 */

#include <linux/bitmap.h>
#include <linux/dma-map-ops.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_reserved_mem.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>
#include <linux/vmalloc.h>

#include "mt7921.h"
#include "soc.h"

#define MT7921_SOC_DMA_SLOT_SHIFT	8
#define MT7921_SOC_DMA_SLOT_SIZE	BIT(MT7921_SOC_DMA_SLOT_SHIFT)
#define MT7921_SOC_DMA_PAGE_ALIGN_MASK \
	(BIT(PAGE_SHIFT - MT7921_SOC_DMA_SLOT_SHIFT) - 1)

struct mt7921_soc_dma {
	void *vaddr;
	phys_addr_t base;
	unsigned long slots;
	/* Protects map and next */
	spinlock_t lock;
	unsigned long *map;
	/* Most of the window is free, and mappings come and go all the time */
	unsigned long next;
	/* What each slot shadows; a mapping is contiguous on both sides */
	phys_addr_t *orig;
};

static struct mt7921_soc_dma *mt7921_soc_dma_of(struct device *dev)
{
	return dev_get_platdata(dev);
}

static void *mt7921_soc_dma_va(struct mt7921_soc_dma *dma, dma_addr_t addr)
{
	return dma->vaddr + (addr - dma->base);
}

static phys_addr_t mt7921_soc_dma_orig(struct mt7921_soc_dma *dma,
				       dma_addr_t addr)
{
	unsigned long ofs = addr - dma->base;

	return dma->orig[ofs >> MT7921_SOC_DMA_SLOT_SHIFT] +
	       (ofs & (MT7921_SOC_DMA_SLOT_SIZE - 1));
}

static void mt7921_soc_dma_to_device(struct mt7921_soc_dma *dma,
				     dma_addr_t addr, size_t size)
{
	memcpy(mt7921_soc_dma_va(dma, addr),
	       phys_to_virt(mt7921_soc_dma_orig(dma, addr)), size);
	/* Push the write-combining buffer out before the doorbell */
	wmb();
}

static void mt7921_soc_dma_to_cpu(struct mt7921_soc_dma *dma, dma_addr_t addr,
				  size_t size)
{
	/* Not before the done bit of the descriptor has been seen */
	dma_rmb();
	memcpy(phys_to_virt(mt7921_soc_dma_orig(dma, addr)),
	       mt7921_soc_dma_va(dma, addr), size);
}

static unsigned long mt7921_soc_dma_nr_slots(size_t size)
{
	return DIV_ROUND_UP(size, MT7921_SOC_DMA_SLOT_SIZE);
}

static dma_addr_t mt7921_soc_dma_get(struct mt7921_soc_dma *dma, size_t size,
				     unsigned long align_mask)
{
	unsigned long nr = mt7921_soc_dma_nr_slots(size);
	unsigned long flags, pos;

	spin_lock_irqsave(&dma->lock, flags);
	pos = bitmap_find_next_zero_area(dma->map, dma->slots, dma->next, nr,
					 align_mask);
	if (pos >= dma->slots)
		pos = bitmap_find_next_zero_area(dma->map, dma->slots, 0, nr,
						 align_mask);
	if (pos < dma->slots) {
		bitmap_set(dma->map, pos, nr);
		dma->next = pos + nr;
	}
	spin_unlock_irqrestore(&dma->lock, flags);

	if (pos >= dma->slots)
		return DMA_MAPPING_ERROR;

	return dma->base + (pos << MT7921_SOC_DMA_SLOT_SHIFT);
}

static void mt7921_soc_dma_put(struct mt7921_soc_dma *dma, dma_addr_t addr,
			       size_t size)
{
	unsigned long flags;

	spin_lock_irqsave(&dma->lock, flags);
	bitmap_clear(dma->map, (addr - dma->base) >> MT7921_SOC_DMA_SLOT_SHIFT,
		     mt7921_soc_dma_nr_slots(size));
	spin_unlock_irqrestore(&dma->lock, flags);
}

static dma_addr_t mt7921_soc_dma_map_phys(struct device *dev, phys_addr_t phys,
					  size_t size,
					  enum dma_data_direction dir,
					  unsigned long attrs)
{
	struct mt7921_soc_dma *dma = mt7921_soc_dma_of(dev);
	unsigned long slot, i;
	dma_addr_t addr;

	if (attrs & DMA_ATTR_MMIO)
		return DMA_MAPPING_ERROR;

	/* Keeping pages whole leaves the page pool what it expects */
	addr = mt7921_soc_dma_get(dma, size,
				  size >= PAGE_SIZE ?
				  MT7921_SOC_DMA_PAGE_ALIGN_MASK : 0);
	if (addr == DMA_MAPPING_ERROR) {
		dev_warn_ratelimited(dev, "DMA window full, %zu bytes\n", size);
		mt7921_soc_dma_full(dev);
		return DMA_MAPPING_ERROR;
	}

	slot = (addr - dma->base) >> MT7921_SOC_DMA_SLOT_SHIFT;
	for (i = 0; i < mt7921_soc_dma_nr_slots(size); i++)
		dma->orig[slot + i] = phys + i * MT7921_SOC_DMA_SLOT_SIZE;

	if (!(attrs & DMA_ATTR_SKIP_CPU_SYNC) &&
	    (dir == DMA_TO_DEVICE || dir == DMA_BIDIRECTIONAL))
		mt7921_soc_dma_to_device(dma, addr, size);

	return addr;
}

static void mt7921_soc_dma_unmap_phys(struct device *dev, dma_addr_t addr,
				      size_t size, enum dma_data_direction dir,
				      unsigned long attrs)
{
	struct mt7921_soc_dma *dma = mt7921_soc_dma_of(dev);

	if (!(attrs & DMA_ATTR_SKIP_CPU_SYNC) &&
	    (dir == DMA_FROM_DEVICE || dir == DMA_BIDIRECTIONAL))
		mt7921_soc_dma_to_cpu(dma, addr, size);

	mt7921_soc_dma_put(dma, addr, size);
}

static void mt7921_soc_dma_sync_for_cpu(struct device *dev, dma_addr_t addr,
					size_t size,
					enum dma_data_direction dir)
{
	if (dir == DMA_FROM_DEVICE || dir == DMA_BIDIRECTIONAL)
		mt7921_soc_dma_to_cpu(mt7921_soc_dma_of(dev), addr, size);
}

static void mt7921_soc_dma_sync_for_device(struct device *dev, dma_addr_t addr,
					   size_t size,
					   enum dma_data_direction dir)
{
	if (dir == DMA_TO_DEVICE || dir == DMA_BIDIRECTIONAL)
		mt7921_soc_dma_to_device(mt7921_soc_dma_of(dev), addr, size);
}

static void *mt7921_soc_dma_alloc(struct device *dev, size_t size,
				  dma_addr_t *addr, gfp_t gfp,
				  unsigned long attrs)
{
	struct mt7921_soc_dma *dma = mt7921_soc_dma_of(dev);
	void *va;

	*addr = mt7921_soc_dma_get(dma, size, MT7921_SOC_DMA_PAGE_ALIGN_MASK);
	if (*addr == DMA_MAPPING_ERROR)
		return NULL;

	va = mt7921_soc_dma_va(dma, *addr);
	memset(va, 0, size);

	return va;
}

static void mt7921_soc_dma_free(struct device *dev, size_t size, void *va,
				dma_addr_t addr, unsigned long attrs)
{
	mt7921_soc_dma_put(mt7921_soc_dma_of(dev), addr, size);
}

static int mt7921_soc_dma_supported(struct device *dev, u64 mask)
{
	struct mt7921_soc_dma *dma = mt7921_soc_dma_of(dev);

	return dma->base + (dma->slots << MT7921_SOC_DMA_SLOT_SHIFT) - 1 <=
	       mask;
}

static const struct dma_map_ops mt7921_soc_dma_ops = {
	.alloc = mt7921_soc_dma_alloc,
	.free = mt7921_soc_dma_free,
	.map_phys = mt7921_soc_dma_map_phys,
	.unmap_phys = mt7921_soc_dma_unmap_phys,
	.sync_single_for_cpu = mt7921_soc_dma_sync_for_cpu,
	.sync_single_for_device = mt7921_soc_dma_sync_for_device,
	.dma_supported = mt7921_soc_dma_supported,
};

static void mt7921_soc_dma_free_orig(void *data)
{
	vfree(data);
}

static void mt7921_soc_dma_remove(void *data)
{
	struct device *dev = data;

	set_dma_ops(dev, NULL);
	/* The platform device would free it when it goes */
	dev->platform_data = NULL;
}

/**
 * mt7921_soc_dma_window_init() - Keep all DMA of a device in the region
 * @pdev: the device, with a memory-region property the bootloader wrote
 *
 * Return: 0 or a negative error code
 */
int mt7921_soc_dma_window_init(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mt7921_soc_dma *dma;
	struct reserved_mem *rmem;
	struct device_node *np;
	int ret;

	np = of_parse_phandle(dev->of_node, "memory-region", 0);
	if (!np)
		return dev_err_probe(dev, -ENODEV,
				     "the bootloader gave no DMA region\n");

	rmem = of_reserved_mem_lookup(np);
	of_node_put(np);
	if (!rmem)
		return dev_err_probe(dev, -ENODEV, "no reserved DMA region\n");

	dma = devm_kzalloc(dev, sizeof(*dma), GFP_KERNEL);
	if (!dma)
		return -ENOMEM;

	dma->base = rmem->base;
	dma->slots = rmem->size >> MT7921_SOC_DMA_SLOT_SHIFT;
	spin_lock_init(&dma->lock);
	dev_info(dev, "DMA window at %pa, %llu MiB\n", &dma->base,
		 (u64)rmem->size / SZ_1M);

	dma->vaddr = devm_memremap(dev, dma->base, rmem->size, MEMREMAP_WC);
	if (IS_ERR(dma->vaddr))
		return PTR_ERR(dma->vaddr);

	dma->map = devm_bitmap_zalloc(dev, dma->slots, GFP_KERNEL);
	if (!dma->map)
		return -ENOMEM;

	dma->orig = vcalloc(dma->slots, sizeof(*dma->orig));
	if (!dma->orig)
		return -ENOMEM;

	ret = devm_add_action_or_reset(dev, mt7921_soc_dma_free_orig,
				       dma->orig);
	if (ret)
		return ret;

	dev->platform_data = dma;
	set_dma_ops(dev, &mt7921_soc_dma_ops);

	return devm_add_action_or_reset(dev, mt7921_soc_dma_remove, dev);
}
