#include "actuators.h"

#include <Arduino.h>

#include "constants.h"

namespace {

void startPulse(ActuatorState& actuatorState) {
  // 双极性交替驱动：每次脉冲都反转一次极性，模拟机械计度器原本的步进方式。
  actuatorState.pulseActive = true;
  actuatorState.pulseStartedAt = millis();
  actuatorState.pulsePolarityHigh = !actuatorState.pulsePolarityHigh;

  if (actuatorState.pulsePolarityHigh) {
    digitalWrite(PIN_L298N_IN1, HIGH);
    digitalWrite(PIN_L298N_IN2, LOW);
  } else {
    digitalWrite(PIN_L298N_IN1, LOW);
    digitalWrite(PIN_L298N_IN2, HIGH);
  }
}

void stopPulse(ActuatorState& actuatorState) {
  // 每次脉冲结束后，必须把 H 桥两端都拉低。
  // 如果让线圈持续带电，L298N 和表内线圈都可能很快发热甚至损坏。
  digitalWrite(PIN_L298N_IN1, LOW);
  digitalWrite(PIN_L298N_IN2, LOW);

  actuatorState.pulseActive = false;
  actuatorState.pulseEndedAt = millis();

  if (actuatorState.pendingPulses > 0) {
    actuatorState.pendingPulses--;
  }
}

unsigned long ledIntervalForRate(float ratePerSec, bool isGenerating) {
  if (!isGenerating) {
    // 不在生成态时，红灯必须熄灭，而不是保留上一次闪烁状态。
    return 0;
  }

  // 这里采用分段映射而不是线性映射。
  // 原因是人的肉眼对闪烁频率感知并不线性，分段更容易调出明显层次感。
  if (ratePerSec <= 100) {
    return 500;
  }
  if (ratePerSec <= 300) {
    return 250;
  }
  if (ratePerSec <= 800) {
    return 125;
  }
  return 60;
}

}  // namespace

void initializeActuators() {
  // 先设输出模式，再全部拉低，避免上电浮动误触发线圈。
  pinMode(PIN_L298N_IN1, OUTPUT);
  pinMode(PIN_L298N_IN2, OUTPUT);
  pinMode(PIN_PANEL_LED, OUTPUT);

  digitalWrite(PIN_L298N_IN1, LOW);
  digitalWrite(PIN_L298N_IN2, LOW);
  digitalWrite(PIN_PANEL_LED, LOW);
}

void updatePulseQueue(ActuatorState& actuatorState, unsigned long long totalTokens) {
  if (!actuatorState.hasSeenFirstTotal) {
    // 第一次拿到总量时只建立基准，不立即触发机械动作。
    actuatorState.hasSeenFirstTotal = true;
    actuatorState.lastSeenTotalTokens = totalTokens;
    actuatorState.tokenRemainder = 0;
    return;
  }

  if (totalTokens < actuatorState.lastSeenTotalTokens) {
    // 如果服务端累计总量被清零或回退，丢弃旧增量历史，
    // 否则会错误地产生一大串“补账脉冲”。
    actuatorState.lastSeenTotalTokens = totalTokens;
    actuatorState.tokenRemainder = 0;
    return;
  }

  const unsigned long long delta = totalTokens - actuatorState.lastSeenTotalTokens;
  actuatorState.lastSeenTotalTokens = totalTokens;
  actuatorState.tokenRemainder += delta;

  const unsigned long long newPulses = actuatorState.tokenRemainder / TOKENS_PER_PULSE;
  actuatorState.tokenRemainder = actuatorState.tokenRemainder % TOKENS_PER_PULSE;

  if (newPulses > 0) {
    // 把完整换算出来的脉冲数压进队列，余数继续留到下次累计。
    actuatorState.pendingPulses += static_cast<unsigned long>(newPulses);
  }
}

void servicePulseQueue(ActuatorState& actuatorState) {
  const unsigned long now = millis();

  if (actuatorState.pulseActive) {
    if (now - actuatorState.pulseStartedAt >= PULSE_ON_MS) {
      // 单次通电时间已经达到上限，立刻断电脱离当前脉冲。
      stopPulse(actuatorState);
    }
    return;
  }

  if (actuatorState.pendingPulses == 0) {
    return;
  }

  if (now - actuatorState.pulseEndedAt < PULSE_GAP_MS) {
    // 机械结构需要复位时间，线圈也需要冷却窗口，所以这里必须限速。
    return;
  }

  startPulse(actuatorState);
}

void serviceLed(ActuatorState& actuatorState, const MeterStatus& meterStatus) {
  const unsigned long interval = ledIntervalForRate(meterStatus.ratePerSec, meterStatus.isGenerating);
  if (interval == 0) {
    actuatorState.ledState = false;
    digitalWrite(PIN_PANEL_LED, LOW);
    return;
  }

  const unsigned long now = millis();
  if (now - actuatorState.ledToggledAt >= interval) {
    // 只有走到下一次节拍点时才翻转 LED，避免 loop() 速度影响闪烁节奏。
    actuatorState.ledToggledAt = now;
    actuatorState.ledState = !actuatorState.ledState;
    digitalWrite(PIN_PANEL_LED, actuatorState.ledState ? HIGH : LOW);
  }
}
