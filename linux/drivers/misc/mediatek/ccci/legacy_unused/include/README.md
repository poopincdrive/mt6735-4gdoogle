# Archived CCCI BSP headers

These headers were moved out of `../../include/` on 2026-12-21 (Phase 8).
They are not referenced by any object file in the current `ccci.ko` build
(verified against the Kbuild `.o.cmd` dependency files in
`build-mt6735m-mini/drivers/misc/mediatek/ccci/`).

They are legacy MTK vendor BSP headers for disabled features (old battery /
charging / thermal / trustzone / C2K / PMIC / clock / old BSP helpers), plus
headers used only by the now-unlinked legacy C2K/CCIF code.

Kept in `include/` are the 21 headers actually referenced by the current
MT6735M MD1 CLDMA build.

To restore a header, move it back to the same relative path under `include/`.
