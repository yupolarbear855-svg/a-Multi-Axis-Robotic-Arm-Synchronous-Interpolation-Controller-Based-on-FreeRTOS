// robot_core.h
#ifndef ROBOT_CORE_H
#define ROBOT_CORE_H

#include <stdint.h>

// 定义空间坐标
typedef struct {
    int32_t x;
    int32_t y;
    int32_t z;
} SpatialCoords_t;

// 定义指令队列的数据包
typedef struct {
    SpatialCoords_t target_pos;
} MotionCommand_t;

// 定义三个轴的同步位 (Event Group Bits)
#define BIT_GO_X ( 1 << 0 )
#define BIT_GO_Y ( 1 << 1 )
#define BIT_GO_Z ( 1 << 2 )
#define BIT_ALL_SYNC ( BIT_GO_X | BIT_GO_Y | BIT_GO_Z )

#endif