/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "board_port.h"
#include "io.h"
#include "screen.h"

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for screen */
osThreadId_t screenHandle;
const osThreadAttr_t screen_attributes = {
  .name = "screen",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for report */
osThreadId_t reportHandle;
const osThreadAttr_t report_attributes = {
  .name = "report",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityHigh,
};
/* Definitions for input */
osThreadId_t inputHandle;
const osThreadAttr_t input_attributes = {
  .name = "input",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};
/* Definitions for presses */
osMessageQueueId_t pressesHandle;
const osMessageQueueAttr_t presses_attributes = {
  .name = "presses"
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartScreen(void *argument);
void StartReport(void *argument);
void StartInput(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* Hook prototypes */
void vApplicationIdleHook(void);
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName);
void vApplicationMallocFailedHook(void);

/* USER CODE BEGIN 2 */
/** @brief No task has anything to do: the core sleeps until the next interrupt. */
void vApplicationIdleHook( void )
{
  __WFI();
}
/* USER CODE END 2 */

/* USER CODE BEGIN 4 */
/** @brief A task outgrew its stack, so its data can no longer be trusted: stop with the red LED on. */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName)
{
  UNUSED(xTask);
  UNUSED(pcTaskName);
  Error_Handler();
}
/* USER CODE END 4 */

/* USER CODE BEGIN 5 */
/** @brief The kernel's heap could not hold a task or the queue: stop with the red LED on. */
void vApplicationMallocFailedHook(void)
{
  Error_Handler();
}
/* USER CODE END 5 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of presses */
  pressesHandle = osMessageQueueNew (4, sizeof(uint32_t), &presses_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of screen */
  screenHandle = osThreadNew(StartScreen, NULL, &screen_attributes);

  /* creation of report */
  reportHandle = osThreadNew(StartReport, NULL, &report_attributes);

  /* creation of input */
  inputHandle = osThreadNew(StartInput, NULL, &input_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartScreen */
/**
  * @brief  Draws the Scenes. The lowest of the three: one drawing can take 34 ms, and the other
  *         two cut in whenever their millisecond comes.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartScreen */
void StartScreen(void *argument)
{
  /* USER CODE BEGIN StartScreen */
  UNUSED(argument);
  uint32_t began;
  /* Infinite loop */
  for(;;)
  {
    while (osMessageQueueGet(pressesHandle, &began, NULL, 0) == osOK)
      screen_press(began);
    screen_step();
    osDelay(1);
  }
  /* USER CODE END StartScreen */
}

/* USER CODE BEGIN Header_StartReport */
/**
* @brief Reports to the App and restarts the DAC after an underrun. The highest: the App counts
*        on a STATUS every 20 ms.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartReport */
void StartReport(void *argument)
{
  /* USER CODE BEGIN StartReport */
  UNUSED(argument);
  /* Infinite loop */
  for(;;)
  {
    board_port_report();
    osDelay(1);
  }
  /* USER CODE END StartReport */
}

/* USER CODE BEGIN Header_StartInput */
/**
* @brief Reads the USER button every millisecond and the gyroscope every tenth.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartInput */
void StartInput(void *argument)
{
  /* USER CODE BEGIN StartInput */
  UNUSED(argument);
  /* The tilt is a sum over time, so a late turn must not shift the ones after it: wait for a given
   * tick, not for a length of time. */
  uint32_t tick = osKernelGetTickCount(), began;
  /* Infinite loop */
  for(;;)
  {
    /* A press waits in the queue while a frame is drawn. */
    if (io_sample(&began))
      osMessageQueuePut(pressesHandle, &began, 0, 0);
    osDelayUntil(++tick);
  }
  /* USER CODE END StartInput */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

