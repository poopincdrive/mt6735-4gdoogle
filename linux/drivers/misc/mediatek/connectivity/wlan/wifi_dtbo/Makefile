# SPDX-License-Identifier: GPL-2.0-only
# MT6735 WiFi device-tree overlay loader.

obj-$(CONFIG_MTK_COMBO_WIFI) += wifi_dtbo.o
wifi_dtbo-y := main.o wifi-dtbo.o

dtb-y += wifi.dtbo
DTC_FLAGS_wifi := -@
asflags-y += -DDTBO_PATH='"$(obj)/wifi.dtbo"'

$(obj)/wifi-dtbo.o: $(obj)/wifi.dtbo
