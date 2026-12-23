# SPDX-License-Identifier: GPL-2.0
# MT6735M CCCI/ECCI (CLDMA) modem driver - in-tree build.

ccflags-y += -I$(src)/include
ccflags-y += -I$(src)/include/mt-plat/mt6735/include
ccflags-y += -I$(src)/include/mt-plat
ccflags-y += -I$(src)/include/conn_md
ccflags-y += -I$(src)/include/power
ccflags-y += -I$(src)/eccci
ccflags-y += -I$(src)/eccci/mt6735
ccflags-y += -I$(src)/ccci_util
ccflags-y += -I$(src)/ccci_util/mt6735
ccflags-y += -I$(src)/ccmni

ccflags-y += -DCONFIG_MTK_CCCI_DEVICES
ccflags-y += -DCONFIG_MTK_ECCCI_DRIVER
ccflags-y += -DCONFIG_MTK_ECCCI_CLDMA
ccflags-y += -DCONFIG_MTK_NET_CCMNI
ccflags-y += -DCONFIG_MTK_CONN_MD
ccflags-y += -DCONFIG_MTK_ENABLE_MD1
ccflags-y += -DCONFIG_MTK_MD1_SUPPORT=5
ccflags-y += -DCONFIG_ARCH_MT6735M
ccflags-y += -DCONFIG_MTK_PLATFORM='"mt6735"'
ccflags-y += -DCONFIG_MTK_MD_SBP_CUSTOM_VALUE='"0"'
ccflags-y += -include $(src)/include/ccci_compat.h

obj-$(CONFIG_MTK_CCCI) += modem_dtbo/
obj-$(CONFIG_MTK_CCCI) += ccci.o

ccci-y := eccci/ccci_core.o \
	eccci/ccci_shim.o \
	eccci/ccci_mem.o \
	eccci/ccci_module.o \
	eccci/ccci_bm.o \
	eccci/ccci_support.o \
	eccci/port_char.o \
	eccci/port_net.o \
	eccci/port_kernel.o \
	eccci/port_kernel_exception.o \
	eccci/port_kernel_rpc.o \
	eccci/port_ipc.o \
	eccci/port_cfg.o \
	eccci/modem_cldma.o \
	eccci/modem_cldma_sysfs.o \
	eccci/mt6735/ccci_platform.o \
	eccci/mt6735/ccci_spm.o \
	eccci/mt6735/cldma_platform.o \
	ccci_util/ccci_util_lib_fo.o \
	ccci_util/ccci_util_lib_load_img.o \
	ccci_util/ccci_util_lib_sys.o \
	ccci_util/ccci_private_log.o \
	ccci_util/ccci_util_lib_time.o \
	ccci_util/ccci_util_lib_main.o \
	ccci_util/ccci_util_dummy.o \
	ccci_util/mt6735/ccci_off.o \
	ccmni/ccmni.o
