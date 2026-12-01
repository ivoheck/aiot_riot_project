/*
 * Einstiegspunkt für Aufgabe 3: SAUL-CoAP-Ressourcen registrieren und danach
 * die serielle Shell mit dem manuellen CoAP-Client starten.
 */

#include "coap_shell.h"
#include "saul_coap.h"
#include "shell.h"

static const shell_command_t _shell_commands[] = {
    { "coap", "Manuelle CoAP GET/POST/PUT-Anfrage", coap_cmd_handler },
    { NULL, NULL, NULL }
};

int main(void)
{
    saul_coap_init();

    char line_buf[SHELL_DEFAULT_BUFSIZE];
    shell_run(_shell_commands, line_buf, sizeof(line_buf));
    return 0;
}
