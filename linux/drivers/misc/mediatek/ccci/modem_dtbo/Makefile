# SPDX-License-Identifier: GPL-2.0-only
# MT6735M modem (CCCI/CLDMA) device-tree overlay loader.

obj-$(CONFIG_MTK_CCCI) += modem_dtbo.o
modem_dtbo-y := main.o modem-dtbo.o

dtb-y += modem.dtbo
DTC_FLAGS_modem := -@
asflags-y += -DDTBO_PATH='"$(obj)/modem.dtbo"'

$(obj)/modem-dtbo.o: $(obj)/modem.dtbo
