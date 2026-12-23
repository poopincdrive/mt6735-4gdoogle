/*
 * Minimal WEXT stubs/shims for the first mainline build.
 * WEXT is intentionally not enabled (no CONFIG_WIRELESS_EXT), but the
 * vendor stack still references a few helpers.
 */
#include "precomp.h"
#include "gl_wext.h"
#include "gl_wext_priv.h"
#include <net/iw_handler.h>

int wext_support_ioctl(struct net_device *prDev, struct ifreq *prIfReq, int i4Cmd)
{
	return -EOPNOTSUPP;
}

int priv_support_ioctl(struct net_device *prDev, struct ifreq *prIfReq, int i4Cmd)
{
	return -EOPNOTSUPP;
}

int wext_get_priv(struct net_device *prNetDev, struct ifreq *prIfReq)
{
	return -EOPNOTSUPP;
}

int priv_support_driver_cmd(struct net_device *prDev, struct ifreq *prIfReq, int i4Cmd)
{
	return -EOPNOTSUPP;
}

void wireless_send_event(struct net_device *dev, unsigned int cmd,
			 union iwreq_data *wrqu, const char *extra)
{
}

BOOLEAN wextSrchDesiredWPAIE(IN PUINT_8 pucIEStart,
			     IN INT_32 i4TotalIeLen, IN UINT_8 ucDesiredElemId,
			     OUT PUINT_8 *ppucDesiredIE)
{
	PUINT_8 p = pucIEStart;
	INT_32 left = i4TotalIeLen;

	while (left >= 2) {
		UINT_8 id = p[0];
		UINT_8 elen = p[1];

		if (left < (INT_32)(2 + elen))
			break;
		if (id == ucDesiredElemId) {
			*ppucDesiredIE = p;
			return TRUE;
		}
		p += 2 + elen;
		left -= 2 + elen;
	}
	return FALSE;
}

BOOLEAN wextSrchDesiredWPSIE(IN PUINT_8 pucIEStart,
			     IN INT_32 i4TotalIeLen, IN UINT_8 ucDesiredElemId,
			     OUT PUINT_8 *ppucDesiredIE)
{
	return wextSrchDesiredWPAIE(pucIEStart, i4TotalIeLen, ucDesiredElemId, ppucDesiredIE);
}

void wext_indicate_wext_event(IN P_GLUE_INFO_T prGlueInfo,
			      IN unsigned int u4Cmd, IN unsigned char *pucData,
			      IN unsigned int u4DataLen)
{
	(void)prGlueInfo;
	(void)u4Cmd;
	(void)pucData;
	(void)u4DataLen;
}
