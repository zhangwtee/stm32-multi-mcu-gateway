/* diskio.c —— FATFS 与板载 SDIO 卡之间的适配层
 * 只挂一个卷 "0:"（SD 卡）。SDIO 驱动来自卖家例程，扇区 512 字节。
 */
#include "diskio.h"
#include "sdio_sdcard.h"

#define SD_CARD 0

DSTATUS disk_status(BYTE pdrv)
{
    (void)pdrv;
    return 0;
}

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv != SD_CARD) return STA_NOINIT;
    return (SD_Init() == SD_OK) ? 0 : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, DWORD sector, UINT count)
{
    u8 res;
    if (pdrv != SD_CARD || count == 0) return RES_PARERR;
    res = SD_ReadDisk(buff, sector, count);
    return (res == 0) ? RES_OK : RES_ERROR;
}

#if _USE_WRITE
DRESULT disk_write(BYTE pdrv, const BYTE *buff, DWORD sector, UINT count)
{
    u8 res;
    if (pdrv != SD_CARD || count == 0) return RES_PARERR;
    res = SD_WriteDisk((u8 *)buff, sector, count);
    return (res == 0) ? RES_OK : RES_ERROR;
}
#endif

#if _USE_IOCTL
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    if (pdrv != SD_CARD) return RES_PARERR;
    switch (cmd) {
    case CTRL_SYNC:
        return RES_OK;
    case GET_SECTOR_SIZE:
        *(WORD *)buff = 512;
        return RES_OK;
    case GET_SECTOR_COUNT:
        *(DWORD *)buff = (DWORD)(SDCardInfo.CardCapacity / 512);
        return RES_OK;
    case GET_BLOCK_SIZE:
        *(WORD *)buff = SDCardInfo.CardBlockSize;
        return RES_OK;
    default:
        return RES_PARERR;
    }
}
#endif
