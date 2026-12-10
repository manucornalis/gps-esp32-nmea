#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"

//  LEDs (3 estados)
// LEDs en pines GPIO seguros
#define LED_SOLICITUD   GPIO_NUM_5   // LED 1: Confirmación de solicitud
#define LED_BUSQUEDA    GPIO_NUM_8   // LED 2: Indicador de proceso
#define LED_ENCONTRADO  GPIO_NUM_4   // LED 3: Información encontrada

//GPS por UART1
// UART1 dedicado al GPS (solo RX)
#define GPS_UART        UART_NUM_1
#define GPS_RX_PIN      GPIO_NUM_6   // RX ESP <- TX GPS
#define BUF_SIZE        1024

// Consola por UART0 (USB)
#define CONSOLE_UART    UART_NUM_0

#define LED_ON   0   // active-low (según tu placa HC-35)
#define LED_OFF  1

static void init_uart_gps(void) {
    uart_config_t cfg = {
        .baud_rate = 9600, // velocidad común para módulos GPS (SEGÚN INTERNET) 
        .data_bits = UART_DATA_8_BITS, // cantidad de bits de dats por carácter 
        .parity    = UART_PARITY_DISABLE, // sin bit de paridad
        .stop_bits = UART_STOP_BITS_1, // bit de stop para marcar el fin de cada carácter
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, // desactivado (no se usa en gps)
        .source_clk = UART_SCLK_DEFAULT // fuente de reloj por defecto para UART
    };

    uart_param_config(GPS_UART, &cfg);  // asociamos la configuración al UART dedicado al GPS


    // Solo RX (no usamos TX hacia el GPS)
    uart_set_pin(
        GPS_UART,
        UART_PIN_NO_CHANGE,  // TX NO usado
        GPS_RX_PIN,          // RX usado
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    );

    uart_driver_install(
        GPS_UART,  // UART dedicado al GPS
        BUF_SIZE * 2, // Tamaño del buffer de recepción
        0, // No necesitamos buffer de transmisión
        0, // No necesitamos eventos de UART
        NULL, // No necesitamos cola de eventos
        0 // No necesitamos flags de interrupción
    ); 
}


static void init_uart_console(void) {
    uart_driver_install(
        CONSOLE_UART,  // UART dedicado a la consola (USB)
        256, // De mas por las dudas:  En la práctica, solo leeremos 1 byte a la vez pero para asegurarnos no perder info.
        0,  // No necesitamos buffer de transmisión
        0, // No necesitamos eventos de UART
        NULL, 
        0
    );
}


static void init_gpio_leds(void) {
    // Configuración de los 3 LEDs como salidas y apagados inicialmente
    gpio_reset_pin(LED_SOLICITUD);
    gpio_set_direction(LED_SOLICITUD, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_SOLICITUD, LED_OFF);

    gpio_reset_pin(LED_BUSQUEDA);
    gpio_set_direction(LED_BUSQUEDA, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_BUSQUEDA, LED_OFF);

    gpio_reset_pin(LED_ENCONTRADO);
    gpio_set_direction(LED_ENCONTRADO, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_ENCONTRADO, LED_OFF);
}


static void avisarEncontrado(){
    gpio_set_level(LED_BUSQUEDA, LED_OFF);
    gpio_set_level(LED_ENCONTRADO, LED_ON);

}

static void apagarLeds(){
    gpio_set_level(LED_SOLICITUD, LED_OFF);
    gpio_set_level(LED_BUSQUEDA, LED_OFF); 
    gpio_set_level(LED_ENCONTRADO, LED_OFF);
}

static int leer_consola(char *salida){
    uint8_t val;
    int len = uart_read_bytes(CONSOLE_UART, // uart a leer
        &val,  // variable donde se carga
        1, // leemos 1 byte a la vez
        10 / portTICK_PERIOD_MS
    );

    if (len == 1) { // si lleyo un byte, lo convertimos a char y lo devolvemos 
        *salida = (char)val;
        return 1;
    }
    return 0;
}


static int leer_linea_uart(char *linea, int max_len) { 
    int intentos = 0;
    int index = 0;
    int calculando = 0; // PARA SABER CUANDO EMPEZAR A CALCULAR EL CHECKSUM
    unsigned char checksum = 0;

    int lecturaCheckSumReal = 0; // PARA SABER CUANDO EMPEZAR A LEER EL CHECKSUM REAL (DESPUES DEL *)
    char checkSumReal[3] = {0}; // PARA GUARDAR EL CHECKSUM REAL LEIDO (2 DIGITOS HEX + \0)
    int lenCheck = 0; // PARA CONTROLAR CUANTOS DIGITOS DEL CHECKSUM REAL HEMOS LEIDO (MAX 2)
    uint8_t val;

    while (intentos < 200) { // límite de intentos para evitar bucle infinito si no llegan datos
        int len = uart_read_bytes(GPS_UART, &val, 1, 100 / portTICK_PERIOD_MS);

        if (!(len > 0)){
            intentos++;
            continue;
        }

        intentos = 0;
        
        if(index == 0 && val != '$') { // si no hemos empezado a leer una línea (index=0) y el primer carácter no es $, lo ignoramos
            continue;
        }
        
        // Si llega fin de línea
        if (val == '\n'){
            linea[index] = '\0';

            checkSumReal[2] = '\0';
            uint8_t checksum_recibido = (uint8_t) strtol(checkSumReal, NULL, 16); // convertimos de hex a decimal 

            if (lenCheck == 2 && checksum_recibido == checksum) {
                return index; // Devuelve la longitud de la línea leída

            } else {
                return -1; // Indica error de checksum
            }

        }

        if(val == '\r') { // Ignoramos 
            continue;
        }


        // Guardamos el carácter
        linea[index] = val;
        index += 1;


        if (val == '$') {  // empezamos a calcular el checksum
            calculando = 1;
            checksum = 0;

            lecturaCheckSumReal = 0;
            lenCheck = 0;
            continue; // el $ no se incluye en el cálculo del checksum
        }

        if(val == '*') { 
            calculando = 0; // dejamos de calcular el checksum
            lecturaCheckSumReal = 1;  // a partir del siguiente carácter empezamos a leer el checksum real que viene después del *
            lenCheck = 0;
            continue; // el * no se incluye en el cálculo del checksum ni en el checksum real
        }

        if(calculando) {
            checksum ^= val; // Calculamos el checksum XOR de los caracteres entre $ y *
        }

        if(lecturaCheckSumReal && lenCheck < 2) {
            checkSumReal[lenCheck] = val;
            lenCheck++;
        }
   

        // Protección overflow
        if (index >= max_len - 1){ 
            linea[max_len - 1] = '\0';
            return max_len - 1;
        }

    }
    return -1; // Devuelve -1 si no se leyó una línea completa antes de alcanzar el límite de intentos
}

static void buscar(char *linea,char*val,int campo, int max_len,int type){ // TYPE   0: RMC , 1: GGA 
    int i = 0;
    int j = 0;
    int campo_actual = 0;

    val[0] = '\0'; // inicializamos la salida como cadena vacía por si no se encuentra el campo

    while (linea[i] != '\0'){
        if (linea[i] == ',') {
            campo_actual++;
            i++;
            continue;
        }
        

        if(campo_actual == 2 && type == 0){
            if(linea[i] != 'A'){ 
                // printf("status %c ", linea[i]);

                return;
            }
        }
        if(campo_actual == 6 && type == 1){  

            if(linea[i] == '0' ){ 
               // printf("FIX: %c ", linea[i]);
                return;
            }
        }

        if (campo_actual == campo) {
            j = 0;
            while (linea[i] != ',' && linea[i] != '\0' && j < max_len - 1){
                val[j] = linea[i];
                j++;
                i++;
            }
            val[j] = '\0';
            break;
        }

        i++;
    }
}


static void obtenerCoordenadas(char *linea, char *lat, char *ns, char *lon, char *ew, int lat_max_len, int ns_max_len, int lon_max_len, int ew_max_len) {
    int campoLat = 2;
    int type = 1;
    #define validacion_len 2


    char validacion[validacion_len] = {0};


    buscar(linea, lat, campoLat, lat_max_len,type);

    int campoNS = 3;
    buscar(linea, ns, campoNS, ns_max_len,type);

    int campoLon = 4;
    buscar(linea, lon, campoLon, lon_max_len,type);

    int campoEW = 5;
    buscar(linea, ew, campoEW, ew_max_len,type);

    int valor = 6;
    buscar(linea, validacion, valor, validacion_len,type);

    if(validacion[0] == '\0'){
        lat[0] = '\0';
        ns[0] = '\0';
        lon[0] = '\0';
        ew[0] = '\0';
    }


}

static void obtenerAltitud(char *linea, char *alt, int max_len){

    int campo = 9;  // Altitud en GGA es el campo 9 (contando desde 0)
    int type = 1;
    buscar(linea, alt, campo, max_len,type);

}



static void obtenerVelocidad(char *linea, char *vel, int max_len){
    int campo = 7;  // Velocidad en RMC es el campo 7 (contando desde 0)
    int type = 0;
    buscar(linea, vel, campo, max_len,type);
}




static int obtenerDato(char *linea, char comando, int len) {
    if(len <= 0) return 0;
    
    #define lat_max_len 20
    #define lon_max_len 20
    #define alt_max_len 15
    #define vel_max_len 15
    #define ns_max_len  2
    #define ew_max_len  2


    char lat[lat_max_len] = {0};
    char ns[ns_max_len]   = {0};
    char lon[lon_max_len] = {0};
    char ew[ew_max_len]   = {0};
    char alt[alt_max_len] = {0};
    char vel[vel_max_len] = {0};



    if ((comando == 'c' || comando == 'a')) {
        if (strncmp(linea, "$GPGGA", 6) != 0 && strncmp(linea, "$GNGGA", 6) != 0) {
            return 0;
        }

        if(comando == 'c') {
            obtenerCoordenadas(linea, lat, ns, lon, ew, lat_max_len, ns_max_len, lon_max_len, ew_max_len);


            if (lat[0] == '\0' || lon[0] == '\0')
                return 0;

            
            avisarEncontrado();

            printf("Latitud : %s %s\n", lat, ns);
            printf("Longitud: %s %s\n", lon, ew);

            

            return 1;

        } else{
            obtenerAltitud(linea, alt,alt_max_len);
            if (alt[0] == '\0')
                return 0;

            avisarEncontrado();
            printf("Altitud: %s metros\n", alt);
            return 1;

        }

    }

    if(comando == 'v') {
        if (strncmp(linea, "$GPRMC", 6) != 0 && strncmp(linea, "$GNRMC", 6) != 0) {
            return 0;
        }

        obtenerVelocidad(linea, vel, vel_max_len);
        if (vel[0] == '\0'){ 
            return 0;
        }


        avisarEncontrado();
        
        printf("Velocidad: %s nudos\n", vel);
        return 1;
    }



    return 0;



}

void app_main(void)
{
    // inicialización de UARTs y GPIOs
    init_uart_gps();
    init_uart_console();
    init_gpio_leds();

    
    printf("Sistema GPS Iniciado.\n");
    printf("Ingrese comando (c: Coordenadas, v: Velocidad, a: Altitud)\n");

    while (1) {

        // 1) Leer input del usuario por consola (UART0 / USB) SIN bloquear
        char command;
        if (!leer_consola(&command)) {
            vTaskDelay(50 / portTICK_PERIOD_MS);  // esperamos un poco antes de intentar leer de nuevo para evitar consumir CPU innecesariamente
            continue;
        }

        // Ignorar enter / retorno de carro
        if (command == '\n' || command == '\r') {
            continue;
        }

        if (command != 'c' && command != 'a' && command != 'v') {
            printf("Comando invalido: %c (usa c, a o v)\n", command);
            continue;
        }

            
        gpio_set_level(LED_SOLICITUD, LED_ON);
        vTaskDelay(500 / portTICK_PERIOD_MS);

         printf("Solicitud recibida: %c. Buscando datos...\n", command);

        // LED 2: indicador de proceso (búsqueda)
        gpio_set_level(LED_BUSQUEDA, LED_ON);
        vTaskDelay(1000 / portTICK_PERIOD_MS); // espero 1s antes de que se ejecute la busqueda y se apague el led (puede ir en otro lugar)

        int encontrado = 0;
        int intentos = 0;

        char line[256];
        line[0] = '\0'; // inicializamos la línea como cadena vacía
        int len = 0;

            // Importante: ahora buscamos sobre LÍNEAS COMPLETAS NMEA
        while (!encontrado && intentos < 200) {

                len = leer_linea_uart(line, sizeof(line));

                if (len > 0) {

                    if (obtenerDato(line, command,len)) {
                            encontrado = 1;
                            break;
                    }

                }

                intentos++;
                vTaskDelay(10 / portTICK_PERIOD_MS); // pequeña pausa para evitar saturar el CPU mientras esperamos datos del GPS
            }

            if (encontrado == 0) {
                printf("No se encontraron datos para el comando '%c' después de varios intentos.\n", command);
            }

            vTaskDelay(1000 / portTICK_PERIOD_MS);

            // Apagamos todos los leds
            apagarLeds();

            
            vTaskDelay(50 / portTICK_PERIOD_MS);

            line[0] = '\0'; // limpiamos la línea para la próxima lectura

            printf("\nIngrese comando (c/v/a)\n");

        
        }


    }
