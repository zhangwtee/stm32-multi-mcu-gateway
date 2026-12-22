#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "math.h"
#include "Delay.h"
#include "OLED.h"
#include "GatewayCfg.h"
#include "Sensor.h"
#include "Dht11.h"
#include "MPU6050.h"
#include "Key.h"
#include "Encoder.h"
#include "Uart.h"
#include "Proto.h"
#include "Wdg.h"
#include "Song.h"
#include "Param.h"

/*==============================================================================
 *  环境网关 —— F407VG 采集控制板（FreeRTOS）
 *
 *  引脚与阈值见 Hardware/GatewayCfg.h，串口协议见 环境网关/通信协议_F407_F103.md。
 *  任务：Sensor 100ms 采光敏/MPU6050、2s 采 DHT11，Input 20ms 扫按键和编码器，
 *        Ctrl 200ms 算报警并喂狗，Comm 20ms 收发串口帧，
 *        Music 放歌和报警音，Param 参数保存，Display 500ms 刷 OLED。
 *  Watch 变量：g_light g_lightRaw g_temp10 g_humi g_dhtTemp g_dhtOk
 *              g_mpuOk g_mpuId g_acc* g_gyro* g_tilt g_buzzOn g_encCount
 *              g_link g_mute g_alarmTemp10 g_paramSeq g_songIdx g_songNote
 *              g_page g_pageSel
 *============================================================================*/

volatile uint8_t  g_light;		/* 光照 0~100% */
volatile uint16_t g_lightRaw;	/* 光敏 ADC 0~4095 */
volatile int16_t  g_temp10;		/* 温度 0.1℃（DHT11） */
volatile uint8_t  g_humi;		/* DHT11 湿度 %，255=无效 */
volatile uint8_t  g_dhtTemp;	/* DHT11 温度 ℃，127=无效 */
volatile uint8_t  g_dhtOk;		/* 1=DHT11 上次读取成功 */
volatile uint8_t  g_mpuOk;		/* 1=MPU6050 在线 */
volatile uint8_t  g_mpuId;		/* 最近一次读到的 WHO_AM_I */

/* MPU6050 的 WHO_AM_I 是 0x68；兼容 MPU6500/9250 的 0x70/0x71 */
#define MPU_ID_OK(id)   ( (id) == 0x68 || (id) == 0x70 || (id) == 0x71 )

volatile int16_t  g_accX, g_accY, g_accZ;
volatile int16_t  g_gyroX, g_gyroY, g_gyroZ;
volatile int16_t  g_tilt;		/* 相对上电姿态的倾角 0~90° */
volatile int16_t  g_refX, g_refY, g_refZ;	/* 上电时记下的重力基准向量 */
volatile uint8_t  g_buzzOn;		/* 报警 1=响（无源蜂鸣器） */
volatile uint8_t  g_songReq;	/* 置 1 请求播一遍歌，播完由任务清 0 */

/* OLED 页与选页模式：短按进/出选页，选页模式下旋转切页，正常模式旋转调报警温度 */
#define PAGE_COUNT 3			/* 0=主页 1=姿态 2=参数 */
volatile uint8_t  g_page;
volatile uint8_t  g_pageSel;


/* ---------- FreeRTOS 钩子 ---------- */

void vAssertCalled( const char * pcFile, unsigned long ulLine )
{
	( void ) pcFile;
	( void ) ulLine;
	__disable_irq();
	for( ;; );
}

void vApplicationMallocFailedHook( void )
{
	__disable_irq();
	for( ;; );
}

void vApplicationStackOverflowHook( TaskHandle_t xTask, char * pcTaskName )
{
	( void ) xTask;
	( void ) pcTaskName;
	__disable_irq();
	for( ;; );
}


/* ---------- 任务 ---------- */

static void vTaskSensor( void * pvParameters )
{
	int16_t ax, ay, az, gx, gy, gz;
	float norm;
	uint8_t dhtCnt = 10;		/* 再等 1s 读第一次 DHT11（上电需 1s 稳定） */
	uint8_t mpuCnt = 0;
	uint8_t h;
	int16_t t10;
	( void ) pvParameters;

	for( ;; )
	{
		g_lightRaw = Light_Raw();
		g_light = Light_Read();

		if( !g_mpuOk && ++mpuCnt >= 10 )		/* 没检测到就每秒重试一次 */
		{
			mpuCnt = 0;
			MPU_Init();
			g_mpuId = MPU_GetID();
			if( MPU_ID_OK( g_mpuId ) ) { g_mpuOk = 1; }
		}

		if( g_mpuOk )
		{
			MPU_Read( &ax, &ay, &az, &gx, &gy, &gz );
			g_accX = ax; g_accY = ay; g_accZ = az;
			g_gyroX = gx; g_gyroY = gy; g_gyroZ = gz;

			/* 倾角 = 当前重力向量与上电基准向量的夹角：上电姿态为 0°，任意方向偏离都算倾斜 */
			norm = sqrtf( (float)ax * ax + (float)ay * ay + (float)az * az );
			{
				float rn = sqrtf( (float)g_refX * g_refX + (float)g_refY * g_refY + (float)g_refZ * g_refZ );
				if( rn < 1.0f )
				{
					/* 上电时 MPU 未就绪：用第一次有效读数当基准 */
					g_refX = ax; g_refY = ay; g_refZ = az;
					g_tilt = 0;
				}
				else if( norm > 1.0f )
				{
					float c = ( (float)ax * g_refX + (float)ay * g_refY + (float)az * g_refZ ) / ( norm * rn );
					if( c > 1.0f ) { c = 1.0f; }
					if( c < -1.0f ) { c = -1.0f; }
					g_tilt = (int16_t)( acosf( c ) * 57.29578f );
				}
			}
		}

		if( ++dhtCnt >= ( DHT_PERIOD / 100 ) )
		{
			dhtCnt = 0;
			if( Dht_Read( &h, &t10 ) )
			{
				g_humi = h;
				g_temp10 = t10;
				g_dhtTemp = (uint8_t)( t10 / 10 );
				g_dhtOk = 1;
			}
			else
			{
				g_dhtOk = 0;
			}
		}

		vTaskDelay( pdMS_TO_TICKS( 100 ) );
	}
}

static void vTaskInput( void * pvParameters )
{
	uint8_t ev;
	int16_t d;
	int v;
	TickType_t selTick = 0;
	( void ) pvParameters;

	for( ;; )
	{
		ev = Key_Scan();
		if( ev == 1 )				/* 短按：进出选页模式 */
		{
			g_pageSel = !g_pageSel;
			selTick = xTaskGetTickCount();
		}
		else if( ev == 2 )			/* 长按：报警静音切换 */
		{
			g_mute = !g_mute;
		}

		d = Enc_Get();
		if( d != 0 )
		{
			if( g_pageSel )			/* 选页模式：旋转切页 */
			{
				v = (int)g_page + d;
				while( v < 0 ) { v += PAGE_COUNT; }
				g_page = (uint8_t)( v % PAGE_COUNT );
				selTick = xTaskGetTickCount();
			}
			else					/* 正常模式：旋转调报警温度 */
			{
				v = (int)g_alarmTemp10 + d * ENC_STEP_TEMP;
				if( v < ALARM_TEMP_MIN ) { v = ALARM_TEMP_MIN; }
				if( v > ALARM_TEMP_MAX ) { v = ALARM_TEMP_MAX; }
				g_alarmTemp10 = (int16_t)v;
			}
		}

		/* 选页模式 3s 没操作自动退出，避免转旋钮时误以为还在调温度 */
		if( g_pageSel && ( xTaskGetTickCount() - selTick ) > pdMS_TO_TICKS( 3000 ) )
		{
			g_pageSel = 0;
		}

		vTaskDelay( pdMS_TO_TICKS( 20 ) );
	}
}

static void vTaskCtrl( void * pvParameters )
{
	( void ) pvParameters;

	for( ;; )
	{
		/* 高温或倾斜报警，静音后不报警；DHT11 离线时温度无效，不参与高温判断 */
		g_buzzOn = ( !g_mute && ( ( g_dhtOk && g_temp10 >= g_alarmTemp10 ) || g_tilt >= TILT_ALARM ) ) ? 1 : 0;

		Wdg_Feed();
		vTaskDelay( pdMS_TO_TICKS( 200 ) );
	}
}

static void vTaskComm( void * pvParameters )
{
	uint8_t cnt = 0;
	( void ) pvParameters;

	for( ;; )
	{
		Proto_Poll();
		if( ++cnt >= 25 )			/* 20ms * 25 = 500ms 上报一次 */
		{
			cnt = 0;
			Proto_SendEnv( g_light, g_temp10, g_tilt, g_buzzOn,
			               g_dhtOk ? g_humi : 255, g_dhtOk ? g_dhtTemp : 127 );
		}
		vTaskDelay( pdMS_TO_TICKS( 20 ) );
	}
}

static void vTaskMusic( void * pvParameters )
{
	( void ) pvParameters;

	Song_Play( 0 );			/* 上电先播一遍 */
	for( ;; )
	{
		if( g_songReq )
		{
			g_songReq = 0;
			Song_Play( 0 );
		}
		else if( g_buzzOn )
		{
			Song_Tone( ALARM_HZ );		/* 报警：2kHz 间歇响 */
			vTaskDelay( pdMS_TO_TICKS( 120 ) );
			Song_Tone( 0 );
			vTaskDelay( pdMS_TO_TICKS( 120 ) );
		}
		else
		{
			vTaskDelay( pdMS_TO_TICKS( 50 ) );
		}
	}
}

static void vTaskParam( void * pvParameters )
{
	uint8_t u;
	int16_t a;
	uint16_t cnt;
	const uint16_t limit = PARAM_SAVE_MS / 200;
	( void ) pvParameters;

	u = g_mute; a = g_alarmTemp10;	/* 启动时先记下当前值 */
	cnt = limit;					/* 上电参数没变不写 Flash，变了才从 0 计时 */

	for( ;; )
	{
		if( g_mute != u || g_alarmTemp10 != a )
		{
			u = g_mute; a = g_alarmTemp10;
			cnt = 0;					/* 还在改，重新计时 */
		}
		else if( cnt < limit )
		{
			cnt++;
			if( cnt == limit )
			{
				if( !Param_Save() ) { cnt = 0; }	/* 存失败 2s 后重试 */
			}
		}
		vTaskDelay( pdMS_TO_TICKS( 200 ) );
	}
}

/* 第 0 页：主页（温度/湿度/光照/倾角/报警/静音/链路） */
static void ShowHome( void )
{
	int16_t t;

	/* 第 1 行：温度（0.1℃） */
	OLED_ShowCn( 1, 1, CN_WEN );
	OLED_ShowCn( 1, 3, CN_DU );
	OLED_ShowString( 1, 5, ":" );
	if( g_dhtOk )
	{
		t = g_temp10;
		OLED_ShowSignedNum( 1, 6, t / 10, 2 );
		OLED_ShowString( 1, 9, "." );
		OLED_ShowNum( 1, 10, ( t < 0 ? -t : t ) % 10, 1 );
		OLED_ShowString( 1, 11, "C     " );
	}
	else
	{
		OLED_ShowString( 1, 6, " --.-C     " );
	}

	/* 第 2 行：湿度、光照 */
	OLED_ShowCn( 2, 1, CN_SHI );
	OLED_ShowString( 2, 3, ":" );
	if( g_dhtOk ) { OLED_ShowNum( 2, 4, g_humi, 3 ); }
	else { OLED_ShowString( 2, 4, "---" ); }
	OLED_ShowString( 2, 7, "% " );
	OLED_ShowCn( 2, 9, CN_GUANG );
	OLED_ShowString( 2, 11, ":" );
	OLED_ShowNum( 2, 12, g_light, 3 );
	OLED_ShowString( 2, 15, "% " );

	/* 第 3 行：倾角、报警输出 */
	OLED_ShowCn( 3, 1, CN_QING );
	OLED_ShowCn( 3, 3, CN_JIAO );
	OLED_ShowString( 3, 5, ":" );
	OLED_ShowNum( 3, 6, g_tilt, 2 );
	OLED_ShowString( 3, 8, " " );
	OLED_ShowCn( 3, 9, CN_BAO );
	OLED_ShowCn( 3, 11, CN_JING );
	OLED_ShowString( 3, 13, ":" );
	OLED_ShowNum( 3, 14, g_buzzOn, 1 );
	OLED_ShowString( 3, 15, "  " );

	/* 第 4 行：静音、F103 链路 */
	OLED_ShowCn( 4, 1, CN_QUIET );
	OLED_ShowCn( 4, 3, CN_YIN );
	OLED_ShowString( 4, 5, ":" );
	OLED_ShowNum( 4, 6, g_mute, 1 );
	OLED_ShowString( 4, 7, " " );
	OLED_ShowCn( 4, 8, CN_LIAN );
	OLED_ShowCn( 4, 10, CN_LU );
	OLED_ShowString( 4, 12, ":" );
	OLED_ShowNum( 4, 13, g_link, 1 );
	OLED_ShowString( 4, 14, "   " );
}

/* 第 1 页：姿态页（倾角、MPU 状态、三轴加速度、DHT11 整数温湿度） */
static void ShowImu( void )
{
	OLED_ShowCn( 1, 1, CN_QING );
	OLED_ShowCn( 1, 3, CN_JIAO );
	OLED_ShowString( 1, 5, ":" );
	OLED_ShowNum( 1, 6, g_tilt, 2 );
	OLED_ShowString( 1, 8, " MPU:" );
	OLED_ShowString( 1, 13, g_mpuOk ? "OK" : "ER" );
	OLED_ShowString( 1, 15, "  " );

	OLED_ShowString( 2, 1, "AX:" );
	OLED_ShowSignedNum( 2, 4, g_accX, 4 );
	OLED_ShowString( 2, 9, " Y:" );
	OLED_ShowSignedNum( 2, 12, g_accY, 4 );

	OLED_ShowString( 3, 1, "AZ:" );
	OLED_ShowSignedNum( 3, 4, g_accZ, 5 );
	OLED_ShowString( 3, 10, "       " );

	OLED_ShowCn( 4, 1, CN_WEN );
	OLED_ShowCn( 4, 3, CN_DU );
	OLED_ShowString( 4, 5, ":" );
	if( g_dhtOk ) { OLED_ShowNum( 4, 6, g_dhtTemp, 2 ); }
	else { OLED_ShowString( 4, 6, "--" ); }
	OLED_ShowString( 4, 8, " " );
	OLED_ShowCn( 4, 9, CN_SHI );
	OLED_ShowCn( 4, 11, CN_DU );
	OLED_ShowString( 4, 13, ":" );
	if( g_dhtOk ) { OLED_ShowNum( 4, 14, g_humi, 2 ); }
	else { OLED_ShowString( 4, 14, "--" ); }
	OLED_ShowString( 4, 16, " " );
}

/* 第 2 页：参数页（报警温度带小数、静音/报警输出、参数序号、链路、光敏原始值） */
static void ShowParam( void )
{
	int16_t a = g_alarmTemp10;

	OLED_ShowCn( 1, 1, CN_BAO );
	OLED_ShowCn( 1, 3, CN_JING );
	OLED_ShowCn( 1, 5, CN_WEN );
	OLED_ShowCn( 1, 7, CN_DU );
	OLED_ShowString( 1, 9, ":" );
	OLED_ShowNum( 1, 10, a / 10, 2 );
	OLED_ShowString( 1, 12, "." );
	OLED_ShowNum( 1, 13, a % 10, 1 );
	OLED_ShowString( 1, 14, "C  " );

	OLED_ShowCn( 2, 1, CN_QUIET );
	OLED_ShowCn( 2, 3, CN_YIN );
	OLED_ShowString( 2, 5, ":" );
	OLED_ShowNum( 2, 6, g_mute, 1 );
	OLED_ShowString( 2, 7, " " );
	OLED_ShowCn( 2, 8, CN_BAO );
	OLED_ShowCn( 2, 10, CN_JING );
	OLED_ShowString( 2, 12, ":" );
	OLED_ShowNum( 2, 13, g_buzzOn, 1 );
	OLED_ShowString( 2, 14, "   " );

	OLED_ShowCn( 3, 1, CN_XU );
	OLED_ShowCn( 3, 3, CN_HAO );
	OLED_ShowString( 3, 5, ":" );
	OLED_ShowNum( 3, 6, g_paramSeq, 4 );
	OLED_ShowString( 3, 10, " " );
	OLED_ShowCn( 3, 11, CN_LIAN );
	OLED_ShowCn( 3, 13, CN_LU );
	OLED_ShowString( 3, 15, ":" );
	OLED_ShowNum( 3, 16, g_link, 1 );

	OLED_ShowCn( 4, 1, CN_GUANG );
	OLED_ShowCn( 4, 3, CN_ZHAO );
	OLED_ShowString( 4, 5, "ADC:" );
	OLED_ShowNum( 4, 9, g_lightRaw, 4 );
	OLED_ShowString( 4, 13, "    " );
}

static void vTaskDisplay( void * pvParameters )
{
	uint8_t last = 0xFF;
	( void ) pvParameters;

	for( ;; )
	{
		if( g_page != last )
		{
			last = g_page;
			OLED_Clear();				/* 换页清屏，避免上一页残留字符 */
		}

		if( g_page == 1 ) { ShowImu(); }
		else if( g_page == 2 ) { ShowParam(); }
		else { ShowHome(); }

		/* 选页模式：第 4 行覆盖成提示，显示当前页号；退出后各页自己重画第 4 行 */
		if( g_pageSel )
		{
			OLED_ShowCn( 4, 1, CN_XUAN );
			OLED_ShowCn( 4, 3, CN_YE );
			OLED_ShowString( 4, 5, ":" );
			OLED_ShowNum( 4, 6, g_page + 1, 1 );
			OLED_ShowString( 4, 7, "/3        " );
		}

		vTaskDelay( pdMS_TO_TICKS( 500 ) );
	}
}

int main( void )
{
	uint8_t v;
	int16_t ax, ay, az, gx, gy, gz;
	Delay_Init();			/* DWT 延时，必须在 I2C/OLED 之前 */

	OLED_Init();
	OLED_ShowString( 1, 1, "Gateway F407" );
	OLED_ShowString( 2, 1, "Booting..." );

	Sensor_Init();
	Dht_Init();
	Key_Init();
	Enc_Init();
	Uart_Init();
	Song_Init();

	Delay_ms( 150 );			/* MPU6050 上电约 100ms 后才能访问寄存器 */
	for( v = 0; v < 5 && !g_mpuOk; v++ )
	{
		MPU_Init();
		g_mpuId = MPU_GetID();
		if( MPU_ID_OK( g_mpuId ) ) { g_mpuOk = 1; }
		else { Delay_ms( 20 ); }
	}

	/* 上电姿态作为 0° 基准：板子斜放也不误报，之后偏离基准 >= TILT_ALARM 才报警 */
	if( g_mpuOk )
	{
		MPU_Read( &ax, &ay, &az, &gx, &gy, &gz );
		g_refX = ax; g_refY = ay; g_refZ = az;
	}

	g_temp10 = 0;
	g_humi = 255;
	g_dhtTemp = 127;
	g_dhtOk = 0;

	g_mute = 0;
	g_alarmTemp10 = TEMP_ALARM;
	g_link = 0;
	g_page = 0;
	g_pageSel = 0;

	Param_Load();			/* 有保存过的参数就覆盖上面的默认值 */

	Wdg_Init();

	OLED_Clear();

	xTaskCreate( vTaskSensor,  "Sensor",  256, NULL, 3, NULL );
	xTaskCreate( vTaskInput,   "Input",   192, NULL, 2, NULL );
	xTaskCreate( vTaskCtrl,    "Ctrl",    192, NULL, 2, NULL );
	xTaskCreate( vTaskComm,    "Comm",    256, NULL, 2, NULL );
	xTaskCreate( vTaskParam,   "Param",   192, NULL, 1, NULL );
	xTaskCreate( vTaskMusic,   "Music",   192, NULL, 1, NULL );
	xTaskCreate( vTaskDisplay, "Display", 256, NULL, 1, NULL );

	vTaskStartScheduler();

	/* 只有堆不够、调度器起不来才会走到这里 */
	while( 1 ) { }
}
