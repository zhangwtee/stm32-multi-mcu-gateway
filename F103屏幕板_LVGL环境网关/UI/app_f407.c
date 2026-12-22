/* app_f407.c —— 与 F407 采集控制板的串口收发
 * 帧格式：$内容* 后跟 \r\n
 *   $HELLO*                          F103 -> F407，每秒一次
 *   $ACK*                            F407 -> F103，收到 HELLO 后回
 *   $ENV,light,temp10,tilt,buzz,mute,humi,dhtTemp*
 *   $MUTE,0* / $MUTE,1*              F103 -> F407，报警静音关/开
 */
#include "sys.h"
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include "lvgl.h"
#include "ui_home.h"
#include "app_f407.h"

#define HELLO_PERIOD_MS  1000U
#define LINK_TIMEOUT_MS  3000U
#define RX_SIZE          128

static volatile u8 s_rx[RX_SIZE];
static volatile u8 s_head;
static volatile u8 s_tail;

static bool s_linked = false;
static u32  s_last_hello = 0;
static u32  s_last_rx = 0;

/* 最近一次 $ENV 的本地环境值，供历史记录按整点采样 */
static float s_envTemp = 0.0f;
static int   s_envHumi = 0;
static int   s_envLight = 0;
static bool  s_envOk = false;

static char s_buf[64];
static u8   s_len;
static bool s_in;

static void f407_send(const char *s)
{
    while (*s)
    {
        while (USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET);
        USART_SendData(USART2, (u8)*s++);
    }
}

static int next_int(char **p)
{
    int v = (int)strtol(*p, p, 10);
    if (**p == ',') (*p)++;
    return v;
}

static void handle_frame(char *s)
{
    if (strcmp(s, "ACK") == 0)
    {
        s_last_rx = lv_tick_get();
        if (!s_linked) { s_linked = true; ui_home_set_f407(true); }
    }
    else if (strncmp(s, "ENV,", 4) == 0)
    {
        char *q = s + 4;
        int light = next_int(&q);
        int temp10 = next_int(&q);
        (void)next_int(&q);             /* tilt */
        (void)next_int(&q);             /* buzz */
        int mute = next_int(&q);
        int humi = next_int(&q);
        int dhtTemp = next_int(&q);

        s_last_rx = lv_tick_get();
        if (!s_linked) { s_linked = true; ui_home_set_f407(true); }
        ui_home_set_mute(mute);         /* 静音状态以 F407 回显为准 */

        if (light < 0) light = 0;
        if (light > 100) light = 100;
        s_envLight = light;
        if (humi <= 100 && dhtTemp >= 0 && dhtTemp <= 80)
        {
            s_envTemp = (float)temp10 / 10.0f;
            s_envHumi = humi;
            s_envOk = true;
            ui_home_set_sensor(s_envTemp, humi, light);
        }
        else
        {
            s_envOk = false;                /* DHT11 无效：温/湿显示 --，光照照常刷新 */
            ui_home_clear_sensor();
            ui_home_set_light(light);
        }
    }
}

void app_f407_init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef us;
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_2;             /* USART2_TX */
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_3;             /* USART2_RX */
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &gpio);

    USART_StructInit(&us);
    us.USART_BaudRate = 9600;
    us.USART_WordLength = USART_WordLength_8b;
    us.USART_StopBits = USART_StopBits_1;
    us.USART_Parity = USART_Parity_No;
    us.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    us.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART2, &us);

    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);

    nvic.NVIC_IRQChannel = USART2_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 3;
    nvic.NVIC_IRQChannelSubPriority = 2;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    USART_Cmd(USART2, ENABLE);

    s_head = 0;
    s_tail = 0;
    s_linked = false;
    s_last_hello = 0;
    s_last_rx = 0;
    s_len = 0;
    s_in = false;
}

void app_f407_poll(void)
{
    u32 now = lv_tick_get();
    u8 c;

    if (now - s_last_hello >= HELLO_PERIOD_MS)
    {
        s_last_hello = now;
        f407_send("$HELLO*\r\n");
    }

    if (s_linked && now - s_last_rx > LINK_TIMEOUT_MS)
    {
        s_linked = false;
        s_envOk = false;
        ui_home_set_f407(false);
        ui_home_clear_sensor();
    }

    while (s_tail != s_head)
    {
        c = s_rx[s_tail];
        s_tail = (u8)((s_tail + 1) % RX_SIZE);

        if (c == '$')
        {
            s_in = true;
            s_len = 0;
        }
        else if (c == '*' && s_in)
        {
            s_buf[s_len] = '\0';
            s_in = false;
            handle_frame(s_buf);
        }
        else if (s_in)
        {
            if (s_len < sizeof(s_buf) - 1) s_buf[s_len++] = (char)c;
            else s_in = false;
        }
    }
}

void app_f407_mute(int on)
{
    f407_send(on ? "$MUTE,1*\r\n" : "$MUTE,0*\r\n");
}

bool app_f407_online(void)
{
    return s_linked;
}

void app_f407_get_env(float *temp, int *humi, int *light, bool *ok)
{
    if (temp)  *temp = s_envTemp;
    if (humi)  *humi = s_envHumi;
    if (light) *light = s_envLight;
    if (ok)    *ok = s_envOk;
}

void USART2_IRQHandler(void)
{
    u8 d;
    if (USART_GetITStatus(USART2, USART_IT_RXNE) != RESET)
    {
        d = (u8)USART_ReceiveData(USART2);
        {
            u8 next = (u8)((s_head + 1) % RX_SIZE);
            if (next != s_tail)
            {
                s_rx[s_head] = d;
                s_head = next;
            }
        }
    }
}
