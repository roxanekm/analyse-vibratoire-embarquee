// Une seule trame RPMsg peut être en cours de traitement
// Seulement RxTask appelle OpenAMP. Le callback copie le message avant son retour
#include "resultat.h"
static TaskHandle_t dsp_av;
static StaticTask_t dsp_control;
static StackType_t dsp_stack[768];
static AvState state_av;
static uint8_t frame_av[AV_SIZE];
static volatile unsigned pending_av, accepted_av;
static volatile uint32_t rejected_av, tx_errors_av, overrun_av;
static TaskHandle_t rx_av, check_av, assemble_av;
static StaticTask_t control_av[3];
static StackType_t rx_stack[384], check_stack[256], assemble_stack[256];

void av_mesure_piles(uint32_t *piles) {
    piles[0] = sizeof(StackType_t) * uxTaskGetStackHighWaterMark(rx_av);

    piles[1] = sizeof(StackType_t) * uxTaskGetStackHighWaterMark(check_av);

    piles[2] = sizeof(StackType_t) * uxTaskGetStackHighWaterMark(assemble_av);

    piles[3] = sizeof(StackType_t) * uxTaskGetStackHighWaterMark(dsp_av);
}

void virt_UART0_cb0(VIRT_UART_HandleTypeDef *huart) {
    if (pending_av) {
        ++overrun_av;
        return;
    }
    if (huart->RxXferSize != AV_SIZE) {
        ++rejected_av;
        return;
    }
    memcpy(frame_av, huart->pRxBuffPtr, AV_SIZE);
    pending_av = 1;
}
static void RxTask(void *arg) {
    (void)arg;
    for (;;) {
        OPENAMP_check_for_message();
        if (!pending_av) {
            vTaskDelay(1);
            continue;
        }
        accepted_av = 0;
        xTaskNotifyGive(check_av);
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!accepted_av)
            ++rejected_av;
        else if (VIRT_UART_Transmit(&virtUART0, frame_av, AV_SIZE) != VIRT_UART_OK)
            ++tx_errors_av;
        pending_av = 0;
    }
}
static void ValidateTask(void *arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (av_valid(frame_av, AV_SIZE))
            xTaskNotifyGive(assemble_av);
        else
            xTaskNotifyGive(rx_av);
    }
}
// Sur le dernier bloc, RxTask attend la fin du calcul DSP avant de répondre
static void DspTask(void *arg) {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    __DSB();
    __ISB();
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        av_resultat(&state_av, frame_av);
        xTaskNotifyGive(rx_av);
    }
}
static void AssembleTask(void *arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        accepted_av = av_append(&state_av, frame_av);
        if (accepted_av && !state_av.next) {
            BSP_LED_Toggle(LED5);
            xTaskNotifyGive(dsp_av);
            continue;
        }
        xTaskNotifyGive(rx_av);
    }
}
static void av_start(void) {
    dsp_av = xTaskCreateStatic(DspTask, "DSP", 768, NULL, 2, dsp_stack, &dsp_control);
    assemble_av =
        xTaskCreateStatic(AssembleTask, "Assemble", 256, NULL, 3, assemble_stack, &control_av[2]);
    check_av =
        xTaskCreateStatic(ValidateTask, "Validate", 256, NULL, 4, check_stack, &control_av[1]);
    rx_av = xTaskCreateStatic(RxTask, "Rx", 384, NULL, 5, rx_stack, &control_av[0]);
    if (!dsp_av || !rx_av || !check_av || !assemble_av)
        Error_Handler();
}

/* Check des débordements de pile*/

static volatile uint32_t stack_overflow_detected = 0;
static TaskHandle_t volatile faulty_task = NULL;

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    (void)pcTaskName;

    taskDISABLE_INTERRUPTS();

    stack_overflow_detected = 1;
    faulty_task = xTask;

    for (;;) {
        __NOP();
    }
}
