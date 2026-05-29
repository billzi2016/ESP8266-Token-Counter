#pragma once

#include "types.h"

// 初始化执行器相关的 GPIO，并把所有输出先拉到安全低电平。
void initializeActuators();

// 把“累计 token 总量”转换成“待执行机械脉冲队列”。
//
// 为什么一定要排队：
// 机械计度器承受不了瞬间连续击打，必须把 token 增量拆成安全节拍的脉冲。
void updatePulseQueue(ActuatorState& actuatorState, unsigned long long totalTokens);

// 按照线圈安全限制释放脉冲。
// 任何一次调用最多只推进当前脉冲状态，不会粗暴地一次性清空队列。
void servicePulseQueue(ActuatorState& actuatorState);

// 根据当前 burn rate 更新红灯闪烁节奏。
void serviceLed(ActuatorState& actuatorState, const MeterStatus& meterStatus);
