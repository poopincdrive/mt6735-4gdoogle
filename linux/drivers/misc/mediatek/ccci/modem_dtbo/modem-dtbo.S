	.section .rodata
	.global modem_dtbo_blob
	.global modem_dtbo_blob_end
modem_dtbo_blob:
	.incbin DTBO_PATH
modem_dtbo_blob_end:
