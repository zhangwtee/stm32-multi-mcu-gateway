#include "stm32f4xx.h"
#include <stddef.h>
#include <string.h>
#include "GatewayCfg.h"
#include "Wdg.h"
#include "Proto.h"
#include "Param.h"

/* 参数掉电保存：Sector 10(0x080C0000) / Sector 11(0x080E0000) 双扇区轮换。
 * 每条记录 20 字节，带 magic 和 CRC16；擦写只动这两个扇区，不碰程序区。
 * 写新记录不擦旧记录，扇区写满才切到另一个扇区擦除重写，任何时刻至少保留一份有效参数。 */

#define CFG_MAGIC   0x47415432UL        /* "GAT2" */

typedef struct
{
	uint32_t magic;
	uint32_t seq;
	int16_t  alarmTemp10;
	uint8_t  mute;
	uint8_t  pad[5];
	uint32_t crc;                       /* CRC16 结果，最后写入 */
} CfgRec;

typedef char CfgRecSizeCheck[(sizeof(CfgRec) == 20) ? 1 : -1];

#define SLOT_MAX    ((128 * 1024) / sizeof(CfgRec))
#define CRC_LEN     ((uint16_t)offsetof(CfgRec, crc))

static const uint32_t s_base[2] = { 0x080C0000, 0x080E0000 };
static const uint32_t s_sector[2] = { FLASH_Sector_10, FLASH_Sector_11 };

static uint8_t s_act;               /* 当前写入的扇区 0/1 */
static uint32_t s_slot;             /* 当前扇区下一个可写槽位 */
static uint32_t s_seq;              /* 最近有效记录序号 */

volatile uint32_t g_paramSeq;

static uint16_t Crc16(const uint8_t *p, uint16_t len)
{
	uint16_t crc = 0xFFFF;
	uint8_t i;

	while (len--)
	{
		crc ^= (uint16_t)(*p++) << 8;
		for (i = 0; i < 8; i++)
		{
			if (crc & 0x8000) { crc = (uint16_t)((crc << 1) ^ 0x1021); }
			else { crc = (uint16_t)(crc << 1); }
		}
	}
	return crc;
}

static uint8_t SlotErased(const CfgRec *r)
{
	const uint32_t *w = (const uint32_t *)r;
	uint8_t i;
	for (i = 0; i < 5; i++)
	{
		if (w[i] != 0xFFFFFFFFUL) { return 0; }
	}
	return 1;
}

uint8_t Param_Load(void)
{
	const CfgRec *r;
	uint8_t i, found = 0;
	uint32_t j, bestIdx = 0;

	s_act = 0;
	s_slot = 0;
	s_seq = 0;

	for (i = 0; i < 2; i++)
	{
		for (j = 0; j < SLOT_MAX; j++)
		{
			r = (const CfgRec *)(s_base[i] + j * sizeof(CfgRec));
			if (r->magic == CFG_MAGIC && r->crc == (uint32_t)Crc16((const uint8_t *)r, CRC_LEN))
			{
				if (!found || r->seq > s_seq)
				{
					found = 1;
					s_act = i;
					s_seq = r->seq;
					bestIdx = j;
				}
			}
		}
	}

	if (!found)
	{
		g_paramSeq = 0;
		return 0;
	}

	/* 应用参数前限幅，防止异常值 */
	r = (const CfgRec *)(s_base[s_act] + bestIdx * sizeof(CfgRec));
	g_alarmTemp10 = r->alarmTemp10;
	if (g_alarmTemp10 < ALARM_TEMP_MIN) { g_alarmTemp10 = ALARM_TEMP_MIN; }
	if (g_alarmTemp10 > ALARM_TEMP_MAX) { g_alarmTemp10 = ALARM_TEMP_MAX; }
	g_mute = (r->mute != 0) ? 1 : 0;

	/* 找当前扇区里第一个全 FF 的槽位，跳过写坏的槽 */
	s_slot = SLOT_MAX;
	for (j = bestIdx + 1; j < SLOT_MAX; j++)
	{
		r = (const CfgRec *)(s_base[s_act] + j * sizeof(CfgRec));
		if (SlotErased(r))
		{
			s_slot = j;
			break;
		}
	}

	g_paramSeq = s_seq;
	return 1;
}

uint8_t Param_Save(void)
{
	CfgRec rec;
	const uint32_t *w = (const uint32_t *)&rec;
	uint32_t addr;
	uint8_t act = s_act;
	uint32_t slot = s_slot;
	uint8_t i, ok = 1;

	if (slot >= SLOT_MAX)
	{
		/* 当前扇区写满：切到另一个扇区，先擦再写 */
		act = s_act ^ 1;
		Wdg_Feed();
		FLASH_Unlock();
		FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR
		              | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
		if (FLASH_EraseSector(s_sector[act], VoltageRange_3) != FLASH_COMPLETE)
		{
			FLASH_Lock();
			Wdg_Feed();
			return 0;
		}
		FLASH_Lock();
		Wdg_Feed();
		slot = 0;
	}

	memset(&rec, 0, sizeof(rec));
	rec.magic = CFG_MAGIC;
	rec.seq = s_seq + 1;
	rec.alarmTemp10 = g_alarmTemp10;
	rec.mute = g_mute;
	rec.crc = (uint32_t)Crc16((const uint8_t *)&rec, CRC_LEN);

	addr = s_base[act] + slot * sizeof(CfgRec);

	FLASH_Unlock();
	FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR
	              | FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
	for (i = 0; i < 5; i++)
	{
		if (FLASH_ProgramWord(addr + i * 4, w[i]) != FLASH_COMPLETE)
		{
			ok = 0;
			break;
		}
	}
	FLASH_Lock();
	Wdg_Feed();

	s_act = act;
	if (ok)
	{
		s_slot = slot + 1;
		s_seq = rec.seq;
		g_paramSeq = s_seq;
		return 1;
	}
	s_slot = slot + 1;              /* 写坏的槽跳过，下次写下一个 */
	return 0;
}
