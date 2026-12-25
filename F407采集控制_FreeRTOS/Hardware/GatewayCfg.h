#ifndef GATEWAY_CFG_H
#define GATEWAY_CFG_H

/* 环境网关 F407VG 采集控制板 —— 引脚与参数配置
 *
 * 接线（F407VG 100 脚）：
 *   OLED      PB8=SCL  PB9=SDA        软件 I2C（引脚在 OLED.c 里）
 *   MPU6050   PC0=SCL  PC1=SDA        软件 I2C
 *   光敏 AO   PA0                     ADC1_IN0
 *   DHT11     PA4                     单总线温湿度
 *   串口      PA9=TX  PA10=RX          USART1，接 F103 屏幕板，9600 8N1
 *   编码器    PE1=S1(A相)  PE2=S2(B相) 两相下降沿中断（模块标 S1/S2；方向反可对调）
 *   按键      PE0                      接编码器 KEY（SW），按下接地
 *   无源蜂鸣器 PA8                    外接无源蜂鸣器接 PA8；TIM1_CH1 PWM（原理图原设计经 Q1 驱动 BUZZER1，实物 BUZZER1 未焊）
 */

/* ---------- MPU6050 软件 I2C ---------- */
#define MPU_I2C_RCC     RCC_AHB1Periph_GPIOC
#define MPU_SCL_PORT    GPIOC
#define MPU_SCL_PIN     GPIO_Pin_0
#define MPU_SDA_PORT    GPIOC
#define MPU_SDA_PIN     GPIO_Pin_1

/* ---------- 光敏 ADC ---------- */
#define LIGHT_PORT      GPIOA
#define LIGHT_PIN       GPIO_Pin_0
#define LIGHT_CH        ADC_Channel_0

/* 光敏：AO 原始值 0~4095。遮住/手电照看 g_light，方向反了把 LIGHT_INVERT 改 1 */
#define LIGHT_INVERT    0

/* ---------- DHT11 温湿度（单总线） ---------- */
#define DHT_RCC         RCC_AHB1Periph_GPIOA
#define DHT_PORT        GPIOA
#define DHT_PIN         GPIO_Pin_4
#define DHT_PERIOD      2000    /* 采样间隔 ms，DHT11 要求 >=1s */

/* 无源蜂鸣器报警音（与放歌共用 PA8/TIM1_CH1） */
#define ALARM_HZ        2000


/* ---------- 串口（与 F103 屏幕板通信，帧格式见 环境网关/通信协议_F407_F103.md） ---------- */
#define UART_PORT       GPIOA
#define UART_RCC        RCC_AHB1Periph_GPIOA
#define UART_TX_PIN     GPIO_Pin_9
#define UART_TX_SRC     GPIO_PinSource9
#define UART_RX_PIN     GPIO_Pin_10
#define UART_RX_SRC     GPIO_PinSource10
#define UART_AF         GPIO_AF_USART1
#define UART_BAUD       9600
#define LINK_TIMEOUT_MS 3000    /* 超过这么久没收到 $HELLO* 判 F103 掉线 */

/* ---------- 按键（KY-040 自带的 SW 脚，按下接地） ---------- */
#define KEY_RCC         RCC_AHB1Periph_GPIOE
#define KEY_PORT        GPIOE
#define KEY_PIN         GPIO_Pin_0

/* ---------- 旋转编码器（模块标 KEY/S1/S2；S1=A 相 PE1，S2=B 相 PE2，KEY=PE0） ---------- */
#define ENC_RCC         RCC_AHB1Periph_GPIOE
#define ENC_PORT        GPIOE
#define ENC_A_PIN       GPIO_Pin_1
#define ENC_B_PIN       GPIO_Pin_2
#define ENC_A_SRC       GPIO_PinSource1
#define ENC_B_SRC       GPIO_PinSource2
#define ENC_STEP_TEMP   5       /* 编码器每格调报警温度 0.5℃ */


/* ---------- 无源蜂鸣器（PA8 / TIM1_CH1；实物用外接蜂鸣器接 PA8） ----------
 * 工创赛控制板原理图上 BUZZER1 的驱动三极管 Q1 基极经 R15 接 PA8，不是 PB6；
 * 实物板 BUZZER1 未焊，外接无源蜂鸣器改接到 PA8（另一脚 GND）。
 * PB6/PB9 留给了板载 U5 EEPROM 的 SCL/SDA，不能再拿 PB6 做蜂鸣器，
 * 否则 PB6 的 PWM 会当时钟去打扰 U5，并干扰共用 PB9 的 OLED SDA。 */
#define SONG_RCC        RCC_AHB1Periph_GPIOA
#define SONG_PORT       GPIOA
#define SONG_PIN        GPIO_Pin_8
#define SONG_PIN_SRC    GPIO_PinSource8
#define SONG_AF         GPIO_AF_TIM1
#define SONG_TIM        TIM1
#define SONG_TIM_RCC    RCC_APB2Periph_TIM1
#define SONG_PSC        (168 - 1)   /* TIM1 时钟 168MHz /168 = 1MHz，ARR 按 1MHz/频率 算 */
#define SONG_BEAT_MS    200         /* 一拍时长 ms */

/* ---------- 参数掉电保存 ---------- */
#define PARAM_SAVE_MS   2000    /* 参数变化停止这么久后写一次 Flash */

/* ---------- 独立看门狗 ---------- */
#define WDG_ENABLE      1       /* 调试断点被复位时可改 0 */
#define WDG_RELOAD      2500    /* LSI 32kHz/64=500Hz，约 5s 超时，留足擦 Flash 的时间 */

/* ---------- 运行时报警温度可调范围 ---------- */
#define ALARM_TEMP_MIN  200     /* 20.0℃ */
#define ALARM_TEMP_MAX  500     /* 50.0℃：DHT11 量程上限，再高永远触发不了 */

/* ---------- 报警阈值（按需改） ---------- */
#define TEMP_ALARM      350     /* 0.1℃：报警温度初始值，运行时可用编码器调 */
#define TILT_ALARM      45      /* 倾角阈值 °：相对上电时姿态的夹角 >= 45° 蜂鸣器报警 */

#endif
