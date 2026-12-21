// Reloj desde el cristal de 8 MHz (PH0/PH1) para que el USB sea estable.
// El core genérico usa el HSI, que no tiene la precisión que pide USB.
// Si el cristal no arranca, se queda con el HSI como LAZARUS.
#include <Arduino.h>

extern "C" void SystemClock_Config(void) {
  RCC_OscInitTypeDef osc = {};
  RCC_ClkInitTypeDef clk = {};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState       = RCC_HSE_ON;
  osc.PLL.PLLState   = RCC_PLL_ON;
  osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLM = 4;              // 8 MHz / 4 = 2 MHz
  osc.PLL.PLLN = 168;            // 336 MHz VCO
  osc.PLL.PLLP = RCC_PLLP_DIV2;  // 168 MHz SYSCLK
  osc.PLL.PLLQ = 7;              // 48 MHz USB
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    osc.HSEState            = RCC_HSE_OFF;
    osc.HSIState            = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM            = 8;  // 16 MHz / 8
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();
  }

  clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                       RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV4;
  clk.APB2CLKDivider = RCC_HCLK_DIV2;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5) != HAL_OK) Error_Handler();
}
