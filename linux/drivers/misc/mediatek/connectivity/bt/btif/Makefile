# SPDX-License-Identifier: GPL-2.0-only
# MT6735 BTIF (Bluetooth HCI transport) driver - in-tree build.

obj-$(CONFIG_MTK_COMBO) += btif.o
btif-y := mtk_btif.o mtk_btif_exp.o btif_dma_plat.o btif_plat.o btif_log.o

ccflags-y += -I$(src)/inc -I$(src)/plat_inc
ccflags-y += -I$(srctree)/drivers/misc/mediatek/connectivity/bt/conn_soc/linux/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include/mt-plat
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include/mt-plat/mt6735/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/legacy_unused/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/legacy_unused/include/mt-plat
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/legacy_unused/include/mt-plat/mt6735/include
