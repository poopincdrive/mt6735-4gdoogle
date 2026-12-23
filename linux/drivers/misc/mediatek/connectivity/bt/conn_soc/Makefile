# SPDX-License-Identifier: GPL-2.0-only
# MT6735 WMT/STP connectivity core, HCI bridge and control nodes - in-tree build.

obj-$(CONFIG_MTK_COMBO) += mtk_stp_wmt.o
obj-$(CONFIG_MTK_COMBO) += mtk_stp_bt.o
obj-$(CONFIG_MTK_COMBO) += btif_hci.o
obj-$(CONFIG_MTK_COMBO) += stp_chrdev_gps.o
obj-$(CONFIG_MTK_COMBO) += wmt_chrdev_wifi.o

# WMT/STP core + platform (mirrors BSP mtk_stp_wmt_soc.ko)
mtk_stp_wmt-y := \
 core/stp_core.o core/wmt_core.o core/wmt_ctrl.o core/wmt_func.o \
 core/wmt_ic_soc.o core/wmt_lib.o core/wmt_conf.o core/psm_core.o \
 core/btm_core.o core/dbg_core.o \
 linux/pri/stp_exp.o linux/pri/stp_btif.o linux/pri/wmt_dev.o linux/pri/wmt_dev_dbg.o \
 linux/pri/wmt_exp.o linux/pri/stp_dbg.o \
 linux/pub/osal.o linux/pub/wmt_idc.o linux/pub/bgw_desense.o \
 mt6735/mtk_wcn_consys_hw.o mt6735/wmt_plat_alps.o mt6735/mtk_aee_shim.o \
 ../common_detect/mtk_wcn_stub_alps.o

# /dev/stpbt for wmtd (mirrors BSP mtk_stp_bt_soc.ko)
mtk_stp_bt-y := linux/pub/stp_chrdev_bt.o
btif_hci-y := linux/pub/btif_hci.o
stp_chrdev_gps-y := linux/pub/stp_chrdev_gps.o
wmt_chrdev_wifi-y := linux/pub/wmt_chrdev_wifi.o

ccflags-y += -I$(src)/linux/include -I$(src)/linux/pri/include -I$(src)/core/include -I$(src)/include
ccflags-y += -I$(src)/mt6735/include
ccflags-y += -I$(src)/../common_detect -I$(src)/../btif/inc -I$(src)/../btif/plat_inc
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include/mt-plat
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include/mt-plat/mt6735/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include/conn_md
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/include/power
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/legacy_unused/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/legacy_unused/include/mt-plat
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/legacy_unused/include/mt-plat/mt6735/include
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/eccci
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/eccci/mt6735
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/ccci_util
ccflags-y += -I$(srctree)/drivers/misc/mediatek/ccci/ccmni
ccflags-y += -I$(srctree)/drivers/misc/mediatek/conn_md/include
ccflags-y += -include $(srctree)/drivers/misc/mediatek/ccci/include/ccci_compat.h
ccflags-y += -DWMT_PLAT_ALPS -DCONFIG_MTK_COMBO -DCFG_TC1_FEATURE=0 -DWMT_CREATE_NODE_DYNAMIC=1
ccflags-y += -DCFG_WMT_LTE_COEX_HANDLING=1 -DWMT_IDC_SUPPORT=1 -DCFG_WMT_LTE_ENABLE_MSGID_MAPPING=0
ccflags-y += -DCONFIG_PM_WAKELOCKS=1
ccflags-y += -DCONFIG_ARCH_MT6735M=1
ccflags-y += -DSOC_CO_CLOCK_FLAG=1
