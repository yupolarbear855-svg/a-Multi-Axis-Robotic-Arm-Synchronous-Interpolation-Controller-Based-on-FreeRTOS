// main_blinky.c
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <event_groups.h>
#include <semphr.h>
#include <stdio.h>
#include "robot_core.h"

// ---------------------------------------------------------
// 硬件定义与驱动声明
// ---------------------------------------------------------
#define UART0_BASE       0x10000000
#define UART0_RBR        (*(volatile uint8_t *)(UART0_BASE + 0)) 
#define UART0_LSR        (*(volatile uint8_t *)(UART0_BASE + 5)) 
#define UART0_THR        (*(volatile uint8_t *)(UART0_BASE + 0))
#define LSR_RX_READY     0x01
#define LSR_THRE         0x20

extern void vSendString( const char * pcString );

// ---------------------------------------------------------
// 全局内核对象句柄
// ---------------------------------------------------------
QueueHandle_t xMotionQueue;
QueueHandle_t xCharQueue;
EventGroupHandle_t xSyncEventGroup;
SemaphoreHandle_t xPrintMutex;

// 全局轴当前状态
int32_t current_x = 0, target_x = 0;
int32_t current_y = 0, target_y = 0;
int32_t current_z = 0, target_z = 0;

// ---------------------------------------------------------
// 底层打印与回显函数 (线程安全)
// ---------------------------------------------------------

// 带有自动换行的字符串打印
void vSafePrint(const char *msg) {
    xSemaphoreTake(xPrintMutex, portMAX_DELAY);
    vSendString(msg);
    xSemaphoreGive(xPrintMutex);
}

// 单字符回显 (解决跳行问题)
void vSafeEchoChar(char c) {
    xSemaphoreTake(xPrintMutex, portMAX_DELAY);
    while ((UART0_LSR & LSR_THRE) == 0);
    UART0_THR = c;
    xSemaphoreGive(xPrintMutex);
}

// ---------------------------------------------------------
// 系统任务实现
// ---------------------------------------------------------

// 任务1：指令解析任务 (Parser)
void vCommandParserTask(void *pvParameters) {
    char buffer[64];
    int idx = 0;
    char c;
    MotionCommand_t cmd;
    char log_buf[128];

    vSafePrint("\r\n[System] Controller Ready. Enter: X100 Y50 Z20\r\n> ");

    for(;;) {
        if (xQueueReceive(xCharQueue, &c, portMAX_DELAY) == pdPASS) {
            vSafeEchoChar(c); // 实时回显用户输入的字符

            if (c == '\r' || c == '\n') {
                buffer[idx] = '\0'; 
                if (idx > 0) {
                    // 支持大小写不敏感解析
                    if (sscanf(buffer, " %*[xX]%ld %*[yY]%ld %*[zZ]%ld", 
                               &cmd.target_pos.x, &cmd.target_pos.y, &cmd.target_pos.z) == 3) {
                        sprintf(log_buf, "\r\n[Parser] New Target -> X:%ld Y:%ld Z:%ld\r\n", 
                                cmd.target_pos.x, cmd.target_pos.y, cmd.target_pos.z);
                        vSafePrint(log_buf);
                        xQueueSend(xMotionQueue, &cmd, portMAX_DELAY);
                    } else {
                        vSafePrint("\r\n[Error] Format Error! Try: X10 Y5 Z8\r\n");
                    }
                }
                idx = 0;
                vSafePrint("> ");
            } else if (idx < 63 && c != '\b') {
                buffer[idx++] = c;
            }
        }
    }
}

// 任务2：轨迹规划任务 (Planner)
void vTrajectoryPlannerTask(void *pvParameters) {
    MotionCommand_t cmd;
    char log_buf[128];

    for(;;) {
        if (xQueueReceive(xMotionQueue, &cmd, portMAX_DELAY) == pdPASS) {
            vSafePrint("[Planner] Interpolating Path...\r\n");
            target_x = cmd.target_pos.x;
            target_y = cmd.target_pos.y;
            target_z = cmd.target_pos.z;

            while (current_x != target_x || current_y != target_y || current_z != target_z) {
                vTaskDelay(pdMS_TO_TICKS(10)); // 步进节奏
                vSafePrint("\r\n--- Tick: Syncing All Axes ---\r\n");
                xEventGroupSetBits(xSyncEventGroup, BIT_ALL_SYNC);
            }
            vSafePrint("[Planner] Target Reached.\r\n");
        }
    }
}

// 任务3：轴驱动仿真任务 (Motor Axis)
void vAxisMotorTask(void *pvParameters) {
    int axis_id = (int)pvParameters;
    EventBits_t wait_bit;
    int32_t *cur, *tgt;
    char name;
    char log_buf[64];

    if (axis_id == 0)      { wait_bit = BIT_GO_X; cur = &current_x; tgt = &target_x; name = 'X'; }
    else if (axis_id == 1) { wait_bit = BIT_GO_Y; cur = &current_y; tgt = &target_y; name = 'Y'; }
    else                   { wait_bit = BIT_GO_Z; cur = &current_z; tgt = &target_z; name = 'Z'; }

    for(;;) {
        xEventGroupWaitBits(xSyncEventGroup, wait_bit, pdTRUE, pdFALSE, portMAX_DELAY);
        if (*cur < *tgt) {
            (*cur)++;
            sprintf(log_buf, "[Axis %c] Step Forward: %ld\r\n", name, *cur);
            vSafePrint(log_buf);
        } else if (*cur > *tgt) {
            (*cur)--;
            sprintf(log_buf, "[Axis %c] Step Backward: %ld\r\n", name, *cur);
            vSafePrint(log_buf);
        }
    }
}

// 任务4：模拟 UART 接收中断 (网关)
void vUARTReceiverTask(void *pvParameters) {
    for(;;) {
        if (UART0_LSR & LSR_RX_READY) {
            char c = UART0_RBR; 
            xQueueSend(xCharQueue, &c, 0); 
        }
        vTaskDelay(pdMS_TO_TICKS(10)); 
    }
}

// ---------------------------------------------------------
// 系统入口
// ---------------------------------------------------------
void main_blinky( void ) {
    xPrintMutex = xSemaphoreCreateMutex();
    xMotionQueue = xQueueCreate(5, sizeof(MotionCommand_t));
    xCharQueue = xQueueCreate(32, sizeof(char));
    xSyncEventGroup = xEventGroupCreate();

    vSendString("=========================================\r\n");
    vSendString(" FreeRTOS Robot Arm Controller (Sim)     \r\n");
    vSendString(" System Version: 1.0.2                   \r\n");
    vSendString("=========================================\r\n");

    if (xPrintMutex && xMotionQueue && xSyncEventGroup && xCharQueue) {
        // 创建任务，严格分配优先级
        xTaskCreate(vUARTReceiverTask,    "UART_RX", 256,  NULL,      4, NULL); // 最高优先级模拟中断
        xTaskCreate(vAxisMotorTask,       "AxisX",   512,  (void*)0,  3, NULL); // 物理同步层
        xTaskCreate(vAxisMotorTask,       "AxisY",   512,  (void*)1,  3, NULL);
        xTaskCreate(vAxisMotorTask,       "AxisZ",   512,  (void*)2,  3, NULL);
        xTaskCreate(vTrajectoryPlannerTask,"Planner", 1024, NULL,      2, NULL); // 数学计算层
        xTaskCreate(vCommandParserTask,   "Parser",  512,  NULL,      1, NULL); // 交互层

        vTaskStartScheduler();
    }
    for(;;); 
}