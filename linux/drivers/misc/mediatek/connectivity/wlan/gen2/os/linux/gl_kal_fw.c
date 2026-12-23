/*
 * MT6735 WiFi firmware loading / image mapping helpers.
 * Split from gl_kal.c (Phase 5 structural refactor).
 */
#include "gl_os.h"
#include "gl_wext.h"
#include "precomp.h"

#if CFG_ENABLE_FW_DOWNLOAD

/*----------------------------------------------------------------------------*/
/*!
* \brief This routine is used to load firmware image
*
* \param pvGlueInfo     Pointer of GLUE Data Structure
* \param ppvMapFileBuf  Pointer of pointer to memory-mapped firmware image
* \param pu4FileLength  File length and memory mapped length as well

* \retval Map File Handle, used for unammping
*/
/*----------------------------------------------------------------------------*/

PVOID kalFirmwareImageMapping(IN P_GLUE_INFO_T prGlueInfo, OUT PPVOID ppvMapFileBuf, OUT PUINT_32 pu4FileLength)
{
	INT_32 i4Ret = 0;

	DEBUGFUNC("kalFirmwareImageMapping");

	ASSERT(prGlueInfo);
	ASSERT(ppvMapFileBuf);
	ASSERT(pu4FileLength);

	do {
		GL_HIF_INFO_T *prHifInfo = &prGlueInfo->rHifInfo;

		prGlueInfo->prFw = NULL;

		/* <1> Open firmware */
		i4Ret = request_firmware((const struct firmware **)&prGlueInfo->prFw, CFG_FW_FILENAME, (struct device *)prHifInfo->Dev);

		if (i4Ret) {
			DBGLOG(INIT, TRACE, "fw %s:request failed %d\n", CFG_FW_FILENAME, i4Ret);
			break;
		}
		*pu4FileLength = prGlueInfo->prFw->size;
		*ppvMapFileBuf = (PVOID)prGlueInfo->prFw->data;
		return (PVOID)prGlueInfo->prFw->data;

	} while (FALSE);

	return NULL;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief This routine is used to unload firmware image mapped memory
*
* \param pvGlueInfo     Pointer of GLUE Data Structure
* \param pvFwHandle     Pointer to mapping handle
* \param pvMapFileBuf   Pointer to memory-mapped firmware image
*
* \retval none
*/
/*----------------------------------------------------------------------------*/

VOID kalFirmwareImageUnmapping(IN P_GLUE_INFO_T prGlueInfo, IN PVOID prFwHandle, IN PVOID pvMapFileBuf)
{
	DEBUGFUNC("kalFirmwareImageUnmapping");

	ASSERT(prGlueInfo);

	if (prGlueInfo->prFw) {
		release_firmware(prGlueInfo->prFw);
		prGlueInfo->prFw = NULL;
	}

}
#endif

