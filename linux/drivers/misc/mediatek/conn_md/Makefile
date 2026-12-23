# SPDX-License-Identifier: GPL-2.0
# MTK CONN-MD bridge driver, ported from vendor BSP for mainline 7.3.
obj-$(CONFIG_MTK_CONN_MD) += conn_md_bridge.o
conn_md_bridge-y := conn_md.o conn_md_exp.o conn_md_log.o conn_md_dump.o conn_md_dbg.o conn_md_test.o

ccflags-y += -I$(src)/include
ccflags-y += -I$(src)/../ccci/include
ccflags-y += -I$(src)/../ccci/include/mt-plat/mt6735/include
ccflags-y += -I$(src)/../ccci/include/mt-plat
ccflags-y += -I$(src)/../ccci/eccci
ccflags-y += -I$(src)/../ccci/eccci/mt6735
ccflags-y += -I$(src)/../ccci/ccci_util
ccflags-y += -I$(src)/../ccci/ccmni
ccflags-y += -include $(src)/../ccci/include/ccci_compat.h
