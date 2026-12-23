# SPDX-License-Identifier: GPL-2.0-only
# MT6735 BTIF/CONSYS device-tree overlay loader.

obj-$(CONFIG_MTK_COMBO) += bt_dtbo.o
bt_dtbo-y := main.o btif-consys-dtbo.o

dtb-y += btif-consys.dtbo
DTC_FLAGS_btif-consys := -@
asflags-y += -DDTBO_PATH='"$(obj)/btif-consys.dtbo"'

$(obj)/btif-consys-dtbo.o: $(obj)/btif-consys.dtbo
