# Legacy / non-built MTK modem code

The current MT6735M mainline port builds only the MD1 CLDMA path in
`../Makefile`.  The files in this directory are kept for reference only and
are **not compiled**:

- `modem_ccif.c` / `modem_ccif.h` — vendor CCIF transport (unused; MD1 uses CLDMA)
- `modem_ccif_c2k.c` — C2K / MD3 CCIF variant
- `ccif_c2k_platform.c` / `.h` — C2K platform glue

They must not be assumed to provide MD2/MD3/C2K support.  The `ccci_util/mt6735/ccci_off.c` source is also intentionally not linked (no caller/initcall hook).
