	.section .rodata
	.global btif_consys_dtbo
	.global btif_consys_dtbo_end
btif_consys_dtbo:
	.incbin DTBO_PATH
btif_consys_dtbo_end:
