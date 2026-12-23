	.section .rodata
	.global wifi_dtbo_blob
	.global wifi_dtbo_blob_end
wifi_dtbo_blob:
	.incbin DTBO_PATH
wifi_dtbo_blob_end:
