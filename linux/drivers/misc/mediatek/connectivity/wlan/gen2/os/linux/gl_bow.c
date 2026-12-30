/*
** Id: @(#) gl_bow.c@@
*/

/*! \file   gl_bow.c
    \brief  Main routines of Linux driver interface for 802.11 PAL (BT 3.0 + HS)

    This file contains the main routines of Linux driver for MediaTek Inc. 802.11
    Wireless LAN Adapters.
*/

/*
** Log: gl_bow.c
 *
 * 02 16 2012 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * [ALPS00235223] [Rose][ICS][Cross Feature][AEE-IPANIC]The device reboot automatically and then the "KE" pops up
 * after you turn on the "Airplane mode".(once)
 *
 * [Root Cause]
 * PAL operates BOW char dev poll after BOW char dev is registered.
 *
 * [Solution]
 * Rejects PAL char device operation after BOW is unregistered or when wlan GLUE_FLAG_HALT is set.
 *
 * This is a workaround for BOW driver robustness, happens only in ICS.
 *
 * Root cause should be fixed by CR [ALPS00231570]
 *
 * 02 03 2012 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * [ALPS00118114] [Rose][ICS][Free Test][Bluetooth]The "KE" pops up after you turn on the airplane mode.(5/5)
 *
 * [Root Cause]
 * PAL operates BOW char dev poll after BOW char dev is registered.
 *
 * [Solution]
 * Rejects PAL char device operation after BOW is unregistered.
 *
 * Happens only in ICS.
 *
 * Notified PAL owener to reivew MTKBT/PAL closing BOW char dev procedure.
 *
 * [Side Effect]
 * None.
 *
 * 01 16 2012 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Support BOW for 5GHz band.
 *
 * 11 10 2011 cp.wu
 * [WCXRP00001098] [MT6620 Wi-Fi][Driver] Replace printk by DBG LOG macros in linux porting layer
 * 1. eliminaite direct calls to printk in porting layer.
 * 2. replaced by DBGLOG, which would be XLOG on ALPS platforms.
 *
 * 10 25 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Modify ampc0 char device for major number 151 for all MT6575 projects.
 *
 * 07 28 2011 cp.wu
 * [WCXRP00000884] [MT6620 Wi-Fi][Driver] Deprecate ioctl interface by unlocked ioctl
 * unlocked_ioctl returns as long instead of int.
 *
 * 07 28 2011 cp.wu
 * [WCXRP00000884] [MT6620 Wi-Fi][Driver] Deprecate ioctl interface by unlocked ioctl
 * migrate to unlocked ioctl interface
 *
 * 04 12 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Add WMM IE for BOW initiator data.
 *
 * 04 10 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Change Link disconnection event procedure for hotspot and change skb length check to 1514 bytes.
 *
 * 04 09 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Change Link connection event procedure and change skb length check to 1512 bytes.
 *
 * 03 27 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Support multiple physical link.
 *
 * 03 06 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Sync BOW Driver to latest person development branch version..
 *
 * 03 03 2011 jeffrey.chang
 * [WCXRP00000512] [MT6620 Wi-Fi][Driver] modify the net device relative functions to support the H/W multiple queue
 * support concurrent network
 *
 * 03 03 2011 jeffrey.chang
 * [WCXRP00000512] [MT6620 Wi-Fi][Driver] modify the net device relative functions to support the H/W multiple queue
 * replace alloc_netdev to alloc_netdev_mq for BoW
 *
 * 03 03 2011 jeffrey.chang
 * [WCXRP00000512] [MT6620 Wi-Fi][Driver] modify the net device relative functions to support the H/W multiple queue
 * modify net device relative functions to support multiple H/W queues
 *
 * 02 15 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Update net register and BOW for concurrent features.
 *
 * 02 10 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Fix kernel API change issue.
 * Before ALPS 2.2 (2.2 included), kfifo_alloc() is
 * struct kfifo *kfifo_alloc(unsigned int size, gfp_t gfp_mask, spinlock_t *lock);
 * After ALPS 2.3, kfifo_alloc() is changed to
 * int kfifo_alloc(struct kfifo *fifo, unsigned int size, gfp_t gfp_mask);
 *
 * 02 09 2011 cp.wu
 * [WCXRP00000430] [MT6620 Wi-Fi][Firmware][Driver] Create V1.2 branch for MT6620E1 and MT6620E3
 * create V1.2 driver branch based on label MT6620_WIFI_DRIVER_V1_2_110209_1031
 * with BOW and P2P enabled as default
 *
 * 02 08 2011 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Replace kfifo_get and kfifo_put with kfifo_out and kfifo_in.
 * Update BOW get MAC status, remove returning event for AIS network type.
 *
 * 01 12 2011 cp.wu
 * [WCXRP00000357] [MT6620 Wi-Fi][Driver][Bluetooth over Wi-Fi] add another net device interface for BT AMP
 * implementation of separate BT_OVER_WIFI data path.
 *
 * 01 12 2011 cp.wu
 * [WCXRP00000356] [MT6620 Wi-Fi][Driver] fill mac header length for security frames 'cause hardware header translation
 * needs such information
 * fill mac header length information for 802.1x frames.
 *
 * 11 11 2010 chinghwa.yu
 * [WCXRP00000065] Update BoW design and settings
 * Fix BoW timer assert issue.
 *
 * 09 14 2010 chinghwa.yu
 * NULL
 * Add bowRunEventAAAComplete.
 *
 * 09 14 2010 cp.wu
 * NULL
 * correct typo: POLLOUT instead of POLL_OUT
 *
 * 09 13 2010 cp.wu
 * NULL
 * add waitq for poll() and read().
 *
 * 08 24 2010 chinghwa.yu
 * NULL
 * Update BOW for the 1st time.
 *
 * 07 08 2010 cp.wu
 *
 * [WPD00003833] [MT6620 and MT5931] Driver migration - move to new repository.
 *
 * 06 06 2010 kevin.huang
 * [WPD00003832][MT6620 5931] Create driver base
 * [MT6620 5931] Create driver base
 *
 * 05 05 2010 cp.wu
 * [WPD00003823][MT6620 Wi-Fi] Add Bluetooth-over-Wi-Fi support
 * change variable names for multiple physical link to match with coding convention
 *
 * 05 05 2010 cp.wu
 * [WPD00003823][MT6620 Wi-Fi] Add Bluetooth-over-Wi-Fi support
 * multiple BoW interfaces need to compare with peer address
 *
 * 04 28 2010 cp.wu
 * [WPD00003823][MT6620 Wi-Fi] Add Bluetooth-over-Wi-Fi support
 * change prefix for data structure used to communicate with 802.11 PAL
 * to avoid ambiguous naming with firmware interface
 *
 * 04 28 2010 cp.wu
 * [WPD00003823][MT6620 Wi-Fi] Add Bluetooth-over-Wi-Fi support
 * fix kalIndicateBOWEvent.
 *
 * 04 27 2010 cp.wu
 * [WPD00003823][MT6620 Wi-Fi] Add Bluetooth-over-Wi-Fi support
 * add multiple physical link support
 *
 * 04 13 2010 cp.wu
 * [WPD00003823][MT6620 Wi-Fi] Add Bluetooth-over-Wi-Fi support
 * add framework for BT-over-Wi-Fi support.
 *  *  *  *  *  *  *  *  *  *  *  *  *  *  *  * 1) prPendingCmdInfo is replaced by queue for multiple handler capability
 *  *  *  *  *  *  *  *  *  *  *  *  *  *  *  * 2) command sequence number is now increased atomically
 *  *  *  *  *  *  *  *  *  *  *  *  *  *  *  * 3) private data could be hold and taken use for other purpose
**
*/

/*******************************************************************************
*                         C O M P I L E R   F L A G S
********************************************************************************
*/

/*******************************************************************************
*                    E X T E R N A L   R E F E R E N C E S
********************************************************************************
*/
#include "gl_os.h"
#include "debug.h"
#include "wlan_lib.h"
#include "gl_wext.h"
#include "precomp.h"
#include <linux/poll.h>
#include "bss.h"

#if CFG_ENABLE_BT_OVER_WIFI

/*******************************************************************************
*                              C O N S T A N T S
********************************************************************************
*/
/* @FIXME if there is command/event with payload length > 28 */
#define MAX_BUFFER_SIZE         (64)

/*******************************************************************************
*                             D A T A   T Y P E S
********************************************************************************
*/

/*******************************************************************************
*                            P U B L I C   D A T A
********************************************************************************
*/

#if CFG_BOW_TEST
UINT_32 g_u4PrevSysTime = 0;
UINT_32 g_u4CurrentSysTime = 0;
UINT_32 g_arBowRevPalPacketTime[11];
#endif

/*******************************************************************************
*                           P R I V A T E   D A T A
********************************************************************************
*/

/* forward declarations */
static ssize_t mt6620_ampc_read(IN struct file *filp, IN char __user *buf, IN size_t size, IN OUT loff_t *ppos);

static ssize_t
mt6620_ampc_write(IN struct file *filp, OUT const char __user *buf, IN size_t size, IN OUT loff_t *ppos);

static long mt6620_ampc_ioctl(IN struct file *filp, IN unsigned int cmd, IN OUT unsigned long arg);

static unsigned int mt6620_ampc_poll(IN struct file *filp, IN poll_table *wait);

static int mt6620_ampc_open(IN struct inode *inodep, IN struct file *filp);

static int mt6620_ampc_release(IN struct inode *inodep, IN struct file *filp);

/* character file operations */
static const struct file_operations mt6620_ampc_fops = {
	/* .owner              = THIS_MODULE, */
	.read = mt6620_ampc_read,
	.write = mt6620_ampc_write,
	.unlocked_ioctl = mt6620_ampc_ioctl,
	.poll = mt6620_ampc_poll,
	.open = mt6620_ampc_open,
	.release = mt6620_ampc_release,
};

/*******************************************************************************
*                                 M A C R O S
********************************************************************************
*/

/*******************************************************************************
*                   F U N C T I O N   D E C L A R A T I O N S
********************************************************************************
*/

/*******************************************************************************
*                              F U N C T I O N S
********************************************************************************
*/

/*----------------------------------------------------------------------------*/
/*!
* \brief Register for character device to communicate with 802.11 PAL
*
* \param[in] prGlueInfo      Pointer to glue info
*
* \return   TRUE
*           FALSE
*/
/*----------------------------------------------------------------------------*/
BOOLEAN glRegisterAmpc(IN P_GLUE_INFO_T prGlueInfo)
{
	ASSERT(prGlueInfo);

	if (prGlueInfo->rBowInfo.fgIsRegistered == TRUE)
		return FALSE;

#if 0
	/* 1. allocate major number dynamically */

	if (alloc_chrdev_region(&(prGlueInfo->rBowInfo.u4DeviceNumber), 0,	/* first minor number */
				1,	/* number */
				GLUE_BOW_DEVICE_NAME) != 0)

		return FALSE;
#endif

#if 1

#if defined(CONFIG_AMPC_CDEV_NUM)
	prGlueInfo->rBowInfo.u4DeviceNumber = MKDEV(CONFIG_AMPC_CDEV_NUM, 0);
#else
	prGlueInfo->rBowInfo.u4DeviceNumber = MKDEV(226, 0);
#endif

	if (register_chrdev_region(prGlueInfo->rBowInfo.u4DeviceNumber, 1,	/* number */
				   GLUE_BOW_DEVICE_NAME) != 0)

		return FALSE;
#endif

	/* 2. spin-lock initialization */
	/* spin_lock_init(&(prGlueInfo->rBowInfo.rSpinLock)); */

	/* 3. initialize kfifo */
/*        prGlueInfo->rBowInfo.prKfifo = kfifo_alloc(GLUE_BOW_KFIFO_DEPTH,
	GFP_KERNEL,
	&(prGlueInfo->rBowInfo.rSpinLock));*/
	if ((kfifo_alloc((struct kfifo *)&(prGlueInfo->rBowInfo.rKfifo), GLUE_BOW_KFIFO_DEPTH, GFP_KERNEL)))
		goto fail_kfifo_alloc;

/* if(prGlueInfo->rBowInfo.prKfifo == NULL) */
	if (&(prGlueInfo->rBowInfo.rKfifo) == NULL)
		goto fail_kfifo_alloc;

	/* 4. initialize cdev */
	cdev_init(&(prGlueInfo->rBowInfo.cdev), &mt6620_ampc_fops);
	/* prGlueInfo->rBowInfo.cdev.owner = THIS_MODULE; */
	prGlueInfo->rBowInfo.cdev.ops = &mt6620_ampc_fops;

	/* 5. add character device */
	if (cdev_add(&(prGlueInfo->rBowInfo.cdev), prGlueInfo->rBowInfo.u4DeviceNumber, 1))
		goto fail_cdev_add;

	/* 6. in queue initialization */
	init_waitqueue_head(&(prGlueInfo->rBowInfo.outq));

	/* 7. finish */
	prGlueInfo->rBowInfo.fgIsRegistered = TRUE;
	return TRUE;

fail_cdev_add:
	kfifo_free(&(prGlueInfo->rBowInfo.rKfifo));
/* kfifo_free(prGlueInfo->rBowInfo.prKfifo); */
fail_kfifo_alloc:
	unregister_chrdev_region(prGlueInfo->rBowInfo.u4DeviceNumber, 1);
	return FALSE;
}				/* end of glRegisterAmpc */

/*----------------------------------------------------------------------------*/
/*!
* \brief Unregister character device for communicating with 802.11 PAL
*
* \param[in] prGlueInfo      Pointer to glue info
*
* \return   TRUE
*           FALSE
*/
/*----------------------------------------------------------------------------*/
BOOLEAN glUnregisterAmpc(IN P_GLUE_INFO_T prGlueInfo)
{
	ASSERT(prGlueInfo);

	if (prGlueInfo->rBowInfo.fgIsRegistered == FALSE)
		return FALSE;

	prGlueInfo->rBowInfo.fgIsRegistered = FALSE;

	/* 1. free netdev if necessary */
#if CFG_BOW_SEPARATE_DATA_PATH
	kalUninitBowDevice(prGlueInfo);
#endif

	/* 2. removal of character device */
	cdev_del(&(prGlueInfo->rBowInfo.cdev));

	/* 3. free kfifo */
/* kfifo_free(prGlueInfo->rBowInfo.prKfifo); */
	kfifo_free(&(prGlueInfo->rBowInfo.rKfifo));
/* prGlueInfo->rBowInfo.prKfifo = NULL; */
/* prGlueInfo->rBowInfo.rKfifo = NULL; */

	/* 4. free device number */
	unregister_chrdev_region(prGlueInfo->rBowInfo.u4DeviceNumber, 1);

	return TRUE;
}				/* end of glUnregisterAmpc */

/*----------------------------------------------------------------------------*/
/*!
* \brief read handler for character device to communicate with 802.11 PAL
*
* \param[in]
* \return
*           Follows Linux Character Device Interface
*
*/
/*----------------------------------------------------------------------------*/
static ssize_t mt6620_ampc_read(IN struct file *filp, IN char __user *buf, IN size_t size, IN OUT loff_t *ppos)
{
	UINT_8 aucBuffer[MAX_BUFFER_SIZE];
	ssize_t retval;
	P_GLUE_INFO_T prGlueInfo;

	prGlueInfo = (P_GLUE_INFO_T) (filp->private_data);

	ASSERT(prGlueInfo);

	if ((prGlueInfo->rBowInfo.fgIsRegistered == FALSE) || test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag))
		return -EFAULT;
	/* size check */
/* if(kfifo_len(prGlueInfo->rBowInfo.prKfifo) >= size) */
	if (kfifo_len(&(prGlueInfo->rBowInfo.rKfifo)) >= size)
		retval = size;
	else
		retval = kfifo_len(&(prGlueInfo->rBowInfo.rKfifo));
/* retval = kfifo_len(prGlueInfo->rBowInfo.prKfifo); */

/* kfifo_get(prGlueInfo->rBowInfo.prKfifo, aucBuffer, retval); */
/* kfifo_out(prGlueInfo->rBowInfo.prKfifo, aucBuffer, retval); */
	if (!(kfifo_out(&(prGlueInfo->rBowInfo.rKfifo), aucBuffer, retval))) {
		retval = -EIO;
		return retval;
	}

	if (copy_to_user(buf, aucBuffer, retval))
		retval = -EIO;

	return retval;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief write handler for character device to communicate with 802.11 PAL
*
* \param[in]
* \return
*           Follows Linux Character Device Interface
*
*/
/*----------------------------------------------------------------------------*/
static ssize_t
mt6620_ampc_write(IN struct file *filp, OUT const char __user *buf, IN size_t size, IN OUT loff_t *ppos)
{
#if CFG_BOW_TEST
	UINT_8 i;
#endif

	UINT_8 aucBuffer[MAX_BUFFER_SIZE];
	P_AMPC_COMMAND prCmd;
	P_GLUE_INFO_T prGlueInfo;

	prGlueInfo = (P_GLUE_INFO_T) (filp->private_data);
	ASSERT(prGlueInfo);

	if ((prGlueInfo->rBowInfo.fgIsRegistered == FALSE) || test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag))
		return -EFAULT;

	if (size > MAX_BUFFER_SIZE)
		return -EINVAL;
	else if (copy_from_user(aucBuffer, buf, size))
		return -EIO;

#if CFG_BOW_TEST
	DBGLOG(BOW, EVENT, "AMP driver CMD buffer size : %d.\n", size);

	for (i = 0; i < MAX_BUFFER_SIZE; i++)
		DBGLOG(BOW, EVENT, "AMP write content : 0x%x.\n", aucBuffer[i]);

	DBGLOG(BOW, EVENT, "BoW CMD write.\n");
#endif

	prCmd = (P_AMPC_COMMAND) aucBuffer;

#if CFG_BOW_TEST
	DBGLOG(BOW, EVENT, "AMP write content payload length : %d.\n", prCmd->rHeader.u2PayloadLength);

	DBGLOG(BOW, EVENT, "AMP write content header length : %d.\n", sizeof(AMPC_COMMAND_HEADER_T));
#endif

	/* size check */
	if (prCmd->rHeader.u2PayloadLength + sizeof(AMPC_COMMAND_HEADER_T) != size) {
#if CFG_BOW_TEST
		DBGLOG(BOW, EVENT, "Wrong CMD total length.\n");
#endif

		return -EINVAL;
	}

	if (wlanbowHandleCommand(prGlueInfo->prAdapter, prCmd) == WLAN_RESULT_SUCCESS)
		return size;
	else
		return -EINVAL;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief ioctl handler for character device to communicate with 802.11 PAL
*
* \param[in]
* \return
*           Follows Linux Character Device Interface
*
*/
/*----------------------------------------------------------------------------*/
static long mt6620_ampc_ioctl(IN struct file *filp, IN unsigned int cmd, IN OUT unsigned long arg)
{
	int err = 0;
	P_GLUE_INFO_T prGlueInfo;

	prGlueInfo = (P_GLUE_INFO_T) (filp->private_data);

	ASSERT(prGlueInfo);

	if ((prGlueInfo->rBowInfo.fgIsRegistered == FALSE) || test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag))
		return -EFAULT;
	/* permission check */
	if (_IOC_DIR(cmd) & (_IOC_READ | _IOC_WRITE))
		err = !access_ok((void __user *)arg, _IOC_SIZE(cmd));
	if (err)
		return -EFAULT;

	/* no ioctl is implemented yet */
	return 0;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief ioctl handler for character device to communicate with 802.11 PAL
*
* \param[in]
* \return
*           Follows Linux Character Device Interface
*
*/
/*----------------------------------------------------------------------------*/
static unsigned int mt6620_ampc_poll(IN struct file *filp, IN poll_table *wait)
{
	unsigned int retval;
	P_GLUE_INFO_T prGlueInfo;

	prGlueInfo = (P_GLUE_INFO_T) (filp->private_data);

	ASSERT(prGlueInfo);

	if ((prGlueInfo->rBowInfo.fgIsRegistered == FALSE) || test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag))
		return -EFAULT;

	poll_wait(filp, &prGlueInfo->rBowInfo.outq, wait);

	retval = (POLLOUT | POLLWRNORM);	/* always accepts incoming command packets */

/* DBGLOG(BOW, EVENT, ("mt6620_ampc_pol, POLLOUT | POLLWRNORM, %x\n", retval)); */

/* if(kfifo_len(prGlueInfo->rBowInfo.prKfifo) > 0) */
	if (kfifo_len(&(prGlueInfo->rBowInfo.rKfifo)) > 0) {
		retval |= (POLLIN | POLLRDNORM);

/* DBGLOG(BOW, EVENT, ("mt6620_ampc_pol, POLLIN | POLLRDNORM, %x\n", retval)); */

	}

	return retval;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief open handler for character device to communicate with 802.11 PAL
*
* \param[in]
* \return
*           Follows Linux Character Device Interface
*
*/
/*----------------------------------------------------------------------------*/
static int mt6620_ampc_open(IN struct inode *inodep, IN struct file *filp)
{
	P_GLUE_INFO_T prGlueInfo;
	P_GL_BOW_INFO prBowInfo;

	prBowInfo = container_of(inodep->i_cdev, GL_BOW_INFO, cdev);
	ASSERT(prBowInfo);

	prGlueInfo = container_of(prBowInfo, GLUE_INFO_T, rBowInfo);
	ASSERT(prGlueInfo);

	/* set-up private data */
	filp->private_data = prGlueInfo;

	return 0;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief close handler for character device to communicate with 802.11 PAL
*
* \param[in]
* \return
*           Follows Linux Character Device Interface
*
*/
/*----------------------------------------------------------------------------*/
static int mt6620_ampc_release(IN struct inode *inodep, IN struct file *filp)
{
	P_GLUE_INFO_T prGlueInfo;

	prGlueInfo = (P_GLUE_INFO_T) (filp->private_data);

	ASSERT(prGlueInfo);

	return 0;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to indicate event for Bluetooth over Wi-Fi
*
* \param[in]
*           prGlueInfo
*           prEvent
* \return
*           none
*/
/*----------------------------------------------------------------------------*/
VOID kalIndicateBOWEvent(IN P_GLUE_INFO_T prGlueInfo, IN P_AMPC_EVENT prEvent)
{
	size_t u4AvailSize, u4EventSize;

	ASSERT(prGlueInfo);
	ASSERT(prEvent);

	/* check device */
	if ((prGlueInfo->rBowInfo.fgIsRegistered == FALSE) || test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag))
		return;

/*    u4AvailSize =
	GLUE_BOW_KFIFO_DEPTH - kfifo_len(prGlueInfo->rBowInfo.prKfifo);*/

	u4AvailSize = GLUE_BOW_KFIFO_DEPTH - kfifo_len(&(prGlueInfo->rBowInfo.rKfifo));

	u4EventSize = prEvent->rHeader.u2PayloadLength + sizeof(AMPC_EVENT_HEADER_T);

	/* check kfifo availability */
	if (u4AvailSize < u4EventSize) {
		DBGLOG(BOW, EVENT, "[bow] no space for event: %zu/%zu\n", u4EventSize, u4AvailSize);
		return;
	}
	/* queue into kfifo */
/* kfifo_put(prGlueInfo->rBowInfo.prKfifo, (PUINT_8)prEvent, u4EventSize); */
/* kfifo_in(prGlueInfo->rBowInfo.prKfifo, (PUINT_8)prEvent, u4EventSize); */
	kfifo_in(&(prGlueInfo->rBowInfo.rKfifo), (PUINT_8) prEvent, u4EventSize);
	wake_up_interruptible(&(prGlueInfo->rBowInfo.outq));

}

/*----------------------------------------------------------------------------*/
/*!
* \brief to retrieve Bluetooth-over-Wi-Fi state from glue layer
*
* \param[in]
*           prGlueInfo
*           rPeerAddr
* \return
*           ENUM_BOW_DEVICE_STATE
*/
/*----------------------------------------------------------------------------*/
ENUM_BOW_DEVICE_STATE kalGetBowState(IN P_GLUE_INFO_T prGlueInfo, IN UINT_8 aucPeerAddress[6])
{
	UINT_8 i;

	ASSERT(prGlueInfo);

#if CFG_BOW_TEST
	DBGLOG(BOW, EVENT, "kalGetBowState.\n");
#endif

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (EQUAL_MAC_ADDR(prGlueInfo->rBowInfo.arPeerAddr, aucPeerAddress) == 0) {

#if CFG_BOW_TEST
			DBGLOG(BOW, EVENT, "kalGetBowState, aucPeerAddress %x, %x:%x:%x:%x:%x:%x.\n", i,
					    aucPeerAddress[0],
					    aucPeerAddress[1],
					    aucPeerAddress[2],
					    aucPeerAddress[3], aucPeerAddress[4], aucPeerAddress[5]));

			DBGLOG(BOW, EVENT,
			       "kalGetBowState, prGlueInfo->rBowInfo.aeState %x, %x.\n", i,
				prGlueInfo->rBowInfo.aeState[i]);

#endif

			return prGlueInfo->rBowInfo.aeState[i];
		}
	}

	return BOW_DEVICE_STATE_DISCONNECTED;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to set Bluetooth-over-Wi-Fi state in glue layer
*
* \param[in]
*           prGlueInfo
*           eBowState
*           rPeerAddr
* \return
*           none
*/
/*----------------------------------------------------------------------------*/
BOOLEAN kalSetBowState(IN P_GLUE_INFO_T prGlueInfo, IN ENUM_BOW_DEVICE_STATE eBowState, IN UINT_8 aucPeerAddress[6])
{
	UINT_8 i;

	ASSERT(prGlueInfo);

#if CFG_BOW_TEST
	DBGLOG(BOW, EVENT, "kalSetBowState.\n");

	DBGLOG(BOW, EVENT, "kalSetBowState, prGlueInfo->rBowInfo.arPeerAddr, %x:%x:%x:%x:%x:%x.\n",
			    prGlueInfo->rBowInfo.arPeerAddr[0],
			    prGlueInfo->rBowInfo.arPeerAddr[1],
			    prGlueInfo->rBowInfo.arPeerAddr[2],
			    prGlueInfo->rBowInfo.arPeerAddr[3],
			    prGlueInfo->rBowInfo.arPeerAddr[4], prGlueInfo->rBowInfo.arPeerAddr[5]));

	DBGLOG(BOW, EVENT, "kalSetBowState, aucPeerAddress, %x:%x:%x:%x:%x:%x.\n",
			    aucPeerAddress[0],
			    aucPeerAddress[1],
			    aucPeerAddress[2], aucPeerAddress[3], aucPeerAddress[4], aucPeerAddress[5]);
#endif

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (EQUAL_MAC_ADDR(prGlueInfo->rBowInfo.arPeerAddr, aucPeerAddress) == 0) {
			prGlueInfo->rBowInfo.aeState[i] = eBowState;

#if CFG_BOW_TEST
			DBGLOG(BOW, EVENT, "kalSetBowState, aucPeerAddress %x, %x:%x:%x:%x:%x:%x.\n", i,
					    aucPeerAddress[0],
					    aucPeerAddress[1],
					    aucPeerAddress[2],
					    aucPeerAddress[3], aucPeerAddress[4], aucPeerAddress[5]));

			DBGLOG(BOW, EVENT,
			       "kalSetBowState, prGlueInfo->rBowInfo.aeState %x, %x.\n", i,
				prGlueInfo->rBowInfo.aeState[i]);
#endif

			return TRUE;
		}
	}

	return FALSE;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to retrieve Bluetooth-over-Wi-Fi global state
*
* \param[in]
*           prGlueInfo
*
* \return
*           BOW_DEVICE_STATE_DISCONNECTED
*               in case there is no BoW connection or
*               BoW connection under initialization
*
*           BOW_DEVICE_STATE_STARTING
*               in case there is no BoW connection but
*               some BoW connection under initialization
*
*           BOW_DEVICE_STATE_CONNECTED
*               in case there is any BoW connection available
*/
/*----------------------------------------------------------------------------*/
ENUM_BOW_DEVICE_STATE kalGetBowGlobalState(IN P_GLUE_INFO_T prGlueInfo)
{
	UINT_32 i;

	ASSERT(prGlueInfo);

/* Henry, can reduce this logic to indentify state change */

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (prGlueInfo->rBowInfo.aeState[i] == BOW_DEVICE_STATE_CONNECTED)
			return BOW_DEVICE_STATE_CONNECTED;
	}

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (prGlueInfo->rBowInfo.aeState[i] == BOW_DEVICE_STATE_STARTING)
			return BOW_DEVICE_STATE_STARTING;
	}

	return BOW_DEVICE_STATE_DISCONNECTED;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to retrieve Bluetooth-over-Wi-Fi operating frequency
*
* \param[in]
*           prGlueInfo
*
* \return
*           in unit of KHz
*/
/*----------------------------------------------------------------------------*/
UINT_32 kalGetBowFreqInKHz(IN P_GLUE_INFO_T prGlueInfo)
{
	ASSERT(prGlueInfo);

	return prGlueInfo->rBowInfo.u4FreqInKHz;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to retrieve Bluetooth-over-Wi-Fi role
*
* \param[in]
*           prGlueInfo
*
* \return
*           0: Responder
*           1: Initiator
*/
/*----------------------------------------------------------------------------*/
UINT_8 kalGetBowRole(IN P_GLUE_INFO_T prGlueInfo, IN PARAM_MAC_ADDRESS rPeerAddr)
{
	UINT_32 i;

	ASSERT(prGlueInfo);

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (EQUAL_MAC_ADDR(prGlueInfo->rBowInfo.arPeerAddr[i], rPeerAddr) == 0)
			return prGlueInfo->rBowInfo.aucRole[i];
	}

	return 0;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to set Bluetooth-over-Wi-Fi role
*
* \param[in]
*           prGlueInfo
*           ucRole
*                   0: Responder
*                   1: Initiator
* \return
*           none
*/
/*----------------------------------------------------------------------------*/
VOID kalSetBowRole(IN P_GLUE_INFO_T prGlueInfo, IN UINT_8 ucRole, IN PARAM_MAC_ADDRESS rPeerAddr)
{
	UINT_32 i;

	ASSERT(prGlueInfo);
	ASSERT(ucRole <= 1);

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (EQUAL_MAC_ADDR(prGlueInfo->rBowInfo.arPeerAddr[i], rPeerAddr) == 0)
			prGlueInfo->rBowInfo.aucRole[i] = ucRole;	/* Henry, 0 : Responder, 1 : Initiator */
	}
}

/*----------------------------------------------------------------------------*/
/*!
* \brief to get available Bluetooth-over-Wi-Fi physical link number
*
* \param[in]
*           prGlueInfo
* \return
*           UINT_32
*               how many physical links are aviailable
*/
/*----------------------------------------------------------------------------*/
UINT_8 kalGetBowAvailablePhysicalLinkCount(IN P_GLUE_INFO_T prGlueInfo)
{
	UINT_8 i;
	UINT_8 ucLinkCount = 0;

	ASSERT(prGlueInfo);

	for (i = 0; i < CFG_BOW_PHYSICAL_LINK_NUM; i++) {
		if (prGlueInfo->rBowInfo.aeState[i] == BOW_DEVICE_STATE_DISCONNECTED)
			ucLinkCount++;
	}

#if 0				/* CFG_BOW_TEST */
	DBGLOG(BOW, EVENT, "kalGetBowAvailablePhysicalLinkCount, ucLinkCount, %c.\n", ucLinkCount);
#endif

	return ucLinkCount;
}

#if CFG_BOW_SEPARATE_DATA_PATH

/* Net Device Hooks */
/*----------------------------------------------------------------------------*/
/*!
 * \brief A function for net_device open (ifup)
 *
 * \param[in] prDev      Pointer to struct net_device.
 *
 * \retval 0     The execution succeeds.
 * \retval < 0   The execution failed.
 */
/*----------------------------------------------------------------------------*/
static int bowOpen(IN struct net_device *prDev)
{
	P_GLUE_INFO_T prGlueInfo = NULL;
	P_ADAPTER_T prAdapter = NULL;

	ASSERT(prDev);

	prGlueInfo = *((P_GLUE_INFO_T *) netdev_priv(prDev));
	ASSERT(prGlueInfo);

	prAdapter = prGlueInfo->prAdapter;
	ASSERT(prAdapter);

	/* 2. carrier on & start TX queue */
	netif_carrier_on(prDev);
	netif_tx_start_all_queues(prDev);

	return 0;		/* success */
}

/*----------------------------------------------------------------------------*/
/*!
 * \brief A function for net_device stop (ifdown)
 *
 * \param[in] prDev      Pointer to struct net_device.
 *
 * \retval 0     The execution succeeds.
 * \retval < 0   The execution failed.
 */
/*----------------------------------------------------------------------------*/
static int bowStop(IN struct net_device *prDev)
{
	P_GLUE_INFO_T prGlueInfo = NULL;
	P_ADAPTER_T prAdapter = NULL;

	ASSERT(prDev);

	prGlueInfo = *((P_GLUE_INFO_T *) netdev_priv(prDev));
	ASSERT(prGlueInfo);

	prAdapter = prGlueInfo->prAdapter;
	ASSERT(prAdapter);

	/* 1. stop TX queue */
	netif_tx_stop_all_queues(prDev);

	/* 2. turn of carrier */
	if (netif_carrier_ok(prDev))
		netif_carrier_off(prDev);

	return 0;
};

/*----------------------------------------------------------------------------*/
/*!
 * \brief This function is TX entry point of NET DEVICE.
 *
 * \param[in] prSkb  Pointer of the sk_buff to be sent
 * \param[in] prDev  Pointer to struct net_device
 *
 * \retval NETDEV_TX_OK - on success.
 * \retval NETDEV_TX_BUSY - on failure, packet will be discarded by upper layer.
 */
/*----------------------------------------------------------------------------*/
static int bowHardStartXmit(IN struct sk_buff *prSkb, IN struct net_device *prDev)
{
	P_GLUE_INFO_T prGlueInfo = *((P_GLUE_INFO_T *) netdev_priv(prDev));

	P_QUE_ENTRY_T prQueueEntry = NULL;
	P_QUE_T prTxQueue = NULL;
	UINT_16 u2QueueIdx = 0;
	UINT_8 ucDSAP, ucSSAP, ucControl;
	UINT_8 aucOUI[3];
	PUINT_8 aucLookAheadBuf = NULL;

#if CFG_BOW_TEST
	UINT_32 i;
#endif

	GLUE_SPIN_LOCK_DECLARATION();

	ASSERT(prSkb);
	ASSERT(prDev);
	ASSERT(prGlueInfo);

	aucLookAheadBuf = prSkb->data;

	ucDSAP = *(PUINT_8) &aucLookAheadBuf[ETH_LLC_OFFSET];
	ucSSAP = *(PUINT_8) &aucLookAheadBuf[ETH_LLC_OFFSET + 1];
	ucControl = *(PUINT_8) &aucLookAheadBuf[ETH_LLC_OFFSET + 2];
	aucOUI[0] = *(PUINT_8) &aucLookAheadBuf[ETH_SNAP_OFFSET];
	aucOUI[1] = *(PUINT_8) &aucLookAheadBuf[ETH_SNAP_OFFSET + 1];
	aucOUI[2] = *(PUINT_8) &aucLookAheadBuf[ETH_SNAP_OFFSET + 2];

	if (!(ucDSAP == ETH_LLC_DSAP_SNAP &&
	      ucSSAP == ETH_LLC_SSAP_SNAP &&
	      ucControl == ETH_LLC_CONTROL_UNNUMBERED_INFORMATION &&
	      aucOUI[0] == ETH_SNAP_BT_SIG_OUI_0 &&
	      aucOUI[1] == ETH_SNAP_BT_SIG_OUI_1 && aucOUI[2] == ETH_SNAP_BT_SIG_OUI_2) || (prSkb->len > 1514)) {

#if CFG_BOW_TEST
		DBGLOG(BOW, TRACE, "Invalid BOW packet, skip tx\n");
#endif

		dev_kfree_skb(prSkb);
		return NETDEV_TX_OK;
	}

	if (test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag)) {
		DBGLOG(BOW, TRACE, "GLUE_FLAG_HALT skip tx\n");
		dev_kfree_skb(prSkb);
		return NETDEV_TX_OK;
	}

	prQueueEntry = (P_QUE_ENTRY_T) GLUE_GET_PKT_QUEUE_ENTRY(prSkb);
	prTxQueue = &prGlueInfo->rTxQueue;

#if CFG_BOW_TEST
	DBGLOG(BOW, TRACE, "Tx sk_buff->len: %d\n", prSkb->len);
	DBGLOG(BOW, TRACE, "Tx sk_buff->data_len: %d\n", prSkb->data_len);
	DBGLOG(BOW, TRACE, "Tx sk_buff->data:\n");

	for (i = 0; i < prSkb->len; i++) {
		DBGLOG(BOW, TRACE, "%4x", prSkb->data[i]);

		if ((i + 1) % 16 == 0)
			DBGLOG(BOW, TRACE, "\n");
	}

	DBGLOG(BOW, TRACE, "\n";
#endif
#if CFG_BOW_TEST
/* g_u4CurrentSysTime = (OS_SYSTIME)kalGetTimeTick(; */
	g_u4CurrentSysTime = (OS_SYSTIME) jiffies_to_usecs(jiffies);
	i = g_u4CurrentSysTime - g_u4PrevSysTime;
	if ((i >> 10) > 0)
		i = 10;
	else
		i = i >> 7;
	g_arBowRevPalPacketTime[i]++;
	g_u4PrevSysTime = g_u4CurrentSysTime;
#endif
	if (wlanProcessSecurityFrame(prGlueInfo->prAdapter, (P_NATIVE_PACKET) prSkb) == FALSE) {
		GLUE_ACQUIRE_SPIN_LOCK(prGlueInfo, SPIN_LOCK_TX_QUE);
		QUEUE_INSERT_TAIL(prTxQueue, prQueueEntry);
		GLUE_RELEASE_SPIN_LOCK(prGlueInfo, SPIN_LOCK_TX_QUE);
		GLUE_INC_REF_CNT(prGlueInfo->i4TxPendingFrameNum);
		GLUE_INC_REF_CNT(prGlueInfo->ai4TxPendingFrameNumPerQueue[NETWORK_TYPE_BOW_INDEX][u2QueueIdx]);
		if (prGlueInfo->ai4TxPendingFrameNumPerQueue[NETWORK_TYPE_BOW_INDEX][u2QueueIdx] >=
				CFG_TX_STOP_NETIF_PER_QUEUE_THRESHOLD)
			netif_stop_subqueue(prDev, u2QueueIdx);
	} else {
		GLUE_INC_REF_CNT(prGlueInfo->i4TxPendingSecurityFrameNum);
	}

	kalSetEvent(prGlueInfo);
	/* For Linux, we'll always return OK FLAG, because we'll free this skb by ourself */
	return NETDEV_TX_OK;
}

/* callbacks for netdevice */
static const struct net_device_ops bow_netdev_ops = {
	.ndo_open = bowOpen, .ndo_stop = bowStop, .ndo_start_xmit = bowHardStartXmit,};

/*----------------------------------------------------------------------------*/
/*!
* \brief initialize net device for Bluetooth-over-Wi-Fi
*
* \param[in]
*           prGlueInfo
*           prDevName
*
* \return
*           TRUE
*           FALSE
*/
/*----------------------------------------------------------------------------*/
BOOLEAN kalInitBowDevice(IN P_GLUE_INFO_T prGlueInfo, IN const char *prDevName)
{
	P_ADAPTER_T prAdapter;
	P_GL_HIF_INFO_T prHif;
	PARAM_MAC_ADDRESS rMacAddr;

	ASSERT(prGlueInfo);
	ASSERT(prGlueInfo->rBowInfo.fgIsRegistered == TRUE);
	prAdapter = prGlueInfo->prAdapter;
	ASSERT(prAdapter);
	prHif = &prGlueInfo->rHifInfo;
	ASSERT(prHif);
	if (prGlueInfo->rBowInfo.fgIsNetRegistered == FALSE) {
		prGlueInfo->rBowInfo.prDevHandler =
		alloc_netdev_mq(sizeof(P_GLUE_INFO_T), prDevName, NET_NAME_PREDICTABLE, ether_setup, CFG_MAX_TXQ_NUM);
		if (!prGlueInfo->rBowInfo.prDevHandler)
			return FALSE;

		/* 1. setup netdev */
		/* 1.1 Point to shared glue structure */
		*((P_GLUE_INFO_T *) netdev_priv(prGlueInfo->rBowInfo.prDevHandler)) = prGlueInfo;
		/* 1.2 fill hardware address */
		COPY_MAC_ADDR(rMacAddr, prAdapter->rMyMacAddr);
		rMacAddr[0] |= 0x2;
		/* change to local administrated address */
		dev_addr_mod(prGlueInfo->rBowInfo.prDevHandler, 0, rMacAddr, ETH_ALEN);
		ether_addr_copy(prGlueInfo->rBowInfo.prDevHandler->perm_addr, rMacAddr);
		/* 1.3 register callback functions */
		prGlueInfo->rBowInfo.prDevHandler->netdev_ops = &bow_netdev_ops;
#if (MTK_WCN_HIF_SDIO == 0)
		SET_NETDEV_DEV(prGlueInfo->rBowInfo.prDevHandler, prHif->Dev);
#endif
		register_netdev(prGlueInfo->rBowInfo.prDevHandler);
		/* 2. net device initialize */
		netif_carrier_off(prGlueInfo->rBowInfo.prDevHandler);
		netif_tx_stop_all_queues(prGlueInfo->rBowInfo.prDevHandler);
		/* 3. finish */
		prGlueInfo->rBowInfo.fgIsNetRegistered = TRUE;
	}

	return TRUE;
}

/*----------------------------------------------------------------------------*/
/*!
* \brief uninitialize net device for Bluetooth-over-Wi-Fi
*
* \param[in]
*           prGlueInfo
*
* \return
*           TRUE
*           FALSE
*/
/*----------------------------------------------------------------------------*/
BOOLEAN kalUninitBowDevice(IN P_GLUE_INFO_T prGlueInfo)
{
	ASSERT(prGlueInfo);
	/* ASSERT(prGlueInfo->rBowInfo.fgIsRegistered == TRUE); */
	if (prGlueInfo->rBowInfo.fgIsNetRegistered == TRUE) {
		prGlueInfo->rBowInfo.fgIsNetRegistered = FALSE;
		if (netif_carrier_ok(prGlueInfo->rBowInfo.prDevHandler))
			netif_carrier_off(prGlueInfo->rBowInfo.prDevHandler);

		netif_tx_stop_all_queues(prGlueInfo->rBowInfo.prDevHandler);
		/* netdevice unregistration & free */
		unregister_netdev(prGlueInfo->rBowInfo.prDevHandler);
		free_netdev(prGlueInfo->rBowInfo.prDevHandler);
		prGlueInfo->rBowInfo.prDevHandler = NULL;
		return TRUE;
	} else {
		return FALSE;
	}
}
#endif /* CFG_BOW_SEPARATE_DATA_PATH */

/*============================================================================*/
/* BSS2 hostapd AP interface (bound to NETWORK_TYPE_BOW_INDEX / nettype 2)    */
/*============================================================================*/

extern struct ieee80211_supported_band mtk_band_2ghz;
extern struct ieee80211_supported_band mtk_band_5ghz;

/* Our wiphy private area holds a pointer to the shared GLUE_INFO_T */
#define BSS2_GET_GLUE(_wiphy) (*((P_GLUE_INFO_T *) wiphy_priv(_wiphy)))

static struct wireless_dev *gprBss2Wdev;
static struct net_device *gprBss2Dev;

static const UINT_32 bss2_cipher_suites[] = {
	WLAN_CIPHER_SUITE_WEP40,
	WLAN_CIPHER_SUITE_WEP104,
	WLAN_CIPHER_SUITE_TKIP,
	WLAN_CIPHER_SUITE_CCMP,
	WLAN_CIPHER_SUITE_AES_CMAC
};

static const struct ieee80211_txrx_stypes
bss2_default_mgmt_stypes[NUM_NL80211_IFTYPES] = {
	[NL80211_IFTYPE_AP] = {
			       .tx = 0xffff,
			       .rx = BIT(IEEE80211_STYPE_ASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_REASSOC_REQ >> 4) |
			       BIT(IEEE80211_STYPE_PROBE_REQ >> 4) |
			       BIT(IEEE80211_STYPE_DISASSOC >> 4) |
			       BIT(IEEE80211_STYPE_AUTH >> 4) |
			       BIT(IEEE80211_STYPE_DEAUTH >> 4) |
			       BIT(IEEE80211_STYPE_ACTION >> 4) |
			       BIT(0x00E0 >> 4)
			       },
};

static unsigned int bss2_cfg80211_classify8021d(struct sk_buff *skb)
{
	unsigned int dscp = 0;

	if (skb->priority >= 256 && skb->priority <= 263)
		return skb->priority - 256;
	switch (skb->protocol) {
	case htons(ETH_P_IP):
		dscp = ip_hdr(skb)->tos & 0xfc;
		break;
	}
	return dscp >> 5;
}

static const UINT_16 bss2_au16Wlan1dToQueueIdx[8] = { 1, 0, 0, 1, 2, 2, 3, 3 };

static UINT_16 bss2SelectQueue(struct net_device *dev, struct sk_buff *skb,
				struct net_device *sb_dev)
{
	skb->priority = bss2_cfg80211_classify8021d(skb);

	return bss2_au16Wlan1dToQueueIdx[skb->priority];
}

static int bss2Open(struct net_device *prDev)
{
	if (!prDev)
		return -ENXIO;
	netif_carrier_on(prDev);
	netif_tx_start_all_queues(prDev);
	return 0;
}

static int bss2Stop(struct net_device *prDev)
{
	if (!prDev)
		return -ENXIO;
	netif_tx_stop_all_queues(prDev);
	if (netif_carrier_ok(prDev))
		netif_carrier_off(prDev);
	return 0;
}

static void bss2SetMulticastList(struct net_device *prDev)
{
	/* nothing to do */
}

static struct net_device_stats *bss2GetStats(struct net_device *prDev)
{
	return &prDev->stats;
}

static int bss2HardStartXmit(struct sk_buff *prSkb, struct net_device *prDev)
{
	P_GLUE_INFO_T prGlueInfo = *((P_GLUE_INFO_T *) netdev_priv(prDev));
	P_QUE_ENTRY_T prQueueEntry = NULL;
	P_QUE_T prTxQueue = NULL;
	UINT_16 u2QueueIdx = 0;

	GLUE_SPIN_LOCK_DECLARATION();

	if (!prGlueInfo) {
		dev_kfree_skb(prSkb);
		return NETDEV_TX_OK;
	}
	if (test_bit(GLUE_FLAG_HALT_BIT, &prGlueInfo->ulFlag)) {
		dev_kfree_skb(prSkb);
		return NETDEV_TX_OK;
	}

	/* Mark as BOW/BSS2 network (ucNetworkType=2) */
	GLUE_SET_PKT_FLAG_PAL(prSkb);
#if CFG_ENABLE_PKT_LIFETIME_PROFILE
	GLUE_SET_PKT_ARRIVAL_TIME(prSkb, kalGetTimeTick());
#endif
	STATS_TX_TIME_ARRIVE(prSkb);
	prQueueEntry = (P_QUE_ENTRY_T) GLUE_GET_PKT_QUEUE_ENTRY(prSkb);
	prTxQueue = &prGlueInfo->rTxQueue;

	prDev->stats.tx_bytes += prSkb->len;
	prDev->stats.tx_packets++;

	if (wlanProcessSecurityFrame(prGlueInfo->prAdapter, (P_NATIVE_PACKET) prSkb) == FALSE) {
		u2QueueIdx = skb_get_queue_mapping(prSkb);
		if (u2QueueIdx >= CFG_MAX_TXQ_NUM) {
			dev_kfree_skb(prSkb);
			return NETDEV_TX_OK;
		}
		GLUE_ACQUIRE_SPIN_LOCK(prGlueInfo, SPIN_LOCK_TX_QUE);
		QUEUE_INSERT_TAIL(prTxQueue, prQueueEntry);
		GLUE_RELEASE_SPIN_LOCK(prGlueInfo, SPIN_LOCK_TX_QUE);

		GLUE_INC_REF_CNT(prGlueInfo->i4TxPendingFrameNum);
		GLUE_INC_REF_CNT(prGlueInfo->ai4TxPendingFrameNumPerQueue[NETWORK_TYPE_BOW_INDEX][u2QueueIdx]);

		if (prGlueInfo->ai4TxPendingFrameNumPerQueue[NETWORK_TYPE_BOW_INDEX][u2QueueIdx] >=
		    CFG_TX_STOP_NETIF_PER_QUEUE_THRESHOLD) {
			netif_stop_subqueue(prDev, u2QueueIdx);
		}
	} else {
		GLUE_INC_REF_CNT(prGlueInfo->i4TxPendingSecurityFrameNum);
	}

	kalSetEvent(prGlueInfo);
	return NETDEV_TX_OK;
}

static const struct net_device_ops bss2_netdev_ops = {
	.ndo_open = bss2Open,
	.ndo_stop = bss2Stop,
	.ndo_set_rx_mode = bss2SetMulticastList,
	.ndo_get_stats = bss2GetStats,
	.ndo_start_xmit = bss2HardStartXmit,
	.ndo_select_queue = bss2SelectQueue,
};

static int bss2_cfg80211_start_ap(struct wiphy *wiphy, struct net_device *dev,
				  struct cfg80211_ap_settings *settings)
{
	P_GLUE_INFO_T prGlueInfo = NULL;
	P_ADAPTER_T prAdapter = NULL;
	struct wireless_dev *wdev = dev ? dev->ieee80211_ptr : NULL;
	struct cfg80211_chan_def *chandef = NULL;
	struct ieee80211_channel *chan = NULL;
	UINT_8 ucChannel;
	ENUM_BAND_T eBand;
	UINT_32 u4Group = 0, u4Pairwise = 0, u4Akm = 0;
	WLAN_STATUS rStatus;

	if (!wiphy || !dev || !settings || !settings->ssid ||
	    settings->ssid_len == 0 || settings->ssid_len > ELEM_MAX_LEN_SSID)
		return -EINVAL;

	prGlueInfo = BSS2_GET_GLUE(wiphy);
	if (!prGlueInfo || !prGlueInfo->prAdapter)
		return -ENODEV;
	prAdapter = prGlueInfo->prAdapter;

	if (settings->chandef.chan != NULL)
		chandef = &settings->chandef;
	else if (wdev && wdev->u.ap.preset_chandef.chan != NULL)
		chandef = &wdev->u.ap.preset_chandef;
	if (!chandef || !chandef->chan)
		return -EINVAL;
	chan = chandef->chan;
	ucChannel = nicFreq2ChannelNum(chan->center_freq * 1000);
	if (!ucChannel)
		return -EINVAL;
	eBand = (chan->band == NL80211_BAND_5GHZ) ? BAND_5G : BAND_2G4;

	if (settings->privacy) {
		u4Group = RSN_CIPHER_SUITE_CCMP;
		u4Pairwise = RSN_CIPHER_SUITE_CCMP;
		u4Akm = RSN_AKM_SUITE_PSK;
	}

	DBGLOG(BOW, INFO, "BSS2 start_ap: ssid_len=%u ch=%u band=%d bcn=%d dtim=%d priv=%d\n",
	       (UINT_32) settings->ssid_len, ucChannel, eBand,
	       settings->beacon_interval, settings->dtim_period, settings->privacy);

	rStatus = bss2ApStartAp(prAdapter, (PUINT_8) settings->ssid,
				(UINT_8) settings->ssid_len, ucChannel, eBand,
				(UINT_16) settings->beacon_interval,
				(UINT_8) settings->dtim_period,
				(UINT_8) settings->hidden_ssid,
				settings->privacy ? TRUE : FALSE,
				u4Group, u4Pairwise, u4Akm);
	if (rStatus != WLAN_RESULT_SUCCESS)
		return -EBUSY;

	/* CNM channel grant is asynchronous; wait before hostapd installs keys */
	{
		int i;

		for (i = 0; i < 100; i++) {
			if (!bss2ApIsActive() || bss2ApIsChannelGranted())
				break;
			kalMsleep(10);
		}
		if (!bss2ApIsActive() || !bss2ApIsChannelGranted())
			return -EBUSY;
	}

	netif_carrier_on(dev);
	netif_tx_start_all_queues(dev);
	return 0;
}

static int bss2_cfg80211_change_beacon(struct wiphy *wiphy, struct net_device *dev,
				       struct cfg80211_ap_update *info)
{
	P_GLUE_INFO_T prGlueInfo = BSS2_GET_GLUE(wiphy);
	P_ADAPTER_T prAdapter = NULL;
	P_BSS_INFO_T prBssInfo = NULL;

	if (!prGlueInfo || !prGlueInfo->prAdapter)
		return -ENODEV;
	prAdapter = prGlueInfo->prAdapter;
	prBssInfo = &prAdapter->rWifiVar.arBssInfo[NETWORK_TYPE_BOW_INDEX];
	if (bss2ApIsActive() && prBssInfo->eCurrentOPMode == OP_MODE_ACCESS_POINT)
		bssUpdateBeaconContent(prAdapter, NETWORK_TYPE_BOW_INDEX);
	return 0;
}

static int bss2_cfg80211_stop_ap(struct wiphy *wiphy, struct net_device *dev,
				 unsigned int link_id)
{
	P_GLUE_INFO_T prGlueInfo = BSS2_GET_GLUE(wiphy);
	P_ADAPTER_T prAdapter = NULL;

	if (!prGlueInfo || !prGlueInfo->prAdapter)
		return -ENODEV;
	prAdapter = prGlueInfo->prAdapter;
	if (dev) {
		netif_tx_stop_all_queues(dev);
		if (netif_carrier_ok(dev))
			netif_carrier_off(dev);
	}
	bss2ApStopAp(prAdapter);
	return 0;
}

static int bss2_cfg80211_add_key(struct wiphy *wiphy, struct wireless_dev *wdev,
				 int link_id, u8 key_index, bool pairwise,
				 const u8 *mac_addr, struct key_params *params)
{
	P_GLUE_INFO_T prGlueInfo = BSS2_GET_GLUE(wiphy);
	PARAM_KEY_T rKey;
	UINT_32 u4BufLen = 0;
	WLAN_STATUS rStatus;

	if (!prGlueInfo || !params)
		return -EINVAL;
	kalMemZero(&rKey, sizeof(PARAM_KEY_T));
	rKey.u4KeyIndex = key_index;

	if (mac_addr) {
		COPY_MAC_ADDR(rKey.arBSSID, mac_addr);
		if (rKey.arBSSID[0] == 0x00 && rKey.arBSSID[1] == 0x00 &&
		    rKey.arBSSID[2] == 0x00 && rKey.arBSSID[3] == 0x00 &&
		    rKey.arBSSID[4] == 0x00 && rKey.arBSSID[5] == 0x00) {
			rKey.arBSSID[0] = 0xff;
			rKey.arBSSID[1] = 0xff;
			rKey.arBSSID[2] = 0xff;
			rKey.arBSSID[3] = 0xff;
			rKey.arBSSID[4] = 0xff;
			rKey.arBSSID[5] = 0xff;
		}
		if (rKey.arBSSID[0] != 0xFF) {
			rKey.u4KeyIndex |= BIT(31);
			if (rKey.arBSSID[1] != 0x00 || rKey.arBSSID[2] != 0x00 ||
			    rKey.arBSSID[3] != 0x00 || rKey.arBSSID[4] != 0x00 ||
			    rKey.arBSSID[5] != 0x00)
				rKey.u4KeyIndex |= BIT(30);
		}
	} else {
		rKey.arBSSID[0] = 0xff;
		rKey.arBSSID[1] = 0xff;
		rKey.arBSSID[2] = 0xff;
		rKey.arBSSID[3] = 0xff;
		rKey.arBSSID[4] = 0xff;
		rKey.arBSSID[5] = 0xff;
	}

	if (params->key && params->key_len <= sizeof(rKey.aucKeyMaterial)) {
		kalMemCopy(rKey.aucKeyMaterial, params->key, params->key_len);
		rKey.u4KeyLength = params->key_len;
	}
	rKey.u4Length = (UINT_32) OFFSET_OF(PARAM_KEY_T, aucKeyMaterial) + rKey.u4KeyLength;

	DBGLOG(BOW, INFO, "BSS2 add_key: idx=%u pairwise=%d keylen=%u\n",
	       (UINT_32) key_index, (INT_32) pairwise, rKey.u4KeyLength);

	rStatus = kalIoctl(prGlueInfo, wlanoidSetAddBss2Key, &rKey, rKey.u4Length,
			   FALSE, FALSE, TRUE, FALSE, &u4BufLen);
	return (rStatus == WLAN_RESULT_SUCCESS) ? 0 : -EINVAL;
}

static int bss2_cfg80211_get_key(struct wiphy *wiphy, struct wireless_dev *wdev,
				 int link_id, u8 key_index, bool pairwise,
				 const u8 *mac_addr, void *cookie,
				 void (*callback)(void *cookie, struct key_params *))
{
	return -EINVAL;
}

static int bss2_cfg80211_del_key(struct wiphy *wiphy, struct wireless_dev *wdev,
				 int link_id, u8 key_index, bool pairwise,
				 const u8 *mac_addr)
{
	P_GLUE_INFO_T prGlueInfo = BSS2_GET_GLUE(wiphy);
	PARAM_REMOVE_KEY_T rRemoveKey;
	UINT_32 u4BufLen = 0;
	WLAN_STATUS rStatus;

	if (!prGlueInfo)
		return -EINVAL;
	kalMemZero(&rRemoveKey, sizeof(PARAM_REMOVE_KEY_T));
	if (mac_addr)
		COPY_MAC_ADDR(rRemoveKey.arBSSID, mac_addr);
	rRemoveKey.u4KeyIndex = key_index;
	rRemoveKey.u4Length = sizeof(PARAM_REMOVE_KEY_T);
	rStatus = kalIoctl(prGlueInfo, wlanoidSetRemoveBss2Key, &rRemoveKey,
			   rRemoveKey.u4Length, FALSE, FALSE, TRUE, FALSE, &u4BufLen);
	return (rStatus == WLAN_RESULT_SUCCESS) ? 0 : -EINVAL;
}

static int bss2_cfg80211_set_default_key(struct wiphy *wiphy,
					 struct net_device *netdev, int link_id,
					 u8 key_index, bool unicast, bool multicast)
{
	return 0;
}

static int bss2_cfg80211_set_default_mgmt_key(struct wiphy *wiphy,
					      struct wireless_dev *wdev,
					      int link_id, u8 key_index)
{
	return 0;
}

static int bss2_cfg80211_get_station(struct wiphy *wiphy, struct wireless_dev *wdev,
				     const u8 *mac, struct station_info *sinfo)
{
	P_GLUE_INFO_T prGlueInfo = BSS2_GET_GLUE(wiphy);
	P_STA_RECORD_T prStaRec;
	static int i4Generation;

	if (!prGlueInfo || !prGlueInfo->prAdapter || !mac || !sinfo)
		return -EINVAL;
	prStaRec = cnmGetStaRecByAddress(prGlueInfo->prAdapter, NETWORK_TYPE_BOW_INDEX, (PUINT_8) mac);
	if (!prStaRec)
		return -ENOENT;
	sinfo->filled = BIT(NL80211_STA_INFO_INACTIVE_TIME) | BIT(NL80211_STA_INFO_SIGNAL);
	sinfo->inactive_time = 0;
	sinfo->signal = RCPI_TO_dBm(prStaRec->ucRCPI);
	sinfo->generation = ++i4Generation;
	return 0;
}

static int bss2_cfg80211_change_station(struct wiphy *wiphy, struct wireless_dev *wdev,
					const u8 *mac, struct station_parameters *params)
{
	return 0;
}

static int bss2_cfg80211_del_station(struct wiphy *wiphy, struct wireless_dev *wdev,
				     struct station_del_parameters *params)
{
	P_GLUE_INFO_T prGlueInfo = BSS2_GET_GLUE(wiphy);
	P_ADAPTER_T prAdapter;
	P_BSS_INFO_T prBssInfo;
	P_STA_RECORD_T prStaRec;

	if (!prGlueInfo || !prGlueInfo->prAdapter)
		return -ENODEV;
	prAdapter = prGlueInfo->prAdapter;
	prBssInfo = &prAdapter->rWifiVar.arBssInfo[NETWORK_TYPE_BOW_INDEX];
	if (!params || !params->mac)
		return 0;
	prStaRec = cnmGetStaRecByAddress(prAdapter, NETWORK_TYPE_BOW_INDEX, (PUINT_8) params->mac);
	if (prStaRec) {
		bssRemoveStaRecFromClientList(prAdapter, prBssInfo, prStaRec);
		kalBss2GOStationUpdate(prGlueInfo, prStaRec, FALSE);
		cnmStaRecChangeState(prAdapter, prStaRec, STA_STATE_1);
	}
	return 0;
}

static int bss2_cfg80211_change_bss(struct wiphy *wiphy, struct net_device *dev,
				    struct bss_parameters *params)
{
	return 0;
}

static int bss2_cfg_txq_cw_to_log2(u16 cw, u8 *log2)
{
	u32 val;
	u8 n = 0;

	if ((cw == 0) || (log2 == NULL))
		return -EINVAL;
	val = (u32) cw + 1;
	if (val & (val - 1))
		return -EINVAL;
	while (val > 1) {
		val >>= 1;
		n++;
	}
	if (n > 15)
		return -EINVAL;
	*log2 = n;
	return 0;
}

static int bss2_cfg80211_set_txq_params(struct wiphy *wiphy, struct net_device *dev,
					struct ieee80211_txq_params *params)
{
	P_GLUE_INFO_T prGlueInfo = NULL;
	P_ADAPTER_T prAdapter = NULL;
	P_BSS_INFO_T prBssInfo = NULL;
	ENUM_WMM_ACI_T eAci;
	AC_QUE_PARMS_T *prAcQueParams;
	u8 ucCwMinLog2 = 0, ucCwMaxLog2 = 0;

	if ((wiphy == NULL) || (dev == NULL) || (params == NULL))
		return -EINVAL;
	if (params->ac >= NL80211_NUM_ACS)
		return -EINVAL;
	if (params->aifs > WMM_ACIAIFSN_AIFSN)
		return -EINVAL;
	if (params->cwmin > params->cwmax)
		return -EINVAL;
	if ((bss2_cfg_txq_cw_to_log2(params->cwmin, &ucCwMinLog2) != 0) ||
	    (bss2_cfg_txq_cw_to_log2(params->cwmax, &ucCwMaxLog2) != 0))
		return -EINVAL;

	switch (params->ac) {
	case NL80211_AC_VO:
		eAci = WMM_AC_VO_INDEX;
		break;
	case NL80211_AC_VI:
		eAci = WMM_AC_VI_INDEX;
		break;
	case NL80211_AC_BE:
		eAci = WMM_AC_BE_INDEX;
		break;
	case NL80211_AC_BK:
		eAci = WMM_AC_BK_INDEX;
		break;
	default:
		return -EINVAL;
	}

	prGlueInfo = BSS2_GET_GLUE(wiphy);
	if ((prGlueInfo == NULL) || (prGlueInfo->prAdapter == NULL))
		return -ENODEV;
	prAdapter = prGlueInfo->prAdapter;
	prBssInfo = &prAdapter->rWifiVar.arBssInfo[NETWORK_TYPE_BOW_INDEX];

	prAcQueParams = &prBssInfo->arACQueParms[eAci];
	prAcQueParams->u2CWmin = params->cwmin;
	prAcQueParams->u2CWmax = params->cwmax;
	prAcQueParams->u2TxopLimit = params->txop;
	prAcQueParams->u2Aifsn = params->aifs;
	prAcQueParams->fgIsACMSet = FALSE;
	prAcQueParams->ucGuradTime = 0;
	prBssInfo->arTxqParams[eAci] = *prAcQueParams;

	prBssInfo->arACQueParmsForBcast[eAci] = *prAcQueParams;
	prBssInfo->aucCWminLog2ForBcast[eAci] = ucCwMinLog2;
	prBssInfo->aucCWmaxLog2ForBcast[eAci] = ucCwMaxLog2;
	prBssInfo->fgIsTxqParamsSet[eAci] = TRUE;

	nicQmUpdateWmmParms(prAdapter, NETWORK_TYPE_BOW_INDEX);
	return 0;
}

static int bss2_cfg80211_set_wiphy_params(struct wiphy *wiphy, int radio_idx, u32 changed)
{
	return 0;
}

static int bss2_cfg80211_set_bitrate_mask(struct wiphy *wiphy, struct net_device *dev,
					  unsigned int link_id, const u8 *peer,
					  const struct cfg80211_bitrate_mask *mask)
{
	return 0;
}

static int bss2_cfg80211_set_tx_power(struct wiphy *wiphy, struct wireless_dev *wdev,
				      int radio_idx, enum nl80211_tx_power_setting type,
				      int mbm)
{
	return 0;
}

static int bss2_cfg80211_get_tx_power(struct wiphy *wiphy, struct wireless_dev *wdev,
				      int radio_idx, unsigned int link_id, int *dbm)
{
	if (dbm)
		*dbm = 20;
	return 0;
}

static void bss2_cfg80211_update_mgmt_frame_registrations(struct wiphy *wiphy,
							  struct wireless_dev *wdev,
							  struct mgmt_frame_regs *upd)
{
	P_GLUE_INFO_T prGlueInfo = NULL;
	u32 stypes;

	if ((wiphy == NULL) || (wdev == NULL) || (upd == NULL))
		return;
	prGlueInfo = BSS2_GET_GLUE(wiphy);
	if (prGlueInfo == NULL)
		return;

	stypes = upd->interface_stypes;
	prGlueInfo->u4OsMgmtFrameFilter &= ~(PARAM_PACKET_FILTER_PROBE_REQ |
					     PARAM_PACKET_FILTER_ACTION_FRAME);
	if (stypes & BIT(IEEE80211_STYPE_PROBE_REQ >> 4))
		prGlueInfo->u4OsMgmtFrameFilter |= PARAM_PACKET_FILTER_PROBE_REQ;
	if (stypes & (BIT(IEEE80211_STYPE_ACTION >> 4) | BIT(0x00E0 >> 4)))
		prGlueInfo->u4OsMgmtFrameFilter |= PARAM_PACKET_FILTER_ACTION_FRAME;

	DBGLOG(BOW, TRACE, "BSS2 mgmt frame regs: iface=0x%x global=0x%x filter=0x%x\n",
	       stypes, upd->global_stypes, prGlueInfo->u4OsMgmtFrameFilter);

	if (prGlueInfo->prAdapter != NULL) {
		set_bit(GLUE_FLAG_FRAME_FILTER_AIS_BIT, &prGlueInfo->ulFlag);
		wake_up_interruptible(&prGlueInfo->waitq);
	}
}

/* hostapd's nl80211 driver requires connect commands to be present in the
 * wiphy's supported command set even for AP-only operation (stubs only). */
static int bss2_cfg80211_connect(struct wiphy *wiphy, struct net_device *dev,
				 struct cfg80211_connect_params *sme)
{
	return -EOPNOTSUPP;
}

static int bss2_cfg80211_disconnect(struct wiphy *wiphy, struct net_device *dev,
				    u16 reason_code)
{
	return -EOPNOTSUPP;
}

static struct cfg80211_ops mtk_bss2_config_ops = {
	.connect = bss2_cfg80211_connect,
	.disconnect = bss2_cfg80211_disconnect,
	.start_ap = bss2_cfg80211_start_ap,
	.change_beacon = bss2_cfg80211_change_beacon,
	.stop_ap = bss2_cfg80211_stop_ap,
	.update_mgmt_frame_registrations = bss2_cfg80211_update_mgmt_frame_registrations,
	.change_bss = bss2_cfg80211_change_bss,
	.change_station = bss2_cfg80211_change_station,
	.del_station = bss2_cfg80211_del_station,
	.get_station = bss2_cfg80211_get_station,
	.add_key = bss2_cfg80211_add_key,
	.get_key = bss2_cfg80211_get_key,
	.del_key = bss2_cfg80211_del_key,
	.set_default_key = bss2_cfg80211_set_default_key,
	.set_default_mgmt_key = bss2_cfg80211_set_default_mgmt_key,
	.set_txq_params = bss2_cfg80211_set_txq_params,
	.set_wiphy_params = bss2_cfg80211_set_wiphy_params,
	.set_bitrate_mask = bss2_cfg80211_set_bitrate_mask,
	.set_tx_power = bss2_cfg80211_set_tx_power,
	.get_tx_power = bss2_cfg80211_get_tx_power,
};

BOOLEAN glBss2CreateWirelessDevice(P_GLUE_INFO_T prGlueInfo)
{
	struct wiphy *prWiphy = NULL;
	struct wireless_dev *prWdev = NULL;
	struct net_device *prNetDev = NULL;
	u8 rMacAddr[ETH_ALEN] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x02 };
	int ret;

	if (!prGlueInfo)
		return FALSE;

	prWdev = kzalloc(sizeof(struct wireless_dev), GFP_KERNEL);
	if (!prWdev) {
		DBGLOG(BOW, ERROR, "allocate bss2 wireless device fail\n");
		return FALSE;
	}

	prWiphy = wiphy_new(&mtk_bss2_config_ops, sizeof(P_GLUE_INFO_T));
	if (!prWiphy) {
		DBGLOG(BOW, ERROR, "unable to allocate wiphy for bss2\n");
		goto free_wdev;
	}

	prWiphy->interface_modes = BIT(NL80211_IFTYPE_AP);
	prWiphy->bands[NL80211_BAND_2GHZ] = &mtk_band_2ghz;
	prWiphy->bands[NL80211_BAND_5GHZ] = &mtk_band_5ghz;
	prWiphy->mgmt_stypes = bss2_default_mgmt_stypes;
	prWiphy->n_cipher_suites = ARRAY_SIZE(bss2_cipher_suites);
	prWiphy->cipher_suites = (const PUINT_32) bss2_cipher_suites;
	prWiphy->flags = WIPHY_FLAG_HAVE_AP_SME;
	prWiphy->regulatory_flags = REGULATORY_CUSTOM_REG;
	prWiphy->ap_sme_capa = 1;
	prWiphy->signal_type = CFG80211_SIGNAL_TYPE_MBM;

	*((P_GLUE_INFO_T *) wiphy_priv(prWiphy)) = prGlueInfo;
	if (wiphy_register(prWiphy) < 0) {
		DBGLOG(BOW, ERROR, "fail to register wiphy for bss2\n");
		goto free_wiphy;
	}

	prWdev->wiphy = prWiphy;
	prWdev->iftype = NL80211_IFTYPE_AP;

	prNetDev = alloc_netdev_mq(sizeof(P_GLUE_INFO_T), "bss2ap%d",
				   NET_NAME_PREDICTABLE, ether_setup, CFG_MAX_TXQ_NUM);
	if (!prNetDev) {
		DBGLOG(BOW, ERROR, "unable to allocate netdevice for bss2\n");
		goto unregister_wiphy;
	}
	*((P_GLUE_INFO_T *) netdev_priv(prNetDev)) = prGlueInfo;
	dev_addr_mod(prNetDev, 0, rMacAddr, ETH_ALEN);
	ether_addr_copy(prNetDev->perm_addr, rMacAddr);
	prNetDev->netdev_ops = &bss2_netdev_ops;
	prNetDev->ieee80211_ptr = prWdev;
	prWdev->netdev = prNetDev;
	netif_carrier_off(prNetDev);
	netif_tx_stop_all_queues(prNetDev);

	rtnl_lock();
	wiphy_lock(prWiphy);
	ret = cfg80211_register_netdevice(prNetDev);
	wiphy_unlock(prWiphy);
	rtnl_unlock();
	if (ret) {
		DBGLOG(BOW, ERROR, "unable to register bss2 netdevice (%d)\n", ret);
		free_netdev(prNetDev);
		prWdev->netdev = NULL;
		goto unregister_wiphy;
	}

	gprBss2Wdev = prWdev;
	gprBss2Dev = prNetDev;
	prGlueInfo->prBss2Wdev = prWdev;
	prGlueInfo->prBss2Dev = prNetDev;
	DBGLOG(BOW, INFO, "BSS2 AP interface %s created\n", prNetDev->name);
	return TRUE;

unregister_wiphy:
	wiphy_unregister(prWiphy);
free_wiphy:
	wiphy_free(prWiphy);
free_wdev:
	kfree(prWdev);
	return FALSE;
}

/* wlanProbe() zeroes GLUE_INFO_T after module init; re-attach the BSS2
 * interface pointers (kept in module globals) to the glue structure. */
VOID glBss2BindGlue(P_GLUE_INFO_T prGlueInfo)
{
	if (!prGlueInfo)
		return;
	prGlueInfo->prBss2Wdev = gprBss2Wdev;
	prGlueInfo->prBss2Dev = gprBss2Dev;
	if (prGlueInfo->prAdapter && gprBss2Dev) {
		PUINT_8 pucMac = prGlueInfo->prAdapter->rWifiVar.aucMacAddress;

		if (pucMac[0] | pucMac[1] | pucMac[2] | pucMac[3] | pucMac[4] | pucMac[5])
			kalBss2UpdateMACAddress(prGlueInfo, pucMac);
	}
}

VOID glBss2DestroyWirelessDevice(P_GLUE_INFO_T prGlueInfo)
{
	struct wireless_dev *prWdev;
	struct wiphy *prWiphy;
	struct net_device *prNetDev;

	prWdev = gprBss2Wdev;
	if (!prWdev && prGlueInfo)
		prWdev = prGlueInfo->prBss2Wdev;
	if (!prWdev)
		return;
	prNetDev = gprBss2Dev ? gprBss2Dev : (prGlueInfo ? prGlueInfo->prBss2Dev : NULL);
	prWiphy = prWdev->wiphy;

	if (prNetDev) {
		rtnl_lock();
		wiphy_lock(prWiphy);
		if (prNetDev->reg_state == NETREG_REGISTERED) {
			prNetDev->needs_free_netdev = true;
			cfg80211_unregister_wdev(prWdev);
		}
		wiphy_unlock(prWiphy);
		rtnl_unlock();
	}
	if (prGlueInfo) {
		prGlueInfo->prBss2Dev = NULL;
		prGlueInfo->prBss2Wdev = NULL;
	}
	gprBss2Dev = NULL;
	gprBss2Wdev = NULL;
	if (prWiphy) {
		wiphy_unregister(prWiphy);
		wiphy_free(prWiphy);
	}
	kfree(prWdev);
}

#endif /* CFG_ENABLE_BT_OVER_WIFI */
