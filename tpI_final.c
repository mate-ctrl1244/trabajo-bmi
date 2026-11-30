// Repositorio: https://github.com/mate-ctrl1244/trabajo-bmi
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>

#define TOKEN_BOT            "------"
#define API                  "https://api.telegram.org/bot" TOKEN_BOT
#define SEGUNDOS_CONSULTA    5
#define TIEMPO_ESPERA_HTTP   15L

struct memoria {
    char *respuesta;
    size_t tamano;
};

static size_t manejar_respuesta(char *datos, size_t tamano,
                                size_t cantidad, void *ptr_cliente)
{
    size_t tamano_real = tamano * cantidad;
    struct memoria *mem = ptr_cliente;

    char *nuevo_ptr = realloc(mem->respuesta, mem->tamano + tamano_real + 1);
    if (!nuevo_ptr)
        return 0;

    mem->respuesta = nuevo_ptr;
    memcpy(&(mem->respuesta[mem->tamano]), datos, tamano_real);
    mem->tamano += tamano_real;
    mem->respuesta[mem->tamano] = '\0';

    return tamano_real;
}

static char *obtener_http(const char *url)
{
    CURL *conexion = curl_easy_init();
    struct memoria bloque = {0};
    CURLcode resultado;

    if (!conexion)
        return NULL;

    curl_easy_setopt(conexion, CURLOPT_URL, url);
    curl_easy_setopt(conexion, CURLOPT_WRITEFUNCTION, manejar_respuesta);
    curl_easy_setopt(conexion, CURLOPT_WRITEDATA, (void *)&bloque);
    curl_easy_setopt(conexion, CURLOPT_TIMEOUT, TIEMPO_ESPERA_HTTP);

    resultado = curl_easy_perform(conexion);
    curl_easy_cleanup(conexion);

    if (resultado != CURLE_OK) {
        free(bloque.respuesta);
        return NULL;
    }

    return bloque.respuesta;
}

static long long extraer_numero(const char *json, const char *clave)
{
    char patron[64];
    const char *puntero;

    snprintf(patron, sizeof(patron), "\"%s\":", clave);
    puntero = strstr(json, patron);
    if (!puntero)
        return -1;

    puntero += strlen(patron);
    while (*puntero == ' ' || *puntero == '\t' ||
           *puntero == '\n' || *puntero == '\r')
        puntero++;

    return strtoll(puntero, NULL, 10);
}

static char *extraer_cadena(const char *json, const char *clave)
{
    char patron[64];
    const char *puntero, *fin;
    size_t longitud;
    char *resultado;

    snprintf(patron, sizeof(patron), "\"%s\":", clave);
    puntero = strstr(json, patron);
    if (!puntero)
        return NULL;

    puntero += strlen(patron);
    while (*puntero == ' ' || *puntero == '\t' ||
           *puntero == '\n' || *puntero == '\r')
        puntero++;

    if (*puntero != '"')
        return NULL;

    puntero++;
    fin = strchr(puntero, '"');
    if (!fin)
        return NULL;

    longitud = (size_t)(fin - puntero);
    resultado = malloc(longitud + 1);
    if (!resultado)
        return NULL;

    memcpy(resultado, puntero, longitud);
    resultado[longitud] = '\0';
    return resultado;
}

static void a_minusculas(char *cadena)
{
    for (; *cadena; cadena++) {
        if (*cadena >= 'A' && *cadena <= 'Z')
            *cadena = (char)(*cadena + ('a' - 'A'));
    }
}

static void enviar_mensaje(long long id_chat, const char *texto)
{
    CURL *conexion = curl_easy_init();
    char *codificado;
    char url[1024];
    char *respuesta;

    if (!conexion)
        return;

    codificado = curl_easy_escape(conexion, texto, 0);
    if (!codificado) {
        curl_easy_cleanup(conexion);
        return;
    }

    snprintf(url, sizeof(url),
             API "/sendMessage?chat_id=%lld&text=%s",
             id_chat, codificado);

    respuesta = obtener_http(url);
    if (respuesta) {
        printf("[ENVIO] %s\n",
               strstr(respuesta, "\"ok\":true") ? "OK" : "ERROR");
        free(respuesta);
    }

    curl_free(codificado);
    curl_easy_cleanup(conexion);
}

int main(void)
{
    long long desplazamiento = 0;

    if (strstr(TOKEN_BOT, "------")) {
        printf("ERROR: configura TOKEN_BOT con el token real.\n");
        return EXIT_FAILURE;
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);

    printf("Bot iniciado. Consultando cada %d segundos...\n",
           SEGUNDOS_CONSULTA);

    while (1) {
        char url[1024];
        char *respuesta;
        long long id_actualizacion;

        if (desplazamiento > 0)
            snprintf(url, sizeof(url),
                     API "/getUpdates?offset=%lld", desplazamiento);
        else
            snprintf(url, sizeof(url), API "/getUpdates");

        respuesta = obtener_http(url);
        if (!respuesta) {
            sleep(SEGUNDOS_CONSULTA);
            continue;
        }

        if (!strstr(respuesta, "\"ok\":true")) {
            free(respuesta);
            sleep(SEGUNDOS_CONSULTA);
            continue;
        }

        id_actualizacion = extraer_numero(respuesta, "update_id");

        if (id_actualizacion > 0) {
            const char *chat = strstr(respuesta, "\"chat\":");
            long long id_chat = chat ? extraer_numero(chat, "id") : -1;
            char *nombre = chat ? extraer_cadena(chat, "first_name") : NULL;
            char *texto  = extraer_cadena(respuesta, "text");

            desplazamiento = id_actualizacion + 1;

            if (texto && id_chat > 0) {
                char *minusculas = malloc(strlen(texto) + 1);

                if (minusculas) {
                    strcpy(minusculas, texto);
                    a_minusculas(minusculas);

                    if (strstr(minusculas, "hola")) {
                        char buffer[512];
                        snprintf(buffer, sizeof(buffer), "Hola, %s",
                                 (nombre && *nombre) ? nombre : "amigo");
                        enviar_mensaje(id_chat, buffer);
                    } else if (strstr(minusculas, "chau")) {
                        char buffer[512];
                        snprintf(buffer, sizeof(buffer),
                                 "Chau, %s. ¡Hasta luego!",
                                 (nombre && *nombre) ? nombre : "amigo");
                        enviar_mensaje(id_chat, buffer);
                    }

                    free(minusculas);
                }
            }

            free(nombre);
            free(texto);
        }

        free(respuesta);
        sleep(SEGUNDOS_CONSULTA);
    }

    curl_global_cleanup();
    return EXIT_SUCCESS;
}