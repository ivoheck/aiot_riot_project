#ifndef COAP_SHELL_H
#define COAP_SHELL_H

#include "shell.h"

/* Der Handler wird von main.c als eigener Shell-Befehl registriert. */
int coap_cmd_handler(int argc, char **argv);

#endif
