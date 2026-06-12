#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/sensor.h>
#include <stdio.h>
#include <stdlib.h>


// ADC
#define ADC_RESOLUTION 12
#define ADC_GAIN ADC_GAIN_1
#define ADC_REFERENCE ADC_REF_INTERNAL
#define ADC_ACQUISITION_TIME ADC_ACQ_TIME_DEFAULT
#define ADC_CHANNEL_ID 0
#define ADC_VREF_MV 3300
static int16_t sample_buffer;
const struct device *adc_dev = DEVICE_DT_GET(DT_NODELABEL(adc0));

// Acelerômetro
const struct device *accel_dev = DEVICE_DT_GET(DT_NODELABEL(mma8451q));

// Botão com Interrupção
#define BUTTON_NODE DT_NODELABEL(user_button_0)
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(BUTTON_NODE, gpios);
static struct gpio_callback button_cb_data;

// Variavel global de estado
// false = Modo ADC | true = Modo Completo
volatile bool modo_completo = false; 


// THREAD 1: ADC (Executa a cada 500 ms)

void adc_thread_fn(void *arg1, void *arg2, void *arg3) {
    if (!device_is_ready(adc_dev)) {
        printk("Erro: ADC nao esta pronto\n");
        return;
    }

    struct adc_channel_cfg channel_cfg = {
        .gain = ADC_GAIN,
        .reference = ADC_REFERENCE,
        .acquisition_time = ADC_ACQUISITION_TIME,
        .channel_id = ADC_CHANNEL_ID,
        .differential = 0,
    };
    adc_channel_setup(adc_dev, &channel_cfg);

    struct adc_sequence sequence = {
        .channels = BIT(ADC_CHANNEL_ID),
        .buffer = &sample_buffer,
        .buffer_size = sizeof(sample_buffer),
        .resolution = ADC_RESOLUTION,
    };

    while (1) {
        int err = adc_read(adc_dev, &sequence);
        if (err == 0) {
            int32_t mv = sample_buffer;
            adc_raw_to_millivolts(ADC_VREF_MV, ADC_GAIN, ADC_RESOLUTION, &mv);
            printk("[ADC] Valor lido: %d raw -> %d mV\n", sample_buffer, mv);
        }
        // Dorme por 500ms e cede o processador para outras threads
        k_msleep(500);
    }
}


// THREAD 2: ACELERÔMETRO (Executa a cada 1000 ms)

void accel_thread_fn(void *arg1, void *arg2, void *arg3) {
    if (!device_is_ready(accel_dev)) {
        printk("Erro: Acelerometro nao esta pronto\n");
        return;
    }

    struct sensor_value accel_x, accel_y, accel_z;

    while (1) {
        // Só faz a leitura e imprime se estiver no Modo Completo
        if (modo_completo) {
            sensor_sample_fetch(accel_dev);
            sensor_channel_get(accel_dev, SENSOR_CHAN_ACCEL_X, &accel_x);
            sensor_channel_get(accel_dev, SENSOR_CHAN_ACCEL_Y, &accel_y);
            sensor_channel_get(accel_dev, SENSOR_CHAN_ACCEL_Z, &accel_z);

            printk("[ACCEL] X: %d.%06d, Y: %d.%06d, Z: %d.%06d\n",
                   accel_x.val1, abs(accel_x.val2),
                   accel_y.val1, abs(accel_y.val2),
                   accel_z.val1, abs(accel_z.val2));
        }
        // Dorme por 1000ms
        k_msleep(1000);
    }
}


// TRATADOR DE INTERRUPÇÃO DO BOTÃO

void button_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins) {
    modo_completo = !modo_completo; // Altera o modo
    printk("\n=======================================\n");
    printk(" MODO ALTERADO PARA: %s\n", modo_completo ? "COMPLETO (ADC + Accel)" : "ADC");
    printk("=======================================\n\n");
}


// DEFINIÇÃO DAS THREADS NO KERNEL DO ZEPHYR

#define STACK_SIZE 1024
#define PRIORITY 5 // Prioridades iguais inicialmente

K_THREAD_DEFINE(adc_tid, STACK_SIZE, adc_thread_fn, NULL, NULL, NULL, PRIORITY, 0, 0);
K_THREAD_DEFINE(accel_tid, STACK_SIZE, accel_thread_fn, NULL, NULL, NULL, PRIORITY, 0, 0);


// MAIN

int main(void) {
    // Configurando o botão com Pull-up interno e interrupção na borda de descida (quando aperta)
    gpio_pin_configure_dt(&button, GPIO_INPUT | GPIO_PULL_UP);
    gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_FALLING);
    gpio_init_callback(&button_cb_data, button_isr, BIT(button.pin));
    gpio_add_callback(button.port, &button_cb_data);

    printk("Sistema Iniciado! Modo atual: ADC\n");
    
    // A main thread "dorme", pois as outras threads estão trabalhando
    while(1) {
        k_sleep(K_FOREVER);
    }
    return 0;
}