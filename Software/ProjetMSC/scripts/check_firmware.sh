#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
FW_DIR="$ROOT_DIR/Software/ProjetMSC"
APP_DIR="$FW_DIR/App"
TESTS_DIR="$FW_DIR/tests"

fail() {
  echo "[FAIL] $1" >&2
  exit 1
}

pass() {
  echo "[PASS] $1"
}

# 1. Host Linux unit tests (-Wall -Wextra -Werror)
make -C "$TESTS_DIR" test
pass "Host unit tests"

# 2. Pure C11 isolation in host-testable modules
PURE_DIRS=()
for d in drivers motion cli astro proto; do
  if [[ -d "$APP_DIR/$d" ]]; then
    PURE_DIRS+=("$APP_DIR/$d")
  fi
done
if (( ${#PURE_DIRS[@]} > 0 )); then
  if grep -rnE '#[[:space:]]*include[[:space:]]*[<"](main\.h|FreeRTOS\.h|task\.h|queue\.h|semphr\.h|stm32h7xx[^>"]*)[>"]' "${PURE_DIRS[@]}"; then
    fail "HAL/FreeRTOS header included in pure C11 module"
  fi
fi
pass "Pure C11 isolation (drivers/motion/cli/astro/proto)"

# 3. Zero dynamic allocation in runtime App/
if grep -rnE '\b(malloc|calloc|realloc|free)[[:space:]]*\(' --include='*.c' --include='*.h' "$APP_DIR"; then
  fail "Dynamic memory allocation call found in App/"
fi
pass "Zero runtime malloc/free in App/"

# 4. Avoid float printf specifiers under --specs=nano.specs
if grep -rnE '"[^"]*%[0-9.*+-]*[lL]?[fFeEgG][^"]*"' --include='*.c' --include='*.h' "$APP_DIR"; then
  fail "Floating-point printf specifier found in App/ (nano.specs active)"
fi
pass "No float printf specifiers in App/"

# 5. Exclusive IWDG1 ownership (DiagLogTask only)
IWDG_HITS="$(grep -rlE '\bHAL_IWDG_Refresh[[:space:]]*\(' --include='*.c' "$APP_DIR" || true)"
if [[ -n "$IWDG_HITS" && "$IWDG_HITS" != "$APP_DIR/tasks/task_diag_log.c" ]]; then
  echo "$IWDG_HITS" >&2
  fail "HAL_IWDG_Refresh must only be called from App/tasks/task_diag_log.c"
fi
pass "Exclusive IWDG1 ownership (DiagLogTask)"

# 6. Exclusive RTC ownership (SupervisorTask + bsp_rtc)
RTC_HITS="$(grep -rlE '\bBSP_RTC_SetUtc[[:space:]]*\(' --include='*.c' --include='*.h' "$APP_DIR" | sort || true)"
while IFS= read -r hit; do
  [[ -z "$hit" ]] && continue
  case "$hit" in
    "$APP_DIR/tasks/task_supervisor.c"|"$APP_DIR/bsp/bsp_rtc.c"|"$APP_DIR/bsp/bsp_rtc.h")
      ;;
    *)
      echo "$hit" >&2
      fail "BSP_RTC_SetUtc must only be called from SupervisorTask"
      ;;
  esac
done <<< "$RTC_HITS"
pass "Exclusive RTC ownership (SupervisorTask)"

# 7. Guard known CubeMX timebase regression (SysTick_IRQn -> TIM6_DAC_IRQn)
TIMEBASE_FILE="$FW_DIR/Core/Src/stm32h7xx_hal_timebase_tim.c"
if grep -n 'SysTick_IRQn' "$TIMEBASE_FILE"; then
  fail "SysTick_IRQn found in stm32h7xx_hal_timebase_tim.c (expected TIM6_DAC_IRQn)"
fi
pass "TIM6 HAL timebase IRQ guard"

# 8. Guard RAM_D2 DMA buffer section retention
LD_FILE="$FW_DIR/STM32H723xG_flash.ld"
if ! grep -q 'KEEP(\*(\.dma_buf))' "$LD_FILE"; then
  fail "Missing KEEP(*(.dma_buf)) in STM32H723xG_flash.ld"
fi
pass "RAM_D2 .dma_buf KEEP guard"

# 9. No leftover temporary debug tags
if grep -rn '\[DEBUG-' --include='*.c' --include='*.h' "$APP_DIR" "$TESTS_DIR"; then
  fail "Temporary [DEBUG-...] instrumentation found"
fi
pass "No leftover [DEBUG-...] tags"

echo "ALL FIRMWARE CHECKS PASSED"
